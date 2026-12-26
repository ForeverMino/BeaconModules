#ifndef NOTELISTMODEL_H
#define NOTELISTMODEL_H

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QQmlEngine>
#include <QString>
#include <QVariant>
#include <cstdint>
#include <optional>
#include <vector>

#include "notetypes.h"

namespace Beacon::Notes
{
    // Stores all notes in memory and notifies QML views on updates.
    class NoteListModel : public QAbstractListModel
    {
        Q_OBJECT
        QML_ANONYMOUS

    public:
        enum NoteRoles : std::uint16_t
        {
            noteIdRole = Qt::UserRole + 1,
            noteNameRole,
            creationDateRole,
            updatedDateRole,
            noteContentRole,
            notebookIdRole,
            isPinnedRole,
            tagsRole,
            colorHexRole
        };

        explicit NoteListModel(QObject* parent = nullptr);

        QHash<int, QByteArray> roleNames() const override;
        int rowCount(const QModelIndex& parent = QModelIndex()) const override;
        QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

        bool addNote(const Note& newNote);
        bool removeNote(int noteId);
        bool renameNote(int noteId, const QString& newName);
        bool updateNoteContent(int noteId, const QString& newContent);

        const std::vector<Note>& getSavedNotes() const { return m_savedNotes; }
        std::optional<Note> getNoteById(int noteId) const;
        const Note* findNoteById(int noteId) const;

        void setNotes(std::vector<Note> notes);
        bool setNotePinned(int noteId, bool pinned);
        bool setNoteNotebook(int noteId, int notebookId);
        bool setNoteTags(int noteId, const QStringList& tags);
        bool setNoteColor(int noteId, const QString& colorHex);
        void clearNotebookFromNotes(int notebookId);
        const Note* noteAt(int row) const;

    private:
        void rebuildIdIndex();

        std::vector<Note> m_savedNotes;
        QHash<int, int> m_idToRow;
    };
} // namespace Beacon::Notes

#endif // NOTELISTMODEL_H
