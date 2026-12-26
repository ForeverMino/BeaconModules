#include "notebooklistmodel.h"
#include <utility>

namespace Beacon::Notes
{
    NotebookListModel::NotebookListModel(QObject* parent)
        : QAbstractListModel(parent)
    {
    }

    QHash<int, QByteArray> NotebookListModel::roleNames() const
    {
        QHash<int, QByteArray> roles;
        roles[notebookIdRole] = "notebookId";
        roles[nameRole] = "name";
        roles[colorHexRole] = "colorHex";
        roles[sortOrderRole] = "sortOrder";
        roles[noteCountRole] = "noteCount";
        return roles;
    }

    int NotebookListModel::rowCount(const QModelIndex &parent) const
    {
        if (parent.isValid()) return 0;

        return static_cast<int>(m_notebooks.size());
    }

    QVariant NotebookListModel::data(const QModelIndex &index, int role) const
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(m_notebooks.size()))
            return {};

        const Notebook& notebook = m_notebooks[static_cast<size_t>(index.row())];

        switch (role)
        {
            case notebookIdRole:
                return notebook.notebookId;
            case nameRole:
                return notebook.name;
            case colorHexRole:
                return notebook.colorHex;
            case sortOrderRole:
                return notebook.sortOrder;
            case noteCountRole:
                return notebook.noteCount;
            default:
                return {};
        }
    }

    void NotebookListModel::setNotebooks(std::vector<Notebook> notebooks)
    {
        beginResetModel();
        m_notebooks = std::move(notebooks);
        endResetModel();
    }

    bool NotebookListModel::addNotebook(const Notebook &notebook)
    {
        if (notebook.notebookId <= 0 ) return false;

        for (const auto& nb : m_notebooks)
        {
            if (nb.notebookId == notebook.notebookId) return false;
        }

        const int newRow = static_cast<int>(m_notebooks.size());

        beginInsertRows(QModelIndex(), newRow, newRow);
        m_notebooks.push_back(notebook);
        endInsertRows();

        return true;
    }

    bool NotebookListModel::updateNotebook(int notebookId, const QString &name, const QString &colorHex)
    {
        if (notebookId <= 0) return false;

        for (size_t i = 0; i < m_notebooks.size(); ++i)
        {
            if (m_notebooks[i].notebookId == notebookId)
            {
                m_notebooks[i].name = name;
                m_notebooks[i].colorHex = colorHex;

                const QModelIndex modelIndex = index(static_cast<int>(i));
                emit dataChanged(modelIndex, modelIndex, {nameRole, colorHexRole});

                return true;
            }
        }

        return false;
    }

    bool NotebookListModel::removeNotebook(int notebookId)
    {
        if (notebookId <= 0) return false;

        for (size_t i = 0; i < m_notebooks.size(); ++i)
        {
            if (m_notebooks[i].notebookId == notebookId)
            {
                const int row = static_cast<int>(i);
                beginRemoveRows(QModelIndex(), row, row);
                m_notebooks.erase(m_notebooks.begin() + row);
                endRemoveRows();

                return true;
            }
        }

        return false;

    }

    void NotebookListModel::updateNoteCount(int notebookId, int count)
    {
        if (notebookId <= 0) return;

        for (size_t i = 0; i < m_notebooks.size(); ++i)
        {
            if (m_notebooks[i].notebookId == notebookId)
            {
                if (m_notebooks[i].noteCount == count) return;

                m_notebooks[i].noteCount = count;

                const QModelIndex modelIndex = index(static_cast<int>(i));
                emit dataChanged(modelIndex, modelIndex, {noteCountRole});
                return;
            }
        }
    }

    void NotebookListModel::updateAllNoteCounts(const QHash<int, int>& countsByNotebook)
    {
        int firstChanged = -1;
        int lastChanged = -1;
        for (size_t i = 0; i < m_notebooks.size(); ++i)
        {
            if (const int nextCount = countsByNotebook.value(m_notebooks[i].notebookId, 0);
                m_notebooks[i].noteCount != nextCount)
            {
                m_notebooks[i].noteCount = nextCount;
                const int row = static_cast<int>(i);
                if (firstChanged < 0) firstChanged = row;
                lastChanged = row;
            }
        }

        if (firstChanged >= 0)
        {
            emit dataChanged(index(firstChanged), index(lastChanged), {noteCountRole});
        }
    }

    std::optional<Notebook> NotebookListModel::getNotebookById(int notebookId) const
    {
        if (notebookId <= 0) return std::nullopt;

        for (const auto& notebook : m_notebooks)
        {
            if (notebook.notebookId == notebookId) return notebook;
        }

        return std::nullopt;
    }
}
