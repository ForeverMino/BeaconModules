#include "notemanager.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPixmapCache>
#include <QStandardPaths>
#include <QUuid>

#include "noterepository.h"
#include "thumbnailgenerator.h"

namespace Beacon::Notes
{
    NoteManager::NoteManager(QObject* parent)
        : QObject(parent),
          m_noteListModel(this),
          m_debouncedSaver([this](int noteId) {
              if (const auto note = m_noteListModel.getNoteById(noteId))
              {
                  NoteRepository::updateNote(*note);
              }
          }, 400, this),
          m_attachmentListModel(this)
    {
        if (NoteRepository::initialize())
        {
            for (const auto& note : NoteRepository::loadAllNotes())
            {
                m_noteListModel.addNote(note);
            }
        }
    }

    NoteManager::~NoteManager()
    {
        m_debouncedSaver.flush();
    }

    bool NoteManager::createNote(const QString& noteName)
    {
        return createNoteAndReturnId(noteName) > 0;
    }

    int NoteManager::createNoteAndReturnId(const QString& noteName)
    {
        Note newNote;
        const QString trimmedName = noteName.trimmed();
        const QDateTime now = QDateTime::currentDateTime();

        newNote.creationDate = newNote.updatedDate = now;
        newNote.noteName = trimmedName.isEmpty() ? QStringLiteral("Untitled") : trimmedName;

        const int newId = NoteRepository::insertNote(newNote);
        if (newId <= 0) return -1;

        newNote.noteId = newId;
        if (!m_noteListModel.addNote(newNote)) return -1;

        return newId;
    }

    QString NoteManager::noteTitleById(int noteId) const
    {
        if (noteId <= 0) return {};
        if (const auto note = m_noteListModel.getNoteById(noteId))
        {
            return note->noteName.trimmed().isEmpty() ? QStringLiteral("Untitled Note") : note->noteName;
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

        m_attachmentListModel.setAttachments({});
        m_debouncedSaver.remove(noteId);
        m_noteThumbThemeKey.erase(noteId);

        return m_noteListModel.removeNote(noteId);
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
        if (noteId <= 0)
        {
            m_attachmentListModel.setAttachments({});
            return;
        }

        m_attachmentListModel.setAttachments(NoteRepository::loadAttachmentsForNote(noteId));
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
        m_attachmentListModel.addAttachment(attachment);

        const QString fileUrlStr = QUrl::fromLocalFile(destPath).toString();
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
            const QString thumbUrl = QUrl::fromLocalFile(thumbPath).toString();
            return QStringLiteral("<br><a href=\"%1\" style=\"text-decoration: none;\"><img src=\"%2\"/></a><br>")
                .arg(fileUrlStr, thumbUrl);
        }

        return QStringLiteral(" <a href=\"%1\">[%2: %3]</a> ")
            .arg(fileUrlStr, attachmentTypeToString(fileType), info.fileName().toHtmlEscaped());
    }

    bool NoteManager::refreshThumbnails(int noteId, bool isDarkMode, const QColor& accentColor)
    {
        if (noteId <= 0) return false;

        const QString themeKey = QStringLiteral("%1_%2")
            .arg(isDarkMode ? QStringLiteral("dark") : QStringLiteral("light"), accentColor.name());

        if (const auto it = m_noteThumbThemeKey.find(noteId);
            it != m_noteThumbThemeKey.end() && it->second == themeKey)
        {
            return false;
        }

        const auto attachments = NoteRepository::loadAttachmentsForNote(noteId);
        bool regenerated = false;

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
            if (!thumbPath.isEmpty()) regenerated = true;
        }

        m_noteThumbThemeKey[noteId] = themeKey;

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
        const QUrl url = filePath.startsWith(QStringLiteral("file:"))
                             ? QUrl(filePath)
                             : QUrl::fromLocalFile(filePath);
        QDesktopServices::openUrl(url);
    }
} // namespace Beacon::Notes
