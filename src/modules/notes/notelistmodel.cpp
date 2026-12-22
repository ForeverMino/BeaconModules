#include "notelistmodel.h"
#include <utility>
#include <QDateTime>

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

    bool NoteListModel::addNote(const Note& newNote)
    {
        const int newRow = static_cast<int>(m_savedNotes.size());
        beginInsertRows(QModelIndex(), newRow, newRow);
        m_savedNotes.push_back(newNote);
        endInsertRows();
        return true;
    }

    bool NoteListModel::removeNote(int noteId)
    {
        for (size_t i = 0; i < m_savedNotes.size(); ++i)
        {
            if (m_savedNotes.at(i).noteId == noteId)
            {
                const int row = static_cast<int>(i);
                beginRemoveRows(QModelIndex(), row, row);
                m_savedNotes.erase(m_savedNotes.begin() + row);
                endRemoveRows();
                return true;
            }
        }
        return false;
    }

    bool NoteListModel::renameNote(int noteId, const QString& newName)
    {
        for (size_t i = 0; i < m_savedNotes.size(); ++i)
        {
            if (m_savedNotes.at(i).noteId == noteId)
            {
                const int row = static_cast<int>(i);
                m_savedNotes.at(i).noteName = newName;
                m_savedNotes.at(i).updatedDate = QDateTime::currentDateTime();
                emit dataChanged(index(row), index(row), {noteNameRole, updatedDateRole});
                return true;
            }
        }
        return false;
    }

    bool NoteListModel::updateNoteContent(int noteId, const QString& newContent)
    {
        if (noteId <= 0) return false;

        for (size_t i = 0; i < m_savedNotes.size(); ++i)
        {
            if (m_savedNotes.at(i).noteId == noteId)
            {
                const int row = static_cast<int>(i);
                m_savedNotes.at(i).noteContent = newContent;
                m_savedNotes.at(i).plainText = stripHtmlToPlainText(newContent);
                m_savedNotes.at(i).updatedDate = QDateTime::currentDateTime();
                emit dataChanged(index(row), index(row), {noteContentRole, updatedDateRole});
                return true;
            }
        }
        return false;
    }

    std::optional<Note> NoteListModel::getNoteById(int noteId) const
    {
        if (noteId <= 0) return std::nullopt;

        for (const auto& note : m_savedNotes)
        {
            if (note.noteId == noteId)
            {
                return note;
            }
        }
        return std::nullopt;
    }

    void NoteListModel::setNotes(std::vector<Note> notes)
    {
        beginResetModel();
        m_savedNotes = std::move(notes);
        endResetModel();
    }

    bool NoteListModel::setNotePinned(int noteId, bool pinned)
    {
        if (noteId <= 0) return false;

        for (size_t i = 0; i < m_savedNotes.size(); ++i)
        {
            if (m_savedNotes[i].noteId == noteId)
            {
                if (m_savedNotes[i].isPinned == pinned) return true;

                m_savedNotes[i].isPinned = pinned;
                const QModelIndex modelIndex = index(static_cast<int>(i));
                emit dataChanged(modelIndex, modelIndex, {isPinnedRole});
                return true;
            }
        }
        return false;
    }

    bool NoteListModel::setNoteNotebook(int noteId, int notebookId)
    {
        if (noteId <= 0) return false;

        const int normalizedId = (notebookId > 0) ? notebookId : 0;
        for (size_t i = 0; i < m_savedNotes.size(); ++i)
        {
            if (m_savedNotes[i].noteId == noteId)
            {
                if (m_savedNotes[i].notebookId == normalizedId) return true;

                m_savedNotes[i].notebookId = normalizedId;
                const QModelIndex modelIndex = index(static_cast<int>(i));
                emit dataChanged(modelIndex, modelIndex, {notebookIdRole});
                return true;
            }
        }
        return false;
    }

    bool NoteListModel::setNoteTags(int noteId, const QStringList& tags)
    {
        if (noteId <= 0) return false;

        for (size_t i = 0; i < m_savedNotes.size(); ++i)
        {
            if (m_savedNotes[i].noteId == noteId)
            {
                if (m_savedNotes[i].tags == tags) return true;

                m_savedNotes[i].tags = tags;
                const QModelIndex modelIndex = index(static_cast<int>(i));
                emit dataChanged(modelIndex, modelIndex, {tagsRole});
                return true;
            }
        }
        return false;
    }

    bool NoteListModel::setNoteColor(int noteId, const QString& colorHex)
    {
        if (noteId <= 0) return false;

        const QString normalized = colorHex.trimmed();
        for (size_t i = 0; i < m_savedNotes.size(); ++i)
        {
            if (m_savedNotes[i].noteId == noteId)
            {
                if (m_savedNotes[i].colorHex == normalized) return true;

                m_savedNotes[i].colorHex = normalized;
                const QModelIndex modelIndex = index(static_cast<int>(i));
                emit dataChanged(modelIndex, modelIndex, {colorHexRole});
                return true;
            }
        }
        return false;
    }

    void NoteListModel::clearNotebookFromNotes(int notebookId)
    {
        if (notebookId <= 0) return;

        for (size_t i = 0; i < m_savedNotes.size(); ++i)
        {
            if (m_savedNotes[i].notebookId == notebookId)
            {
                m_savedNotes[i].notebookId = 0;
                const QModelIndex modelIndex = index(static_cast<int>(i));
                emit dataChanged(modelIndex, modelIndex, {notebookIdRole});
            }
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
