#include "notemanager.h"

#include <QByteArray>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QPen>
#include <QPixmapCache>
#include <QPointer>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextStream>
#include <QUrlQuery>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <ranges>

#include "databasemanager.h"
#include "noterepository.h"
#include "thumbnailgenerator.h"
#include "voicenotecontroller.h"

namespace Beacon::Notes
{
    namespace
    {
        struct AttachmentCardColors
        {
            QColor badgeColor;
            QColor footerColor;
        };

        QColor parseFragmentColor(const QUrlQuery& q, const QString& key)
        {
            const QString raw = q.queryItemValue(key).trimmed();
            if (raw.isEmpty()) return {};
            const QString withHash = raw.startsWith(QLatin1Char('#')) ? raw : (QLatin1Char('#') + raw);
            const QColor parsed(withHash);
            return parsed.isValid() ? parsed : QColor();
        }

        struct ParsedBlockCell
        {
            double weight{1.0};
            QString color;
            QString html;
        };

        struct ParsedBlockRow
        {
            std::vector<ParsedBlockCell> cols;
        };

        // Unpacks BEACON_BLOCKS_V1 JSON envelope; returns false for normal single-document HTML notes
        bool parseNoteBlockRows(const QString& content, std::vector<ParsedBlockRow>& outRows)
        {
            outRows.clear();
            constexpr QLatin1StringView prefix("<!--BEACON_BLOCKS_V1:");
            if (!content.startsWith(prefix)) return false;

            const qsizetype endIdx = content.lastIndexOf(QLatin1StringView("-->"));
            if (endIdx <= prefix.size()) return false;

            const QJsonDocument jdoc = QJsonDocument::fromJson(
                content.mid(prefix.size(), endIdx - prefix.size()).toUtf8());
            if (!jdoc.isObject()) return false;

            const QJsonArray rowsArr = jdoc.object().value(QStringLiteral("rows")).toArray();
            for (const QJsonValue& rv : rowsArr)
            {
                const QJsonArray colsArr = rv.toObject().value(QStringLiteral("cols")).toArray();
                ParsedBlockRow row;
                for (const QJsonValue& cv : colsArr)
                {
                    const QJsonObject co = cv.toObject();
                    ParsedBlockCell cell;
                    cell.weight = std::max(0.2, co.value(QStringLiteral("weight")).toDouble(1.0));
                    cell.color = co.value(QStringLiteral("color")).toString();
                    cell.html = co.value(QStringLiteral("html")).toString();
                    row.cols.push_back(std::move(cell));
                }
                if (!row.cols.empty()) outRows.push_back(std::move(row));
            }
            return !outRows.empty();
        }

        QStringList extractAllCellHtmls(const QString& content)
        {
            std::vector<ParsedBlockRow> rows;
            if (!parseNoteBlockRows(content, rows))
            {
                return {content};
            }
            QStringList out;
            for (const auto& r : rows)
            {
                for (const auto& c : r.cols) out.append(c.html);
            }
            return out;
        }

        // Extracts inner <body> content from a Qt-generated HTML document for clean PDF table embedding
        QString extractHtmlBodyInner(const QString& html)
        {
            const qsizetype bodyStart = html.indexOf(QLatin1StringView("<body"), 0, Qt::CaseInsensitive);
            if (bodyStart < 0) return html;
            const qsizetype bodyOpenEnd = html.indexOf(QLatin1Char('>'), bodyStart);
            if (bodyOpenEnd < 0) return html;
            const qsizetype bodyClose = html.lastIndexOf(QLatin1StringView("</body>"), -1, Qt::CaseInsensitive);
            if (bodyClose <= bodyOpenEnd) return html.mid(bodyOpenEnd + 1);
            return html.mid(bodyOpenEnd + 1, bodyClose - bodyOpenEnd - 1);
        }

        // Extracts custom per-attachment badge & footer colors stored in href fragments (#...color=HEX&bg=HEX)
        QHash<QString, AttachmentCardColors> extractAttachmentColorsFromHtml(const QString& html)
        {
            QHash<QString, AttachmentCardColors> colorsByPath;
            if (!html.contains(QLatin1StringView("color=")) && !html.contains(QLatin1StringView("bg=")))
            {
                return colorsByPath;
            }

            const QStringList cellHtmls = extractAllCellHtmls(html);
            for (const QString& cellHtml : cellHtmls)
            {
                QTextDocument doc;
                doc.setHtml(cellHtml);
                for (QTextBlock block = doc.begin(); block.isValid(); block = block.next())
                {
                    for (auto it = block.begin(); !it.atEnd(); ++it)
                    {
                        const QTextFragment frag = it.fragment();
                        if (!frag.isValid()) continue;

                        const QString href = frag.charFormat().anchorHref();
                        if (href.isEmpty()) continue;

                        QUrl url(href);
                        if (!url.isLocalFile()) continue;

                        const QUrlQuery q(url.fragment());
                        const QColor badge = parseFragmentColor(q, QStringLiteral("color"));
                        const QColor footer = parseFragmentColor(q, QStringLiteral("bg"));
                        if (!badge.isValid() && !footer.isValid()) continue;

                        url.setFragment({});
                        colorsByPath.insert(url.toLocalFile(), {.badgeColor = badge, .footerColor = footer});
                    }
                }
            }
            return colorsByPath;
        }

        // Strip commas because tags are stored as comma-delimited text in SQLite
        QString sanitizeTag(const QString& raw)
        {
            QString clean = raw;
            clean.remove(QLatin1Char(','));
            return clean.trimmed();
        }

        bool parseBadgeUriForExport(const QString& uri, QColor& outFill, QString& outLabel)
        {
            constexpr QLatin1StringView prefix("beacon-badge://");
            if (!uri.startsWith(prefix)) return false;

            const QString rest = uri.mid(prefix.size());
            const qsizetype slash = rest.indexOf(QLatin1Char('/'));
            if (slash <= 0) return false;

            const QColor parsed(QLatin1Char('#') + rest.left(slash));
            const QString label = QUrl::fromPercentEncoding(rest.mid(slash + 1).toUtf8());
            if (!parsed.isValid() || label.isEmpty()) return false;

            outFill = parsed;
            outLabel = label;
            return true;
        }

        // Renders a crisp Light-Mode badge at 3x resolution for PDF export
        QImage renderPrintBadge(const QString& label, const QColor& baseColor)
        {
            constexpr qreal scale = 3.0;
            constexpr qreal logicalH = 22.0;
            constexpr qreal hPad = 7.5;
            constexpr qreal radius = 4.0;
            constexpr qreal borderW = 1.5;

            QFont font(QStringLiteral("Inter"));
            font.setPixelSize(12);
            font.setBold(true);

            const QFontMetricsF fm(font);
            const qreal logicalW = std::max(28.0, std::ceil(fm.horizontalAdvance(label)) + hPad * 2.0);

            const QColor deepBorder = baseColor.darker(112);
            const QColor fillColor(baseColor.red(), baseColor.green(), baseColor.blue(), 108);
            const QColor borderColor(deepBorder.red(), deepBorder.green(), deepBorder.blue(), 240);
            const QColor textColor = baseColor.lightnessF() > 0.45 ? baseColor.darker(180) : baseColor.darker(155);

            QImage img(static_cast<int>(std::lround(logicalW * scale)),
                       static_cast<int>(std::lround(logicalH * scale)),
                       QImage::Format_ARGB32_Premultiplied);
            img.setDevicePixelRatio(scale);
            img.fill(Qt::transparent);

            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setRenderHint(QPainter::TextAntialiasing, true);

            const QRectF badgeRect(borderW * 0.5, borderW * 0.5,
                                   logicalW - borderW, logicalH - borderW);
            QPainterPath path;
            path.addRoundedRect(badgeRect, radius, radius);
            p.fillPath(path, fillColor);
            p.setPen(QPen(borderColor, borderW));
            p.drawPath(path);

            p.setFont(font);
            p.setPen(textColor);
            p.drawText(QRectF(0.0, 0.0, logicalW, logicalH), Qt::AlignCenter, label);
            p.end();
            return img;
        }

        QImage decodeBase64ImageForExport(const QString& uri)
        {
            if (!uri.startsWith(QLatin1StringView("data:image/"))) return {};
            const qsizetype marker = uri.indexOf(QLatin1StringView(";base64,"));
            if (marker < 0) return {};

            QImage img;
            img.loadFromData(QByteArray::fromBase64(uri.mid(marker + 8).toLatin1()));
            return img;
        }
    } // namespace

    NoteManager::NoteManager(QObject* parent)
        : QObject(parent),
          m_noteListModel(this),
          m_noteProxyModel(this),
          m_notebookListModel(this),
          m_attachmentListModel(this),
          m_debouncedSaver([this](int noteId) {
              if (const Note* note = m_noteListModel.findNoteById(noteId))
              {
                  NoteRepository::updateNote(*note);
              }
          }, 400, this)
    {
        m_noteProxyModel.setSourceModel(&m_noteListModel);
        if (NoteRepository::initialize())
        {
            m_notebookListModel.setNotebooks(NoteRepository::loadAllNotebooks());
            m_noteListModel.setNotes(NoteRepository::loadAllNotes());
            recomputeCounts();
        }
        loadTags();
        loadThumbThemeKeys();

        m_undoTimer.setSingleShot(true);
        connect(&m_undoTimer, &QTimer::timeout, this, &NoteManager::dismissUndo);
    }

    NoteManager::~NoteManager()
    {
        m_debouncedSaver.flush();
        purgeUndoAttachments();
    }

    bool NoteManager::createNote(const QString& noteName, const QString& colorHex)
    {
        return createNoteAndReturnId(noteName, colorHex) > 0;
    }

    int NoteManager::createNoteAndReturnId(const QString& noteName, const QString& colorHex)
    {
        Note newNote;
        const QString trimmedName = noteName.trimmed();
        const QDateTime now = QDateTime::currentDateTime();

        newNote.creationDate = newNote.updatedDate = now;
        newNote.noteName = trimmedName.isEmpty() ? QStringLiteral("Untitled") : trimmedName;
        newNote.colorHex = colorHex.trimmed();

        if (m_noteProxyModel.viewMode() == NoteFilterProxyModel::ViewMode::Notebook)
        {
            newNote.notebookId = m_noteProxyModel.notebookFilter();
        }
        else if (m_noteProxyModel.viewMode() == NoteFilterProxyModel::ViewMode::Pinned)
        {
            newNote.isPinned = true;
        }

        const int newId = NoteRepository::insertNote(newNote);
        if (newId <= 0) return -1;

        newNote.noteId = newId;
        if (!m_noteListModel.addNote(newNote)) return -1;
        recomputeCounts();

        return newId;
    }

    QString NoteManager::noteTitleById(int noteId) const
    {
        if (const Note* note = m_noteListModel.findNoteById(noteId))
        {
            return note->noteName.trimmed().isEmpty() ? QStringLiteral("Untitled Note") : note->noteName;
        }
        return {};
    }

    QString NoteManager::getNoteContent(int noteId) const
    {
        if (const Note* note = m_noteListModel.findNoteById(noteId))
        {
            return note->noteContent;
        }
        return {};
    }

    bool NoteManager::deleteNote(int noteId)
    {
        if (noteId <= 0) return false;

        const Note* existingPtr = m_noteListModel.findNoteById(noteId);
        if (!existingPtr) return false;
        Note noteCopy = *existingPtr;

        const auto attachments = NoteRepository::loadAttachmentsForNote(noteId);
        if (!NoteRepository::deleteNote(noteId)) return false;

        // Permanently clean up any earlier pending undo snapshot's files before storing the new snapshot
        purgeUndoAttachments();

        if (noteId == m_selectedNoteId)
        {
            m_selectedNoteId = 0;
            m_attachmentListModel.setAttachments({});
            emit selectedAttachmentCountChanged();
        }
        m_debouncedSaver.remove(noteId);
        if (m_noteThumbThemeKey.erase(noteId) > 0)
        {
            saveThumbThemeKeys();
        }

        const bool removed = m_noteListModel.removeNote(noteId);
        recomputeCounts();

        const QString displayTitle = noteCopy.noteName.trimmed().isEmpty()
            ? QStringLiteral("Untitled Note")
            : noteCopy.noteName.trimmed();
        m_undoSnapshot = UndoSnapshot{
            .note = std::move(noteCopy),
            .attachments = attachments,
            .message = QStringLiteral("Deleted \"%1\"").arg(displayTitle)
        };
        m_undoTimer.start(6000);
        emit undoStateChanged();

        return removed;
    }

    int NoteManager::undoDeleteNote()
    {
        if (!m_undoSnapshot) return -1;

        m_undoTimer.stop();
        UndoSnapshot snap = std::move(*m_undoSnapshot);
        m_undoSnapshot.reset();

        QSqlDatabase db = Beacon::DatabaseManager::database();
        const bool startedTx = db.transaction();

        // Preserve original noteId so existing #NoteLink (note://<id>) references stay intact
        int restoredId = -1;
        if (snap.note.noteId > 0 && NoteRepository::insertNoteWithId(snap.note))
        {
            restoredId = snap.note.noteId;
        }
        else
        {
            restoredId = NoteRepository::insertNote(snap.note);
        }

        if (restoredId <= 0)
        {
            if (startedTx) db.rollback();
            m_undoSnapshot = std::move(snap);
            m_undoTimer.start(6000);
            return -1;
        }

        snap.note.noteId = restoredId;
        bool ok = true;
        for (auto& att : snap.attachments)
        {
            att.attachmentId = 0;
            att.noteId = restoredId;
            if (NoteRepository::insertAttachment(att) <= 0)
            {
                ok = false;
                break;
            }
        }
        if (ok && startedTx && !db.commit())
        {
            ok = false;
        }
        if (!ok)
        {
            if (startedTx) db.rollback();
            m_undoSnapshot = std::move(snap);
            m_undoTimer.start(6000);
            return -1;
        }

        m_noteListModel.addNote(snap.note);
        recomputeCounts();
        emit undoStateChanged();
        return restoredId;
    }

    void NoteManager::dismissUndo()
    {
        m_undoTimer.stop();
        if (!m_undoSnapshot) return;
        purgeUndoAttachments();
        m_undoSnapshot.reset();
        emit undoStateChanged();
    }

    void NoteManager::purgeUndoAttachments() const
    {
        if (!m_undoSnapshot) return;
        for (const auto& attachment : m_undoSnapshot->attachments)
        {
            QFile::remove(attachment.filePath);
            QFile::remove(attachment.filePath + QStringLiteral(".thumb.png"));
        }
    }

    bool NoteManager::changeNoteName(int noteId, const QString& noteName)
    {
        if (noteId <= 0 || noteName.trimmed().isEmpty()) return false;

        if (m_noteListModel.renameNote(noteId, noteName))
        {
            m_debouncedSaver.markDirty(noteId);
            return true;
        }

        return false;
    }

    bool NoteManager::updateNote(int noteId, const QString& newContent)
    {
        if (noteId <= 0) return false;

        if (m_noteListModel.updateNoteContent(noteId, newContent))
        {
            m_debouncedSaver.markDirty(noteId);
            return true;
        }

        return false;
    }

    void NoteManager::selectNote(int noteId)
    {
        const int prevNoteId = m_selectedNoteId;
        const int nextNoteId = noteId > 0 ? noteId : 0;

        if (prevNoteId > 0 && prevNoteId != nextNoteId)
        {
            m_debouncedSaver.flush();
            static_cast<void>(pruneOrphanedAttachments(prevNoteId));
        }

        m_selectedNoteId = nextNoteId;
        if (m_selectedNoteId <= 0)
        {
            m_attachmentListModel.setAttachments({});
            emit selectedAttachmentCountChanged();
            return;
        }

        auto remaining = pruneOrphanedAttachments(m_selectedNoteId);
        m_attachmentListModel.setAttachments(std::move(remaining));
        emit selectedAttachmentCountChanged();
    }

    std::vector<NoteAttachment> NoteManager::pruneOrphanedAttachments(const int noteId) const
    {
        if (noteId <= 0) return {};

        auto attachments = NoteRepository::loadAttachmentsForNote(noteId);
        if (attachments.empty()) return attachments;

        const Note* note = m_noteListModel.findNoteById(noteId);
        if (!note) return attachments;

        // Parse referenced local paths across all block cells via QTextDocument so '&' -> '&amp;' matches accurately
        QSet<QString> referencedPaths;
        for (const QString& cellHtml : extractAllCellHtmls(note->noteContent))
        {
            QTextDocument doc;
            doc.setHtml(cellHtml);
            for (QTextBlock block = doc.begin(); block.isValid(); block = block.next())
            {
                for (auto it = block.begin(); !it.atEnd(); ++it)
                {
                    const QTextFragment frag = it.fragment();
                    if (!frag.isValid()) continue;
                    const QTextCharFormat cf = frag.charFormat();

                    if (const QString href = cf.anchorHref(); !href.isEmpty())
                    {
                        QUrl url(href);
                        if (url.isLocalFile())
                        {
                            url.setFragment({});
                            referencedPaths.insert(url.toLocalFile());
                        }
                    }
                    if (cf.isImageFormat())
                    {
                        const QString imgName = cf.toImageFormat().name();
                        if (imgName.startsWith(QLatin1StringView("beacon-audio://")))
                        {
                            QString rest = imgName.mid(15);
                            if (rest.startsWith(QLatin1StringView("local/"))) rest = rest.mid(6);
                            referencedPaths.insert(QUrl::fromPercentEncoding(rest.toUtf8()));
                        }
                        else if (QUrl imgUrl(imgName); imgUrl.isLocalFile())
                        {
                            imgUrl.setFragment({});
                            QString local = imgUrl.toLocalFile();
                            referencedPaths.insert(local);
                            if (local.endsWith(QLatin1StringView(".thumb.png"), Qt::CaseInsensitive))
                            {
                                local.chop(10);
                                referencedPaths.insert(local);
                            }
                        }
                    }
                }
            }
        }

        std::vector<NoteAttachment> kept;
        kept.reserve(attachments.size());
        for (auto& att : attachments)
        {
            if (referencedPaths.contains(att.filePath))
            {
                kept.push_back(std::move(att));
            }
            else if (NoteRepository::deleteAttachment(att.attachmentId))
            {
                QFile::remove(att.filePath);
                QFile::remove(att.filePath + QStringLiteral(".thumb.png"));
            }
            else
            {
                kept.push_back(std::move(att));
            }
        }
        return kept;
    }

    QString NoteManager::attachFile(int noteId,
                                    const QUrl& fileUrl,
                                    bool isDarkMode,
                                    const QColor& accentColor)
    {
        if (noteId <= 0) return {};

        const QString sourcePath = fileUrl.toLocalFile();
        const QFileInfo info(sourcePath);
        if (!info.exists() || !info.isFile()) return {};

        const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (appData.isEmpty()) return {};

        const QString attachmentsDir = appData + QStringLiteral("/attachments");
        if (!QDir().mkpath(attachmentsDir)) return {};

        const QString uniqueName = QUuid::createUuid().toString(QUuid::WithoutBraces)
                                   + QLatin1Char('_') + info.fileName();
        const QString destPath = attachmentsDir + QLatin1Char('/') + uniqueName;
        if (!QFile::copy(sourcePath, destPath)) return {};

        NoteAttachment attachment;
        attachment.noteId = noteId;
        attachment.fileName = info.fileName();
        attachment.filePath = destPath;
        attachment.addedDate = QDateTime::currentDateTime();

        const QString ext = info.suffix().toLower();
        AttachmentType fileType = AttachmentType::File;
        if (ext == QStringLiteral("png") || ext == QStringLiteral("jpg") || ext == QStringLiteral("jpeg")
            || ext == QStringLiteral("webp") || ext == QStringLiteral("gif"))
        {
            fileType = AttachmentType::Image;
        }
        else if (ext == QStringLiteral("mp4") || ext == QStringLiteral("mkv")
                 || ext == QStringLiteral("webm") || ext == QStringLiteral("mov"))
        {
            fileType = AttachmentType::Video;
        }
        else if (ext == QStringLiteral("pdf"))
        {
            fileType = AttachmentType::Pdf;
        }
        else if (ext == QStringLiteral("wav") || ext == QStringLiteral("mp3")
                 || ext == QStringLiteral("ogg") || ext == QStringLiteral("opus")
                 || ext == QStringLiteral("m4a") || ext == QStringLiteral("aac")
                 || ext == QStringLiteral("flac") || ext == QStringLiteral("oga"))
        {
            fileType = AttachmentType::Audio;
        }

        attachment.fileType = fileType;

        const int newId = NoteRepository::insertAttachment(attachment);
        if (newId <= 0)
        {
            QFile::remove(destPath);
            return {};
        }

        attachment.attachmentId = newId;
        if (noteId == m_selectedNoteId)
        {
            m_attachmentListModel.addAttachment(attachment);
            emit selectedAttachmentCountChanged();
        }

        const QString fileUrlStr = QUrl::fromLocalFile(destPath).toString(QUrl::FullyEncoded).toHtmlEscaped();
        if (fileType == AttachmentType::Image)
        {
            return QStringLiteral("<a href=\"%1\" style=\"text-decoration: none;\"><img src=\"%1\" width=\"353\"/></a>")
                .arg(fileUrlStr);
        }

        if (fileType == AttachmentType::Audio)
        {
            const QString audioSrc = QStringLiteral("beacon-audio://local/")
                + QString::fromUtf8(QUrl::toPercentEncoding(destPath));
            return QStringLiteral("<a href=\"%1\" style=\"text-decoration: none;\"><img src=\"%2\" width=\"356\" height=\"74\"/></a>")
                .arg(fileUrlStr, audioSrc.toHtmlEscaped());
        }

        const QPointer guard(this);
        const bool wasRefreshing = m_refreshingThumbnails;
        m_refreshingThumbnails = true;
        const QString thumbPath = ThumbnailGenerator::generateThumbnail(destPath,
                                                                        fileType,
                                                                        info.fileName(),
                                                                        isDarkMode,
                                                                        accentColor);
        if (!guard) return {};
        m_refreshingThumbnails = wasRefreshing;
        if (!thumbPath.isEmpty())
        {
            const QString thumbUrl = QUrl::fromLocalFile(thumbPath).toString(QUrl::FullyEncoded).toHtmlEscaped();
            return QStringLiteral("<a href=\"%1\" style=\"text-decoration: none;\"><img src=\"%2\"/></a>")
                .arg(fileUrlStr, thumbUrl);
        }

        return QStringLiteral("<a href=\"%1\">[%2: %3]</a>")
            .arg(fileUrlStr, attachmentTypeToString(fileType), info.fileName().toHtmlEscaped());
    }

    QString NoteManager::attachVoiceNote(const int noteId, const QString& tempAudioPath)
    {
        if (noteId <= 0 || tempAudioPath.trimmed().isEmpty()) return {};

        const QFileInfo srcInfo(tempAudioPath);
        if (!srcInfo.exists() || !srcInfo.isFile()) return {};

        const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (appData.isEmpty()) return {};

        const QString attachmentsDir = appData + QStringLiteral("/attachments");
        if (!QDir().mkpath(attachmentsDir)) return {};

        const QDateTime now = QDateTime::currentDateTime();
        const QString displayName = QStringLiteral("Voice Note %1.wav")
            .arg(now.toString(QStringLiteral("MMM d, h-mm ap")));
        const QString uniqueName = QUuid::createUuid().toString(QUuid::WithoutBraces)
            + QLatin1Char('_') + displayName;
        const QString destPath = attachmentsDir + QLatin1Char('/') + uniqueName;

        if (!QFile::copy(tempAudioPath, destPath))
        {
            QFile::remove(tempAudioPath);
            return {};
        }
        QFile::remove(tempAudioPath);

        NoteAttachment attachment;
        attachment.noteId = noteId;
        attachment.fileName = displayName;
        attachment.filePath = destPath;
        attachment.addedDate = now;
        attachment.fileType = AttachmentType::Audio;

        const int newId = NoteRepository::insertAttachment(attachment);
        if (newId <= 0)
        {
            QFile::remove(destPath);
            return {};
        }

        attachment.attachmentId = newId;
        if (noteId == m_selectedNoteId)
        {
            m_attachmentListModel.addAttachment(attachment);
            emit selectedAttachmentCountChanged();
        }

        const QString fileUrlStr = QUrl::fromLocalFile(destPath).toString(QUrl::FullyEncoded).toHtmlEscaped();
        const QString audioSrc = QStringLiteral("beacon-audio://local/")
            + QString::fromUtf8(QUrl::toPercentEncoding(destPath));
        return QStringLiteral("<a href=\"%1\" style=\"text-decoration: none;\"><img src=\"%2\" width=\"356\" height=\"74\"/></a>")
            .arg(fileUrlStr, audioSrc.toHtmlEscaped());
    }

    bool NoteManager::refreshThumbnails(int noteId, bool isDarkMode, const QColor& accentColor)
    {
        if (noteId <= 0 || m_refreshingThumbnails) return false;

        const QString themeKey = QStringLiteral("%1_%2_v2_356")
            .arg(isDarkMode ? QStringLiteral("dark") : QStringLiteral("light"), accentColor.name());

        if (const auto it = m_noteThumbThemeKey.find(noteId);
            it != m_noteThumbThemeKey.end() && it->second == themeKey)
        {
            return false;
        }

        const auto attachments = (noteId == m_selectedNoteId)
            ? m_attachmentListModel.attachments()
            : NoteRepository::loadAttachmentsForNote(noteId);

        const bool hasCardAttachments = std::ranges::any_of(attachments, [](const NoteAttachment& a) {
            return a.fileType != AttachmentType::Image
                && a.fileType != AttachmentType::Audio
                && QFile::exists(a.filePath);
        });
        if (!hasCardAttachments) return false;

        const Note* note = m_noteListModel.findNoteById(noteId);
        const QHash<QString, AttachmentCardColors> customColors = note
            ? extractAttachmentColorsFromHtml(note->noteContent)
            : QHash<QString, AttachmentCardColors>{};

        bool regenerated = false;
        bool allSucceeded = true;
        m_refreshingThumbnails = true;
        const QPointer guard(this);

        for (const auto& attachment : attachments)
        {
            if (attachment.fileType == AttachmentType::Image
                || attachment.fileType == AttachmentType::Audio
                || !QFile::exists(attachment.filePath))
            {
                continue;
            }

            const AttachmentCardColors cardColors = customColors.value(attachment.filePath);
            const QColor resolvedBadge = cardColors.badgeColor.isValid() ? cardColors.badgeColor : accentColor;
            const QString thumbPath = ThumbnailGenerator::generateThumbnail(attachment.filePath,
                                                                            attachment.fileType,
                                                                            attachment.fileName,
                                                                            isDarkMode,
                                                                            resolvedBadge,
                                                                            cardColors.footerColor,
                                                                            true);
            if (!guard) return false;
            if (!thumbPath.isEmpty()) regenerated = true;
            else allSucceeded = false;
        }

        m_refreshingThumbnails = false;
        if (allSucceeded)
        {
            m_noteThumbThemeKey[noteId] = themeKey;
            saveThumbThemeKeys();
        }

        if (regenerated) QPixmapCache::clear();
        return regenerated;
    }

    bool NoteManager::recolorAttachmentThumbnail(const QString& filePath,
                                                 const bool isDarkMode,
                                                 const QColor& badgeColor,
                                                 const QString& footerColorHex)
    {
        if (m_refreshingThumbnails || filePath.trimmed().isEmpty() || !QFile::exists(filePath)) return false;

        const QColor footerColor = footerColorHex.trimmed().isEmpty()
            ? QColor()
            : QColor(footerColorHex.trimmed());

        // Copy by value before calling generateThumbnail so nested event loops cannot invalidate references
        std::optional<NoteAttachment> target;
        for (const auto& attachment : m_attachmentListModel.attachments())
        {
            if (attachment.filePath == filePath
                && attachment.fileType != AttachmentType::Image
                && attachment.fileType != AttachmentType::Audio)
            {
                target = attachment;
                break;
            }
        }
        if (!target) return false;

        m_refreshingThumbnails = true;
        const QPointer guard(this);
        const QString thumbPath = ThumbnailGenerator::generateThumbnail(target->filePath,
                                                                        target->fileType,
                                                                        target->fileName,
                                                                        isDarkMode,
                                                                        badgeColor,
                                                                        footerColor,
                                                                        true);
        if (!guard) return false;
        m_refreshingThumbnails = false;
        return !thumbPath.isEmpty();
    }

    bool NoteManager::removeAttachment(int attachmentId)
    {
        const auto attachment = m_attachmentListModel.getAttachmentById(attachmentId);
        if (!attachment) return false;

        if (!NoteRepository::deleteAttachment(attachmentId)) return false;

        QFile::remove(attachment->filePath);
        QFile::remove(attachment->filePath + QStringLiteral(".thumb.png"));

        const bool removed = m_attachmentListModel.removeAttachment(attachmentId);
        if (removed) emit selectedAttachmentCountChanged();
        return removed;
    }

    bool NoteManager::removeAttachmentByPath(const QString& filePath)
    {
        if (filePath.trimmed().isEmpty()) return false;
        for (const auto& att : m_attachmentListModel.attachments())
        {
            if (att.filePath == filePath)
            {
                return removeAttachment(att.attachmentId);
            }
        }
        return false;
    }

    void NoteManager::openAttachment(const QString& filePath)
    {
        const QUrl parsed(filePath);
        QUrl url = parsed.scheme().length() > 1 ? parsed : QUrl::fromLocalFile(filePath);
        if (url.isLocalFile())
        {
            url.setFragment({});
        }
        QDesktopServices::openUrl(url);
    }

    // --- Export (Markdown & PDF) ---

    bool NoteManager::exportNoteToMarkdown(const int noteId, const QUrl& destUrl) const
    {
        const Note* note = m_noteListModel.findNoteById(noteId);
        if (!note) return false;

        QString outPath = destUrl.isLocalFile() ? destUrl.toLocalFile() : destUrl.toString();
        if (outPath.trimmed().isEmpty()) return false;
        if (!outPath.endsWith(QLatin1StringView(".md"), Qt::CaseInsensitive))
        {
            outPath += QStringLiteral(".md");
        }

        auto convertHtmlToMarkdown = [](const QString& cellHtml) -> QString {
            QTextDocument doc;
            doc.setHtml(cellHtml);

            struct InlineReplacement
            {
                int start{0};
                int end{0};
                QString text;
                QString cleanHref;
            };
            std::vector<InlineReplacement> replacements;

            for (QTextBlock block = doc.begin(); block.isValid(); block = block.next())
            {
                for (auto it = block.begin(); !it.atEnd(); ++it)
                {
                    const QTextFragment frag = it.fragment();
                    if (!frag.isValid()) continue;

                    const QTextCharFormat cf = frag.charFormat();
                    if (!cf.isImageFormat()) continue;

                    const QString name = cf.toImageFormat().name();
                    QColor fill;
                    QString label;
                    if (parseBadgeUriForExport(name, fill, label))
                    {
                        replacements.push_back({frag.position(), frag.position() + frag.length(), label, {}});
                    }
                    else if (name.endsWith(QLatin1StringView(".thumb.png"), Qt::CaseInsensitive)
                             || name.startsWith(QLatin1StringView("beacon-audio://")))
                    {
                        QUrl hrefUrl(cf.anchorHref());
                        hrefUrl.setFragment({});
                        QString fileLabel = hrefUrl.isLocalFile()
                            ? QFileInfo(hrefUrl.toLocalFile()).fileName()
                            : QStringLiteral("Attachment");
                        if (const qsizetype under = fileLabel.indexOf(QLatin1Char('_')); under == 36)
                        {
                            fileLabel = fileLabel.mid(under + 1);
                        }
                        replacements.push_back({
                            frag.position(),
                            frag.position() + frag.length(),
                            fileLabel,
                            hrefUrl.toString(QUrl::FullyEncoded)
                        });
                    }
                }
            }

            for (const auto& [start, end, text, cleanHref] : replacements | std::views::reverse)
            {
                QTextCursor c(&doc);
                c.setPosition(start);
                c.setPosition(end, QTextCursor::KeepAnchor);
                QTextCharFormat plainFmt;
                if (!cleanHref.isEmpty())
                {
                    plainFmt.setAnchor(true);
                    plainFmt.setAnchorHref(cleanHref);
                }
                c.insertText(text, plainFmt);
            }

            return doc.toMarkdown(QTextDocument::MarkdownDialectGitHub).trimmed();
        };

        QStringList sectionMarkdowns;
        for (const QString& cellHtml : extractAllCellHtmls(note->noteContent))
        {
            const QString md = convertHtmlToMarkdown(cellHtml);
            if (!md.isEmpty()) sectionMarkdowns.append(md);
        }

        QFile file(outPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        {
            return false;
        }

        QTextStream out(&file);
        out.setEncoding(QStringConverter::Utf8);

        const QString title = note->noteName.trimmed().isEmpty()
            ? QStringLiteral("Untitled Note")
            : note->noteName.trimmed();
        out << "# " << title << "\n\n";

        QStringList metaParts;
        if (note->notebookId > 0)
        {
            if (const auto nb = m_notebookListModel.getNotebookById(note->notebookId))
            {
                metaParts.append(QStringLiteral("**Notebook:** ") + nb->name);
            }
        }
        if (!note->tags.isEmpty())
        {
            QStringList formattedTags;
            for (const QString& tag : note->tags)
            {
                formattedTags.append(QLatin1Char('#') + tag);
            }
            metaParts.append(QStringLiteral("**Tags:** ") + formattedTags.join(QStringLiteral(", ")));
        }
        if (!metaParts.isEmpty())
        {
            out << metaParts.join(QStringLiteral(" · ")) << "\n\n---\n\n";
        }

        if (!sectionMarkdowns.isEmpty())
        {
            out << sectionMarkdowns.join(QStringLiteral("\n\n---\n\n")) << "\n";
        }

        out.flush();
        const bool streamOk = (out.status() == QTextStream::Ok);
        file.close();
        return streamOk && file.error() == QFileDevice::NoError;
    }

    bool NoteManager::exportNoteToPdf(const int noteId, const QUrl& destUrl) const
    {
        const Note* note = m_noteListModel.findNoteById(noteId);
        if (!note) return false;

        QString outPath = destUrl.isLocalFile() ? destUrl.toLocalFile() : destUrl.toString();
        if (outPath.trimmed().isEmpty()) return false;
        if (!outPath.endsWith(QLatin1StringView(".pdf"), Qt::CaseInsensitive))
        {
            outPath += QStringLiteral(".pdf");
        }

        QFile outFile(outPath);
        if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            return false;
        }

        const QString title = note->noteName.trimmed().isEmpty()
            ? QStringLiteral("Untitled Note")
            : note->noteName.trimmed();

        QPdfWriter writer(&outFile);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setPageMargins(QMarginsF(18.0, 18.0, 18.0, 18.0), QPageLayout::Millimeter);
        writer.setResolution(300);
        writer.setTitle(title);

        QStringList metaParts;
        if (note->updatedDate.isValid())
        {
            metaParts.append(note->updatedDate.toString(QStringLiteral("MMM d, yyyy · h:mm ap")));
        }
        if (note->notebookId > 0)
        {
            if (const auto nb = m_notebookListModel.getNotebookById(note->notebookId))
            {
                metaParts.append(nb->name);
            }
        }
        for (const QString& tag : note->tags)
        {
            metaParts.append(QLatin1Char('#') + tag);
        }

        QString headerHtml = QStringLiteral(
            "<h1 style=\"margin: 0 0 6px 0; font-size: 22pt; color: #1C1B19;\">%1</h1>")
            .arg(title.toHtmlEscaped());
        if (!metaParts.isEmpty())
        {
            headerHtml += QStringLiteral(
                "<p style=\"margin: 0 0 12px 0; font-size: 9pt; color: #6B655D;\">%1</p>")
                .arg(metaParts.join(QStringLiteral("  ·  ")).toHtmlEscaped());
        }
        headerHtml += QStringLiteral("<hr style=\"border: 0; border-top: 1px solid #D5CFC4; margin: 0 0 16px 0;\"/>");

        QTextDocument doc;
        QFont baseFont(QStringLiteral("Inter"), 10);
        doc.setDefaultFont(baseFont);
        doc.setDefaultStyleSheet(QStringLiteral("body { color: #1C1B19; }"));

        std::vector<ParsedBlockRow> blockRows;
        if (parseNoteBlockRows(note->noteContent, blockRows))
        {
            QString composedHtml;
            for (const auto& row : blockRows)
            {
                if (row.cols.size() == 1)
                {
                    composedHtml += QStringLiteral("<div style=\"margin-bottom: 12px;\">%1</div>")
                        .arg(extractHtmlBodyInner(row.cols[0].html));
                }
                else
                {
                    double totalWeight = 0.0;
                    for (const auto& col : row.cols) totalWeight += col.weight;
                    if (totalWeight <= 0.0) totalWeight = static_cast<double>(row.cols.size());

                    composedHtml += QStringLiteral("<table width=\"100%\" cellspacing=\"10\" cellpadding=\"6\" style=\"margin-bottom: 12px;\"><tr>");
                    for (const auto& col : row.cols)
                    {
                        const int pct = std::max(15, static_cast<int>(std::lround((col.weight / totalWeight) * 100.0)));
                        composedHtml += QStringLiteral("<td width=\"%1%\" valign=\"top\">%2</td>")
                            .arg(pct)
                            .arg(extractHtmlBodyInner(col.html));
                    }
                    composedHtml += QStringLiteral("</tr></table>");
                }
            }
            doc.setHtml(composedHtml);
        }
        else
        {
            doc.setHtml(note->noteContent);
        }
        {
            QTextCursor topCursor(&doc);
            topCursor.setPosition(0);
            topCursor.insertHtml(headerHtml);
            topCursor.insertBlock();
        }

        // Pre-populate inline badges & local attachment images and preserve per-attachment alignment for A4 print
        for (QTextBlock block = doc.begin(); block.isValid(); block = block.next())
        {
            bool hasLocalAttachment = false;
            bool hasOtherContent = false;
            Qt::Alignment printAlign = Qt::AlignHCenter;

            for (auto it = block.begin(); !it.atEnd(); ++it)
            {
                const QTextFragment frag = it.fragment();
                if (!frag.isValid()) continue;

                const QTextCharFormat cf = frag.charFormat();
                if (!cf.isImageFormat())
                {
                    if (!frag.text().trimmed().isEmpty()) hasOtherContent = true;
                    continue;
                }

                const QString name = cf.toImageFormat().name();
                if (name.isEmpty()) continue;

                const QUrl url(name);
                QImage img;
                QColor fill;
                QString label;
                if (parseBadgeUriForExport(name, fill, label))
                {
                    img = renderPrintBadge(label, fill);
                    hasOtherContent = true;
                }
                else if (name.startsWith(QLatin1StringView("data:image/")))
                {
                    img = decodeBase64ImageForExport(name);
                    hasOtherContent = true;
                }
                else if (name.startsWith(QLatin1StringView("beacon-audio://")))
                {
                    QString audioRest = name.mid(15);
                    if (audioRest.startsWith(QLatin1StringView("local/"))) audioRest = audioRest.mid(6);
                    const QString audioPath = QUrl::fromPercentEncoding(audioRest.toUtf8());
                    qint64 durMs = 0;
                    std::vector<float> peaks = VoiceNoteController::extractWavPeaks(audioPath, 36, &durMs);
                    if (peaks.empty())
                    {
                        peaks = VoiceNoteController::fallbackWaveform(audioPath, 36);
                    }
                    QString audioName = QFileInfo(audioPath).fileName();
                    if (const qsizetype under = audioName.indexOf(QLatin1Char('_')); under == 36)
                    {
                        audioName = audioName.mid(under + 1);
                    }

                    // Render crisp static Paper & Ink voice note card for A4 PDF print
                    constexpr int w = 356;
                    constexpr int h = 74;
                    constexpr int scale = 2;
                    img = QImage(w * scale, h * scale, QImage::Format_ARGB32_Premultiplied);
                    img.setDevicePixelRatio(scale);
                    img.fill(Qt::transparent);

                    QPainter p(&img);
                    p.setRenderHint(QPainter::Antialiasing, true);
                    p.setBrush(QColor(0xEA, 0xE3, 0xD5));
                    p.setPen(QPen(QColor(0x26, 0x24, 0x22), 2.0));
                    p.drawRoundedRect(QRectF(1.0, 1.0, w - 2.0, h - 2.0), 8.0, 8.0);

                    p.setBrush(QColor(0x2E, 0x8B, 0x82));
                    p.setPen(QPen(QColor(0x26, 0x24, 0x22), 1.5));
                    p.drawEllipse(QPointF(30.0, h * 0.5), 16.0, 16.0);

                    QPolygonF tri;
                    tri << QPointF(26.0, h * 0.5 - 6.0)
                        << QPointF(37.0, h * 0.5)
                        << QPointF(26.0, h * 0.5 + 6.0);
                    p.setBrush(Qt::white);
                    p.setPen(Qt::NoPen);
                    p.drawPolygon(tri);

                    const int barCount = static_cast<int>(peaks.size());
                    const qreal waveLeft = 58.0;
                    const qreal waveRight = w - 20.0;
                    const qreal barSpacing = (waveRight - waveLeft) / std::max(1, barCount);
                    p.setBrush(QColor(0x2E, 0x8B, 0x82, 180));
                    for (int bi = 0; bi < barCount; ++bi)
                    {
                        const qreal bh = std::max(4.0, static_cast<qreal>(peaks[static_cast<size_t>(bi)]) * 24.0);
                        p.drawRoundedRect(QRectF(waveLeft + bi * barSpacing, 26.0 - bh * 0.5, 3.0, bh), 1.5, 1.5);
                    }

                    QFont lblFont(QStringLiteral("Inter"), 8);
                    lblFont.setBold(true);
                    p.setFont(lblFont);
                    p.setPen(QColor(0x26, 0x24, 0x22));
                    const int totalSec = static_cast<int>(durMs / 1000);
                    const QString durText = durMs > 0
                        ? QStringLiteral("%1:%2").arg(totalSec / 60).arg(totalSec % 60, 2, 10, QLatin1Char('0'))
                        : QStringLiteral("Audio");
                    p.drawText(QRectF(waveLeft, 44.0, waveRight - waveLeft - 48.0, 18.0), Qt::AlignLeft | Qt::AlignVCenter, audioName);
                    p.drawText(QRectF(waveRight - 48.0, 44.0, 48.0, 18.0), Qt::AlignRight | Qt::AlignVCenter, durText);
                    p.end();

                    if (!hasLocalAttachment)
                    {
                        const QUrlQuery q(QUrl(cf.anchorHref()).fragment());
                        if (q.hasQueryItem(QStringLiteral("x")))
                        {
                            bool ok = false;
                            const qreal xf = q.queryItemValue(QStringLiteral("x")).toDouble(&ok);
                            if (ok)
                            {
                                printAlign = xf < 0.28 ? Qt::AlignLeft : (xf > 0.72 ? Qt::AlignRight : Qt::AlignHCenter);
                            }
                        }
                        else
                        {
                            const QString alignVal = q.queryItemValue(QStringLiteral("align")).trimmed().toLower();
                            if (alignVal == QLatin1StringView("left")) printAlign = Qt::AlignLeft;
                            else if (alignVal == QLatin1StringView("right")) printAlign = Qt::AlignRight;
                            else printAlign = Qt::AlignHCenter;
                        }
                    }
                    hasLocalAttachment = true;
                }
                else if (url.isLocalFile())
                {
                    img.load(url.toLocalFile());
                    if (!hasLocalAttachment)
                    {
                        const QUrlQuery q(QUrl(cf.anchorHref()).fragment());
                        if (q.hasQueryItem(QStringLiteral("x")))
                        {
                            bool ok = false;
                            const qreal xf = q.queryItemValue(QStringLiteral("x")).toDouble(&ok);
                            if (ok)
                            {
                                printAlign = xf < 0.28 ? Qt::AlignLeft : (xf > 0.72 ? Qt::AlignRight : Qt::AlignHCenter);
                            }
                        }
                        else
                        {
                            const QString alignVal = q.queryItemValue(QStringLiteral("align")).trimmed().toLower();
                            if (alignVal == QLatin1StringView("left")) printAlign = Qt::AlignLeft;
                            else if (alignVal == QLatin1StringView("right")) printAlign = Qt::AlignRight;
                            else printAlign = Qt::AlignHCenter;
                        }
                    }
                    hasLocalAttachment = true;
                }

                if (!img.isNull())
                {
                    doc.addResource(QTextDocument::ImageResource, url, img);
                }
            }

            if (hasLocalAttachment && !hasOtherContent)
            {
                QTextCursor bc(block);
                QTextBlockFormat bf = bc.blockFormat();
                bf.setLeftMargin(0.0);
                bf.setAlignment(printAlign);
                bc.setBlockFormat(bf);
            }
        }

        doc.print(&writer);
        outFile.close();
        return outFile.error() == QFileDevice::NoError;
    }

    // --- Navigation & Filtering ---

    void NoteManager::selectView(int viewMode)
    {
        if (viewMode < 0 || viewMode > static_cast<int>(NoteFilterProxyModel::ViewMode::Notebook)) return;
        const auto mode = static_cast<NoteFilterProxyModel::ViewMode>(viewMode);
        const int targetNotebook = mode == NoteFilterProxyModel::ViewMode::Notebook
            ? m_noteProxyModel.notebookFilter()
            : 0;
        if (m_noteProxyModel.setViewAndNotebook(mode, targetNotebook))
        {
            emit filterStateChanged();
        }
    }

    void NoteManager::selectNotebook(int notebookId)
    {
        if (notebookId <= 0) return;
        if (m_noteProxyModel.setViewAndNotebook(NoteFilterProxyModel::ViewMode::Notebook, notebookId))
        {
            emit filterStateChanged();
        }
    }

    void NoteManager::setTagFilter(const QString& tag)
    {
        if (m_noteProxyModel.setTagFilter(tag))
        {
            emit filterStateChanged();
        }
    }

    void NoteManager::setSearchQuery(const QString& query)
    {
        if (m_noteProxyModel.setSearchQuery(query))
        {
            emit filterStateChanged();
        }
    }

    void NoteManager::setSortMode(int sortMode)
    {
        if (sortMode < 0 || sortMode > static_cast<int>(NoteFilterProxyModel::SortMode::TitleAsc)) return;
        if (m_noteProxyModel.setSortMode(static_cast<NoteFilterProxyModel::SortMode>(sortMode)))
        {
            emit filterStateChanged();
        }
    }

    void NoteManager::clearFilters()
    {
        if (m_noteProxyModel.clearFilters())
        {
            emit filterStateChanged();
        }
    }

    // --- Note Organization (Persist-Before-Mutate) ---

    bool NoteManager::toggleNotePinned(int noteId)
    {
        const Note* existing = m_noteListModel.findNoteById(noteId);
        if (!existing) return false;

        Note candidate = *existing;
        candidate.isPinned = !existing->isPinned;
        if (!NoteRepository::updateNote(candidate)) return false;

        m_debouncedSaver.remove(noteId);
        m_noteListModel.setNotePinned(noteId, candidate.isPinned);
        recomputeCounts();
        emit noteMetadataChanged(noteId);
        return true;
    }

    bool NoteManager::setNoteNotebook(int noteId, int notebookId)
    {
        const Note* existing = m_noteListModel.findNoteById(noteId);
        if (!existing) return false;

        const int normalizedId = notebookId > 0 ? notebookId : 0;
        if (normalizedId > 0 && !m_notebookListModel.getNotebookById(normalizedId).has_value())
        {
            return false;
        }
        if (existing->notebookId == normalizedId) return true;

        Note candidate = *existing;
        candidate.notebookId = normalizedId;
        if (!NoteRepository::updateNote(candidate)) return false;

        m_debouncedSaver.remove(noteId);
        m_noteListModel.setNoteNotebook(noteId, normalizedId);
        recomputeCounts();
        emit noteMetadataChanged(noteId);
        return true;
    }

    bool NoteManager::setNoteColor(int noteId, const QString& colorHex)
    {
        const Note* existing = m_noteListModel.findNoteById(noteId);
        if (!existing) return false;

        const QString normalized = colorHex.trimmed();
        if (existing->colorHex == normalized) return true;

        Note candidate = *existing;
        candidate.colorHex = normalized;
        if (!NoteRepository::updateNote(candidate)) return false;

        m_debouncedSaver.remove(noteId);
        m_noteListModel.setNoteColor(noteId, normalized);
        emit noteMetadataChanged(noteId);
        return true;
    }

    bool NoteManager::addTagToNote(int noteId, const QString& tag)
    {
        const QString trimmed = sanitizeTag(tag);
        if (noteId <= 0 || trimmed.isEmpty()) return false;

        const Note* existing = m_noteListModel.findNoteById(noteId);
        if (!existing) return false;

        addCustomTag(trimmed);

        const bool alreadyTagged = std::ranges::any_of(existing->tags, [&trimmed](const QString& t) {
            return t.compare(trimmed, Qt::CaseInsensitive) == 0;
        });
        if (alreadyTagged) return true;

        Note candidate = *existing;
        candidate.tags.append(trimmed);
        if (!NoteRepository::updateNote(candidate)) return false;

        m_debouncedSaver.remove(noteId);
        m_noteListModel.setNoteTags(noteId, candidate.tags);
        emit noteMetadataChanged(noteId);
        return true;
    }

    bool NoteManager::removeTagFromNote(int noteId, const QString& tag)
    {
        const QString trimmed = sanitizeTag(tag);
        if (noteId <= 0 || trimmed.isEmpty()) return false;

        const Note* existing = m_noteListModel.findNoteById(noteId);
        if (!existing) return false;

        Note candidate = *existing;
        const auto removedCount = candidate.tags.removeIf([&trimmed](const QString& t) {
            return t.compare(trimmed, Qt::CaseInsensitive) == 0;
        });
        if (removedCount == 0) return false;

        if (!NoteRepository::updateNote(candidate)) return false;

        m_debouncedSaver.remove(noteId);
        m_noteListModel.setNoteTags(noteId, candidate.tags);
        emit noteMetadataChanged(noteId);
        return true;
    }

    QVariantMap NoteManager::getNoteDetails(int noteId) const
    {
        const Note* note = m_noteListModel.findNoteById(noteId);
        if (!note) return {};

        QVariantMap details;
        details.insert(QStringLiteral("noteId"), note->noteId);
        details.insert(QStringLiteral("noteName"), note->noteName);
        details.insert(QStringLiteral("notebookId"), note->notebookId);
        details.insert(QStringLiteral("isPinned"), note->isPinned);
        details.insert(QStringLiteral("tags"), note->tags);
        details.insert(QStringLiteral("colorHex"), note->colorHex);
        details.insert(QStringLiteral("creationDate"), note->creationDate);
        details.insert(QStringLiteral("updatedDate"), note->updatedDate);
        return details;
    }

    // --- Notebooks CRUD ---

    int NoteManager::createNotebook(const QString& name, const QString& colorHex)
    {
        const QString trimmed = name.trimmed();
        if (trimmed.isEmpty()) return -1;

        const QString trimmedColor = colorHex.trimmed();

        int maxSort = -1;
        for (const auto& nb : m_notebookListModel.notebooks())
        {
            maxSort = std::max(maxSort, nb.sortOrder);
        }

        Notebook newNotebook;
        newNotebook.name = trimmed;
        newNotebook.colorHex = !trimmedColor.isEmpty() ? trimmedColor : QStringLiteral("#2E8B82");
        newNotebook.sortOrder = maxSort + 1;
        newNotebook.createdAt = QDateTime::currentDateTime();

        const int newId = NoteRepository::insertNotebook(newNotebook);
        if (newId <= 0) return -1;

        newNotebook.notebookId = newId;
        m_notebookListModel.addNotebook(newNotebook);

        return newId;
    }

    bool NoteManager::updateNotebook(int notebookId, const QString& name, const QString& colorHex)
    {
        const QString trimmed = name.trimmed();
        if (notebookId <= 0 || trimmed.isEmpty()) return false;

        auto existing = m_notebookListModel.getNotebookById(notebookId);
        if (!existing) return false;
        const QString trimmedColor = colorHex.trimmed();
        existing->name = trimmed;
        existing->colorHex = !trimmedColor.isEmpty() ? trimmedColor : existing->colorHex;
        if (!NoteRepository::updateNotebook(*existing)) return false;

        return m_notebookListModel.updateNotebook(notebookId, existing->name, existing->colorHex);
    }

    bool NoteManager::deleteNotebook(int notebookId)
    {
        if (notebookId <= 0) return false;

        if (!NoteRepository::deleteNotebook(notebookId)) return false;
        m_notebookListModel.removeNotebook(notebookId);
        m_noteListModel.clearNotebookFromNotes(notebookId);
        if (m_undoSnapshot && m_undoSnapshot->note.notebookId == notebookId)
        {
            m_undoSnapshot->note.notebookId = 0;
        }

        if (currentView() == static_cast<int>(NoteFilterProxyModel::ViewMode::Notebook)
            && selectedNotebookId() == notebookId)
        {
            selectView(static_cast<int>(NoteFilterProxyModel::ViewMode::All));
        }

        recomputeCounts();
        return true;
    }

    // --- Tags ---

    bool NoteManager::addCustomTag(const QString& tag, const QString& colorHex)
    {
        const QString trimmedTag = sanitizeTag(tag);
        if (trimmedTag.isEmpty()) return false;

        const QString lowerKey = trimmedTag.toLower();
        const QString trimmedColor = colorHex.trimmed();

        for (const QString& existing : m_availableTags)
        {
            if (existing.compare(trimmedTag, Qt::CaseInsensitive) == 0)
            {
                if (!trimmedColor.isEmpty()
                    && m_tagColors.value(lowerKey).compare(trimmedColor, Qt::CaseInsensitive) != 0)
                {
                    m_tagColors.insert(lowerKey, trimmedColor);
                    saveCustomTags();
                    emit tagsChanged();
                    return true;
                }
                return false;
            }
        }

        m_availableTags.append(trimmedTag);
        m_tagColors.insert(lowerKey, !trimmedColor.isEmpty() ? trimmedColor : QStringLiteral("#704264"));
        saveCustomTags();
        emit tagsChanged();
        return true;
    }

    bool NoteManager::removeCustomTag(const QString& tag)
    {
        const QString trimmed = sanitizeTag(tag);
        if (trimmed.isEmpty()) return false;

        qsizetype foundIdx = -1;
        for (qsizetype i = 0; i < m_availableTags.size(); ++i)
        {
            if (m_availableTags[i].compare(trimmed, Qt::CaseInsensitive) == 0)
            {
                foundIdx = i;
                break;
            }
        }
        if (foundIdx < 0) return false;

        // Strip deleted tag from all notes atomically so it cannot resurrect on restart
        std::vector<Note> affectedNotes;
        for (const auto& note : m_noteListModel.getSavedNotes())
        {
            const bool hasTag = std::ranges::any_of(note.tags, [&trimmed](const QString& t) {
                return t.compare(trimmed, Qt::CaseInsensitive) == 0;
            });
            if (hasTag)
            {
                Note updated = note;
                updated.tags.removeIf([&trimmed](const QString& t) {
                    return t.compare(trimmed, Qt::CaseInsensitive) == 0;
                });
                affectedNotes.push_back(std::move(updated));
            }
        }

        if (!affectedNotes.empty())
        {
            QSqlDatabase db = Beacon::DatabaseManager::database();
            const bool startedTx = db.transaction();
            for (const auto& updated : affectedNotes)
            {
                if (!NoteRepository::updateNote(updated))
                {
                    if (startedTx) db.rollback();
                    return false;
                }
            }
            if (startedTx && !db.commit())
            {
                db.rollback();
                return false;
            }

            for (const auto& updated : affectedNotes)
            {
                m_debouncedSaver.remove(updated.noteId);
                m_noteListModel.setNoteTags(updated.noteId, updated.tags);
                emit noteMetadataChanged(updated.noteId);
            }
        }

        if (m_undoSnapshot)
        {
            m_undoSnapshot->note.tags.removeIf([&trimmed](const QString& t) {
                return t.compare(trimmed, Qt::CaseInsensitive) == 0;
            });
        }

        m_availableTags.removeAt(foundIdx);
        m_tagColors.remove(trimmed.toLower());
        saveCustomTags();

        if (m_noteProxyModel.tagFilter().compare(trimmed, Qt::CaseInsensitive) == 0)
        {
            setTagFilter({});
        }

        emit tagsChanged();
        return true;
    }

    QString NoteManager::tagColorHex(const QString& tag) const
    {
        const QString lowerKey = tag.trimmed().toLower();
        if (const auto it = m_tagColors.find(lowerKey); it != m_tagColors.end() && !it.value().isEmpty())
        {
            return it.value();
        }
        return QStringLiteral("#704264");
    }

    // --- Counts & Persistence ---

    void NoteManager::recomputeCounts()
    {
        const auto& notes = m_noteListModel.getSavedNotes();
        const int allNotes = static_cast<int>(notes.size());
        int pinned = 0;
        QHash<int, int> notebookCounts;

        for (const auto& note : notes)
        {
            if (note.isPinned) ++pinned;
            if (note.notebookId > 0) notebookCounts[note.notebookId] += 1;
        }

        m_notebookListModel.updateAllNoteCounts(notebookCounts);

        if (m_allNotesCount != allNotes || m_pinnedCount != pinned)
        {
            m_allNotesCount = allNotes;
            m_pinnedCount = pinned;
            emit countsChanged();
        }
    }

    void NoteManager::loadTags()
    {
        QStringList merged;
        m_tagColors.clear();

        auto appendUnique = [&merged](const QString& raw) {
            const QString trimmed = sanitizeTag(raw);
            if (trimmed.isEmpty()) return;
            const bool exists = std::ranges::any_of(merged, [&trimmed](const QString& existing) {
                return existing.compare(trimmed, Qt::CaseInsensitive) == 0;
            });
            if (!exists) merged.append(trimmed);
        };

        const QSettings settings;
        const QStringList saved = settings.value(QStringLiteral("notes/customTags")).toStringList();
        const QVariantMap savedColors = settings.value(QStringLiteral("notes/tagColors")).toMap();

        for (auto it = savedColors.cbegin(); it != savedColors.cend(); ++it)
        {
            if (const QString hex = it.value().toString().trimmed(); !hex.isEmpty())
            {
                m_tagColors.insert(it.key().toLower(), hex);
            }
        }

        for (const QString& t : saved)
        {
            appendUnique(t);
        }

        for (const auto& note : m_noteListModel.getSavedNotes())
        {
            for (const QString& t : note.tags)
            {
                appendUnique(t);
            }
        }

        if (m_availableTags != merged)
        {
            m_availableTags = merged;
            emit tagsChanged();
        }
    }

    void NoteManager::saveCustomTags() const
    {
        QVariantMap colorMap;
        for (const QString& tag : m_availableTags)
        {
            if (const QString lowerKey = tag.toLower(); m_tagColors.contains(lowerKey))
            {
                colorMap.insert(lowerKey, m_tagColors.value(lowerKey));
            }
        }

        QSettings settings;
        settings.setValue(QStringLiteral("notes/customTags"), m_availableTags);
        settings.setValue(QStringLiteral("notes/tagColors"), colorMap);
    }

    void NoteManager::loadThumbThemeKeys()
    {
        m_noteThumbThemeKey.clear();
        const QSettings settings;
        const QVariantMap saved = settings.value(QStringLiteral("notes/thumbThemeKeys")).toMap();
        for (auto it = saved.cbegin(); it != saved.cend(); ++it)
        {
            bool ok = false;
            const int noteId = it.key().toInt(&ok);
            const QString key = it.value().toString();
            if (ok && noteId > 0 && !key.isEmpty())
            {
                m_noteThumbThemeKey[noteId] = key;
            }
        }
    }

    void NoteManager::saveThumbThemeKeys() const
    {
        QVariantMap out;
        for (const auto& [noteId, key] : m_noteThumbThemeKey)
        {
            out.insert(QString::number(noteId), key);
        }
        QSettings settings;
        settings.setValue(QStringLiteral("notes/thumbThemeKeys"), out);
    }

    QVariantList NoteManager::searchForQuickSwitcher(const QString& query,
                                                     const int maxResults,
                                                     const int kindFilter) const
    {
        if (maxResults <= 0) return {};

        const bool includeNotes = (kindFilter == 0 || kindFilter == 1);
        const bool includeFolders = (kindFilter == 0 || kindFilter == 2);
        const QString q = query.trimmed().toLower();

        auto scoreText = [&](const QString& rawTitle, const QString& rawSecondary) -> int {
            if (q.isEmpty()) return 50;
            const QString title = rawTitle.toLower();
            if (title == q) return 120;
            if (title.startsWith(q)) return 100;

            // Word-boundary match in title
            const qsizetype idx = title.indexOf(q);
            if (idx > 0 && (title.at(idx - 1).isSpace() || title.at(idx - 1) == QLatin1Char('-')
                            || title.at(idx - 1) == QLatin1Char('_')))
            {
                return 88;
            }
            if (idx >= 0) return 74;

            // Subsequence fuzzy match in title (e.g. "wtp" -> "Weekend Trip Plan")
            qsizetype qi = 0;
            for (qsizetype ti = 0; ti < title.size() && qi < q.size(); ++ti)
            {
                if (title.at(ti) == q.at(qi)) ++qi;
            }
            if (qi == q.size() && q.size() >= 2) return 58;

            if (!rawSecondary.isEmpty() && rawSecondary.toLower().contains(q)) return 42;
            return 0;
        };

        // Build notebook lookup + live note counts per notebook
        QHash<int, QString> nbNames;
        QHash<int, int> nbCounts;
        for (const Notebook& nb : m_notebookListModel.notebooks())
        {
            nbNames.insert(nb.notebookId, nb.name);
        }
        for (const Note& note : m_noteListModel.getSavedNotes())
        {
            if (note.notebookId > 0) nbCounts[note.notebookId] += 1;
        }

        struct ScoredHit
        {
            int score{0};
            qint64 recency{0};
            QVariantMap item;
        };
        std::vector<ScoredHit> noteHits;
        std::vector<ScoredHit> folderHits;

        // 1. Notes (search title, plain text snippet, notebook name, and tags)
        if (includeNotes)
        for (const Note& note : m_noteListModel.getSavedNotes())
        {
            const QString nbName = note.notebookId > 0 ? nbNames.value(note.notebookId) : QString();
            const QString& plain = note.plainText.isEmpty() ? stripHtmlToPlainText(note.noteContent) : note.plainText;
            const QString tagsJoined = note.tags.join(QStringLiteral(" "));
            const QString secondary = nbName + QLatin1Char(' ') + tagsJoined + QLatin1Char(' ') + plain;

            int score = scoreText(note.noteName, secondary);
            if (score <= 0) continue;
            if (note.isPinned) score += 6;

            QStringList subParts;
            if (note.isPinned) subParts.append(QStringLiteral("Pinned"));
            if (!nbName.isEmpty()) subParts.append(nbName);
            if (!note.tags.isEmpty())
            {
                QString tagStr = QLatin1Char('#') + note.tags.first();
                if (note.tags.size() > 1) tagStr += QStringLiteral(" +") + QString::number(note.tags.size() - 1);
                subParts.append(tagStr);
            }
            const QString cleanSnippet = plain.simplified();
            if (!cleanSnippet.isEmpty())
            {
                subParts.append(cleanSnippet.left(180));
            }
            else if (note.updatedDate.isValid())
            {
                subParts.append(QStringLiteral("Edited ") + note.updatedDate.toString(QStringLiteral("MMM d")));
            }
            const QString subtitle = subParts.isEmpty() ? QStringLiteral("Empty note") : subParts.join(QStringLiteral("  ·  "));

            QVariantMap map;
            map.insert(QStringLiteral("kind"), QStringLiteral("note"));
            map.insert(QStringLiteral("id"), note.noteId);
            map.insert(QStringLiteral("title"), note.noteName.trimmed().isEmpty() ? QStringLiteral("Untitled Note") : note.noteName);
            map.insert(QStringLiteral("subtitle"), subtitle);
            map.insert(QStringLiteral("badge"), QStringLiteral("NOTE"));
            map.insert(QStringLiteral("iconName"), QStringLiteral("notes"));
            map.insert(QStringLiteral("colorHex"), note.colorHex);
            map.insert(QStringLiteral("isPinned"), note.isPinned);
            map.insert(QStringLiteral("score"), score);
            noteHits.push_back({.score = score,
                                .recency = note.updatedDate.toSecsSinceEpoch(),
                                .item = std::move(map)});
        }

        // 2. Notebooks
        if (includeFolders)
        for (const Notebook& nb : m_notebookListModel.notebooks())
        {
            const int score = scoreText(nb.name, QStringLiteral("notebook"));
            if (score <= 0) continue;

            const int cnt = nbCounts.value(nb.notebookId, 0);
            const QString sub = QString::number(cnt) + (cnt == 1 ? QStringLiteral(" note") : QStringLiteral(" notes"));

            QVariantMap map;
            map.insert(QStringLiteral("kind"), QStringLiteral("notebook"));
            map.insert(QStringLiteral("id"), nb.notebookId);
            map.insert(QStringLiteral("title"), nb.name);
            map.insert(QStringLiteral("subtitle"), sub);
            map.insert(QStringLiteral("badge"), QStringLiteral("NOTEBOOK"));
            map.insert(QStringLiteral("iconName"), QStringLiteral("folder"));
            map.insert(QStringLiteral("colorHex"), nb.colorHex);
            map.insert(QStringLiteral("score"), score - 4);
            folderHits.push_back({.score = score - 4, .recency = 0, .item = std::move(map)});
        }

        auto hitComparator = [](const ScoredHit& a, const ScoredHit& b) {
            if (a.score != b.score) return a.score > b.score;
            return a.recency > b.recency;
        };
        std::ranges::sort(noteHits, hitComparator);
        std::ranges::sort(folderHits, hitComparator);

        QVariantList out;
        if (kindFilter == 0)
        {
            const int noteLimit = std::min<int>(maxResults, static_cast<int>(noteHits.size()));
            const int folderLimit = std::min<int>(std::max(4, maxResults / 3), static_cast<int>(folderHits.size()));
            out.reserve(noteLimit + folderLimit);
            for (int i = 0; i < noteLimit; ++i) out.append(noteHits[static_cast<size_t>(i)].item);
            for (int i = 0; i < folderLimit; ++i) out.append(folderHits[static_cast<size_t>(i)].item);
        }
        else
        {
            const auto& selected = (kindFilter == 2) ? folderHits : noteHits;
            const int limit = std::min<int>(maxResults, static_cast<int>(selected.size()));
            out.reserve(limit);
            for (int i = 0; i < limit; ++i) out.append(selected[static_cast<size_t>(i)].item);
        }
        return out;
    }
} // namespace Beacon::Notes
