#include "subtasklistmodel.h"
#include <utility>

namespace Beacon::Tasks
{

SubtaskListModel::SubtaskListModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

QHash<int, QByteArray> SubtaskListModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    roles[subtaskIdRole] = "subtaskId";
    roles[taskIdRole] = "taskId";
    roles[titleRole] = "title";
    roles[isCompletedRole] = "isCompleted";
    roles[sortOrderRole] = "sortOrder";
    return roles;
}

int SubtaskListModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid())
    {
        return 0;
    }

    return static_cast<int>(m_subtasks.size());
}

QVariant SubtaskListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(m_subtasks.size()))
    {
        return {};
    }

    const Subtask& subtask = m_subtasks[static_cast<size_t>(index.row())];

    switch (role)
    {
    case subtaskIdRole:
        return subtask.subtaskId;
    case taskIdRole:
        return subtask.taskId;
    case titleRole:
        return subtask.title;
    case isCompletedRole:
        return subtask.isCompleted;
    case sortOrderRole:
        return subtask.sortOrder;
    default:
        return {};
    }
}

void SubtaskListModel::setSubtasks(std::vector<Subtask> subtasks)
{
    beginResetModel();
    m_subtasks = std::move(subtasks);
    endResetModel();
}

void SubtaskListModel::clear()
{
    if (m_subtasks.empty())
    {
        return;
    }

    beginResetModel();
    m_subtasks.clear();
    endResetModel();
}

bool SubtaskListModel::addSubtask(const Subtask& subtask)
{
    if (subtask.subtaskId <= 0)
    {
        return false;
    }

    for (const auto& existing : m_subtasks)
    {
        if (existing.subtaskId == subtask.subtaskId)
        {
            return false;
        }
    }

    const int newRow = static_cast<int>(m_subtasks.size());
    beginInsertRows(QModelIndex(), newRow, newRow);
    m_subtasks.push_back(subtask);
    endInsertRows();

    return true;
}

bool SubtaskListModel::toggleSubtask(int subtaskId)
{
    if (subtaskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_subtasks.size(); ++i)
    {
        if (m_subtasks[i].subtaskId == subtaskId)
        {
            m_subtasks[i].isCompleted = !m_subtasks[i].isCompleted;
            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {isCompletedRole});
            return true;
        }
    }

    return false;
}

bool SubtaskListModel::setSubtaskCompleted(int subtaskId, bool completed)
{
    if (subtaskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_subtasks.size(); ++i)
    {
        if (m_subtasks[i].subtaskId == subtaskId)
        {
            if (m_subtasks[i].isCompleted == completed)
            {
                return true;
            }

            m_subtasks[i].isCompleted = completed;
            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {isCompletedRole});
            return true;
        }
    }

    return false;
}

bool SubtaskListModel::updateSubtaskTitle(int subtaskId, const QString& title)
{
    if (subtaskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_subtasks.size(); ++i)
    {
        if (m_subtasks[i].subtaskId == subtaskId)
        {
            if (m_subtasks[i].title == title)
            {
                return true;
            }

            m_subtasks[i].title = title;
            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {titleRole});
            return true;
        }
    }

    return false;
}

bool SubtaskListModel::removeSubtask(int subtaskId)
{
    if (subtaskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_subtasks.size(); ++i)
    {
        if (m_subtasks[i].subtaskId == subtaskId)
        {
            const int row = static_cast<int>(i);
            beginRemoveRows(QModelIndex(), row, row);
            m_subtasks.erase(m_subtasks.begin() + row);
            endRemoveRows();
            return true;
        }
    }

    return false;
}

std::optional<Subtask> SubtaskListModel::getSubtaskById(int subtaskId) const
{
    if (subtaskId <= 0)
    {
        return std::nullopt;
    }

    for (const auto& subtask : m_subtasks)
    {
        if (subtask.subtaskId == subtaskId)
        {
            return subtask;
        }
    }

    return std::nullopt;
}

SubtaskSummary SubtaskListModel::currentSummary() const
{
    SubtaskSummary summary;
    summary.total = static_cast<int>(m_subtasks.size());

    for (const auto& subtask : m_subtasks)
    {
        if (subtask.isCompleted)
        {
            ++summary.completed;
        }
    }

    return summary;
}

} // namespace Beacon::Tasks
