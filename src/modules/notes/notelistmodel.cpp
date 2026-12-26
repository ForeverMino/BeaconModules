#include "notelistmodel.h"
#include <QDateTime>
#include <utility>

namespace Beacon::Notes
{
    NoteListModel::NoteListModel(QObject* parent)
        : QAbstractListModel(parent)
    {
    }

    QHash<int, QByteArray> NoteListModel::roleNames() const
    {
        QHash<int, QByteArray> roles;
        roles[noteIdRole] = "noteId";
        roles[noteNameRole] = "noteName";
        roles[creationDateRole] = "creationDate";
        roles[updatedDateRole] = "updatedDate";
        roles[noteContentRole] = "noteContent";
        roles[notebookIdRole] = "notebookId";
        roles[isPinnedRole] = "isPinned";
        roles[tagsRole] = "tags";
        roles[colorHexRole] = "colorHex";
        return roles;
    }

    int NoteListModel::rowCount(const QModelIndex& parent) const
    {
        if (parent.isValid()) return 0;
        return static_cast<int>(m_savedNotes.size());
    }

    QVariant NoteListModel::data(const QModelIndex& index, int role) const
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(m_savedNotes.size()))
        {
            return {};
        }

        const Note& note = m_savedNotes.at(static_cast<size_t>(index.row()));
        switch (role)
        {
        case noteIdRole:
            return note.noteId;
        case noteNameRole:
            return note.noteName;
        case creationDateRole:
            return note.creationDate;
        case updatedDateRole:
            return note.updatedDate;
        case noteContentRole:
            return note.noteContent;
        case notebookIdRole:
            return note.notebookId;
        case isPinnedRole:
            return note.isPinned;
        case tagsRole:
            return note.tags;
        case colorHexRole:
            return note.colorHex;
        default:
            return {};
        }
    }

    void NoteListModel::rebuildIdIndex()
    {
        m_idToRow.clear();
        m_idToRow.reserve(static_cast<qsizetype>(m_savedNotes.size()));
        for (size_t i = 0; i < m_savedNotes.size(); ++i)
        {
            m_idToRow.insert(m_savedNotes[i].noteId, static_cast<int>(i));
        }
    }

    bool NoteListModel::addNote(const Note& newNote)
    {
        if (newNote.noteId <= 0 || m_idToRow.contains(newNote.noteId)) return false;

        const int newRow = static_cast<int>(m_savedNotes.size());
        beginInsertRows(QModelIndex(), newRow, newRow);
        m_savedNotes.push_back(newNote);
        m_idToRow.insert(newNote.noteId, newRow);
        endInsertRows();
        return true;
    }

    bool NoteListModel::removeNote(int noteId)
    {
        const auto it = m_idToRow.constFind(noteId);
        if (it == m_idToRow.cend()) return false;

        const int row = it.value();
        beginRemoveRows(QModelIndex(), row, row);
        m_savedNotes.erase(m_savedNotes.begin() + row);
        rebuildIdIndex();
        endRemoveRows();
        return true;
    }

    bool NoteListModel::renameNote(int noteId, const QString& newName)
    {
        const auto it = m_idToRow.constFind(noteId);
        if (it == m_idToRow.cend()) return false;

        const int row = it.value();
        Note& note = m_savedNotes[static_cast<size_t>(row)];
        if (note.noteName == newName) return false;

        note.noteName = newName;
        note.updatedDate = QDateTime::currentDateTime();
        emit dataChanged(index(row), index(row), {noteNameRole, updatedDateRole});
        return true;
    }

    bool NoteListModel::updateNoteContent(int noteId, const QString& newContent)
    {
        if (noteId <= 0) return false;
        const auto it = m_idToRow.constFind(noteId);
        if (it == m_idToRow.cend()) return false;

        const int row = it.value();
        Note& note = m_savedNotes[static_cast<size_t>(row)];
        if (note.noteContent == newContent) return false;

        note.noteContent = newContent;
        note.plainText = stripHtmlToPlainText(newContent);
        note.updatedDate = QDateTime::currentDateTime();
        emit dataChanged(index(row), index(row), {noteContentRole, updatedDateRole});
        return true;
    }

    const Note* NoteListModel::findNoteById(int noteId) const
    {
        if (noteId <= 0) return nullptr;
        const auto it = m_idToRow.constFind(noteId);
        if (it == m_idToRow.cend()) return nullptr;
        return &m_savedNotes[static_cast<size_t>(it.value())];
    }

    std::optional<Note> NoteListModel::getNoteById(int noteId) const
    {
        if (const Note* note = findNoteById(noteId))
        {
            return *note;
        }
        return std::nullopt;
    }

    void NoteListModel::setNotes(std::vector<Note> notes)
    {
        beginResetModel();
        m_savedNotes = std::move(notes);
        rebuildIdIndex();
        endResetModel();
    }

    bool NoteListModel::setNotePinned(int noteId, bool pinned)
    {
        if (noteId <= 0) return false;
        const auto it = m_idToRow.constFind(noteId);
        if (it == m_idToRow.cend()) return false;

        const int row = it.value();
        if (m_savedNotes[static_cast<size_t>(row)].isPinned == pinned) return true;

        m_savedNotes[static_cast<size_t>(row)].isPinned = pinned;
        const QModelIndex modelIndex = index(row);
        emit dataChanged(modelIndex, modelIndex, {isPinnedRole});
        return true;
    }

    bool NoteListModel::setNoteNotebook(int noteId, int notebookId)
    {
        if (noteId <= 0) return false;
        const auto it = m_idToRow.constFind(noteId);
        if (it == m_idToRow.cend()) return false;

        const int row = it.value();
        const int normalizedId = notebookId > 0 ? notebookId : 0;
        if (m_savedNotes[static_cast<size_t>(row)].notebookId == normalizedId) return true;

        m_savedNotes[static_cast<size_t>(row)].notebookId = normalizedId;
        const QModelIndex modelIndex = index(row);
        emit dataChanged(modelIndex, modelIndex, {notebookIdRole});
        return true;
    }

    bool NoteListModel::setNoteTags(int noteId, const QStringList& tags)
    {
        if (noteId <= 0) return false;
        const auto it = m_idToRow.constFind(noteId);
        if (it == m_idToRow.cend()) return false;

        const int row = it.value();
        if (m_savedNotes[static_cast<size_t>(row)].tags == tags) return true;

        m_savedNotes[static_cast<size_t>(row)].tags = tags;
        const QModelIndex modelIndex = index(row);
        emit dataChanged(modelIndex, modelIndex, {tagsRole});
        return true;
    }

    bool NoteListModel::setNoteColor(int noteId, const QString& colorHex)
    {
        if (noteId <= 0) return false;
        const auto it = m_idToRow.constFind(noteId);
        if (it == m_idToRow.cend()) return false;

        const int row = it.value();
        const QString normalized = colorHex.trimmed();
        if (m_savedNotes[static_cast<size_t>(row)].colorHex == normalized) return true;

        m_savedNotes[static_cast<size_t>(row)].colorHex = normalized;
        const QModelIndex modelIndex = index(row);
        emit dataChanged(modelIndex, modelIndex, {colorHexRole});
        return true;
    }

    void NoteListModel::clearNotebookFromNotes(int notebookId)
    {
        if (notebookId <= 0) return;

        int firstChanged = -1;
        int lastChanged = -1;
        for (size_t i = 0; i < m_savedNotes.size(); ++i)
        {
            if (m_savedNotes[i].notebookId == notebookId)
            {
                m_savedNotes[i].notebookId = 0;
                const int row = static_cast<int>(i);
                if (firstChanged < 0) firstChanged = row;
                lastChanged = row;
            }
        }

        if (firstChanged >= 0)
        {
            emit dataChanged(index(firstChanged), index(lastChanged), {notebookIdRole});
        }
    }

    const Note* NoteListModel::noteAt(int row) const
    {
        if (row < 0 || row >= static_cast<int>(m_savedNotes.size()))
        {
            return nullptr;
        }
        return &m_savedNotes[static_cast<size_t>(row)];
    }
} // namespace Beacon::Notes
