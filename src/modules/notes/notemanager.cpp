#include "notemanager.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPixmapCache>
#include <QPointer>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>

#include "databasemanager.h"
#include "noterepository.h"
#include "thumbnailgenerator.h"

namespace Beacon::Notes
{
    namespace
    {
        // Strip commas because tags are stored as comma-delimited text in SQLite
        QString sanitizeTag(const QString& raw)
        {
            QString clean = raw;
            clean.remove(QLatin1Char(','));
            return clean.trimmed();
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
    }

    NoteManager::~NoteManager()
    {
        m_debouncedSaver.flush();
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

        const auto attachments = NoteRepository::loadAttachmentsForNote(noteId);
        if (!NoteRepository::deleteNote(noteId)) return false;

        for (const auto& attachment : attachments)
        {
            QFile::remove(attachment.filePath);
            QFile::remove(attachment.filePath + QStringLiteral(".thumb.png"));
        }

        if (noteId == m_selectedNoteId)
        {
            m_selectedNoteId = 0;
            m_attachmentListModel.setAttachments({});
        }
        m_debouncedSaver.remove(noteId);
        if (m_noteThumbThemeKey.erase(noteId) > 0)
        {
            saveThumbThemeKeys();
        }

        const bool removed = m_noteListModel.removeNote(noteId);
        recomputeCounts();
        return removed;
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
        m_selectedNoteId = noteId > 0 ? noteId : 0;
        if (m_selectedNoteId <= 0)
        {
            m_attachmentListModel.setAttachments({});
            return;
        }

        m_attachmentListModel.setAttachments(NoteRepository::loadAttachmentsForNote(m_selectedNoteId));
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
        }

        const QString fileUrlStr = QUrl::fromLocalFile(destPath).toString(QUrl::FullyEncoded).toHtmlEscaped();
        if (fileType == AttachmentType::Image)
        {
            return QStringLiteral("<br><a href=\"%1\" style=\"text-decoration: none;\"><img src=\"%1\" width=\"320\"/></a><br>")
                .arg(fileUrlStr);
        }

        const QString thumbPath = ThumbnailGenerator::generateThumbnail(destPath,
                                                                        fileType,
                                                                        info.fileName(),
                                                                        isDarkMode,
                                                                        accentColor);
        if (!thumbPath.isEmpty())
        {
            const QString thumbUrl = QUrl::fromLocalFile(thumbPath).toString(QUrl::FullyEncoded).toHtmlEscaped();
            return QStringLiteral("<br><a href=\"%1\" style=\"text-decoration: none;\"><img src=\"%2\"/></a><br>")
                .arg(fileUrlStr, thumbUrl);
        }

        return QStringLiteral(" <a href=\"%1\">[%2: %3]</a> ")
            .arg(fileUrlStr, attachmentTypeToString(fileType), info.fileName().toHtmlEscaped());
    }

    bool NoteManager::refreshThumbnails(int noteId, bool isDarkMode, const QColor& accentColor)
    {
        if (noteId <= 0 || m_refreshingThumbnails) return false;

        const QString themeKey = QStringLiteral("%1_%2")
            .arg(isDarkMode ? QStringLiteral("dark") : QStringLiteral("light"), accentColor.name());

        if (const auto it = m_noteThumbThemeKey.find(noteId);
            it != m_noteThumbThemeKey.end() && it->second == themeKey)
        {
            return false;
        }

        const auto attachments = (noteId == m_selectedNoteId && m_attachmentListModel.rowCount() > 0)
            ? m_attachmentListModel.attachments()
            : NoteRepository::loadAttachmentsForNote(noteId);

        bool regenerated = false;
        m_refreshingThumbnails = true;
        const QPointer guard(this);

        for (const auto& attachment : attachments)
        {
            if (attachment.fileType == AttachmentType::Image || !QFile::exists(attachment.filePath))
            {
                continue;
            }

            const QString thumbPath = ThumbnailGenerator::generateThumbnail(attachment.filePath,
                                                                            attachment.fileType,
                                                                            attachment.fileName,
                                                                            isDarkMode,
                                                                            accentColor);
            if (!guard) return false;
            if (!thumbPath.isEmpty()) regenerated = true;
        }

        m_refreshingThumbnails = false;
        m_noteThumbThemeKey[noteId] = themeKey;
        saveThumbThemeKeys();

        if (regenerated) QPixmapCache::clear();
        return regenerated;
    }

    bool NoteManager::removeAttachment(int attachmentId)
    {
        const auto attachment = m_attachmentListModel.getAttachmentById(attachmentId);
        if (!attachment) return false;

        if (!NoteRepository::deleteAttachment(attachmentId)) return false;

        QFile::remove(attachment->filePath);
        QFile::remove(attachment->filePath + QStringLiteral(".thumb.png"));

        return m_attachmentListModel.removeAttachment(attachmentId);
    }

    void NoteManager::openAttachment(const QString& filePath)
    {
        const QUrl parsed(filePath);
        const QUrl url = parsed.scheme().length() > 1 ? parsed : QUrl::fromLocalFile(filePath);
        QDesktopServices::openUrl(url);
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
} // namespace Beacon::Notes
