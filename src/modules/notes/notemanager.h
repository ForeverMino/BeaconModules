#ifndef NOTEMANAGER_H
#define NOTEMANAGER_H

#include <QColor>
#include <QQmlEngine>
#include <QString>
#include <unordered_map>

#include "attachmentlistmodel.h"
#include "debouncedsaver.h"
#include "notelistmodel.h"

namespace Beacon::Notes
{
    // QML singleton coordinating note CRUD, attachments, and debounced persistence.
    class NoteManager : public QObject
    {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON

        Q_PROPERTY(Beacon::Notes::NoteListModel* noteListModel READ getNoteListModel CONSTANT)
        Q_PROPERTY(Beacon::Notes::AttachmentListModel* attachmentListModel READ getAttachmentListModel CONSTANT)

    public:
        explicit NoteManager(QObject* parent = nullptr);
        ~NoteManager() override;

        // Models
        NoteListModel* getNoteListModel() { return &m_noteListModel; }
        AttachmentListModel* getAttachmentListModel() { return &m_attachmentListModel; }

        // Notes CRUD
        Q_INVOKABLE bool createNote(const QString& noteName);
        Q_INVOKABLE int createNoteAndReturnId(const QString& noteName);
        Q_INVOKABLE QString noteTitleById(int noteId) const;
        Q_INVOKABLE bool deleteNote(int noteId);
        Q_INVOKABLE bool changeNoteName(int noteId, const QString& noteName);
        Q_INVOKABLE bool updateNote(int noteId, const QString& newContent);
        Q_INVOKABLE void selectNote(int noteId);

        // Attachments
        Q_INVOKABLE QString attachFile(int noteId,
                                       const QUrl& fileUrl,
                                       bool isDarkMode = false,
                                       const QColor& accentColor = QColor(0x2E, 0x8B, 0x82));
        Q_INVOKABLE bool refreshThumbnails(int noteId,
                                           bool isDarkMode,
                                           const QColor& accentColor);
        Q_INVOKABLE bool removeAttachment(int attachmentId);
        Q_INVOKABLE static void openAttachment(const QString& filePath);

    private:
        // m_debouncedSaver must be declared after m_noteListModel so it flushes before model teardown
        NoteListModel m_noteListModel;
        Beacon::DebouncedSaver m_debouncedSaver;
        AttachmentListModel m_attachmentListModel;
        std::unordered_map<int, QString> m_noteThumbThemeKey;
    };
} // namespace Beacon::Notes

#endif // NOTEMANAGER_H
