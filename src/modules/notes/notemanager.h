#ifndef NOTEMANAGER_H
#define NOTEMANAGER_H

#include <QColor>
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QUrl>
#include <unordered_map>
#include "notelistmodel.h"
#include "noterepository.h"
#include "attachmentlistmodel.h"
#include "debouncedsaver.h"

namespace Beacon::Notes
{

    class NoteManager : public QObject
    {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON

        Q_PROPERTY(Beacon::Notes::NoteListModel* noteListModel READ getNoteListModel CONSTANT)

    public:

        explicit NoteManager(QObject *parent = nullptr);
        ~NoteManager() override;



        Q_PROPERTY(Beacon::Notes::AttachmentListModel* attachmentListModel READ getAttachmentListModel CONSTANT)

        Q_INVOKABLE bool createNote(const QString& noteName);
        Q_INVOKABLE int createNoteAndReturnId(const QString& noteName);
        Q_INVOKABLE QString noteTitleById(int noteId) const;
        Q_INVOKABLE bool deleteNote(int noteId);
        Q_INVOKABLE bool changeNoteName (int noteId, const QString& noteName);
        Q_INVOKABLE bool updateNote(int noteId, const QString& newContent);
        Q_INVOKABLE void selectNote(int noteId);
        Q_INVOKABLE QString attachFile(int noteId,
                                       const QUrl& fileUrl,
                                       bool isDarkMode = false,
                                       const QColor& accentColor = QColor(0x2E, 0x8B, 0x82));
        Q_INVOKABLE bool refreshThumbnails(int noteId,
                                           bool isDarkMode,
                                           const QColor& accentColor);
        Q_INVOKABLE bool removeAttachment(int attachmentId);
        Q_INVOKABLE void openAttachment(const QString& filePath);

        NoteListModel* getNoteListModel()  { return &m_noteListModel; }
        AttachmentListModel* getAttachmentListModel() { return &m_attachmentListModel; }





    private:
        NoteListModel m_noteListModel;
        NoteRepository m_noteRepository;
        Beacon::DebouncedSaver m_debouncedSaver;
        AttachmentListModel m_attachmentListModel;
        std::unordered_map<int, QString> m_noteThumbThemeKey;

    };


}
#endif // NOTEMANAGER_H
