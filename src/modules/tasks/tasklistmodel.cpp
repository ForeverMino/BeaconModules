#include "tasklistmodel.h"
#include <QDateTime>
#include <algorithm>
#include <utility>

namespace Beacon::Tasks
{

TaskListModel::TaskListModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

QHash<int, QByteArray> TaskListModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    roles[taskIdRole] = "taskId";
    roles[projectIdRole] = "projectId";
    roles[titleRole] = "title";
    roles[descriptionRole] = "description";
    roles[priorityRole] = "priority";
    roles[priorityTextRole] = "priorityText";
    roles[categoryTagRole] = "categoryTag";
    roles[colorHexRole] = "colorHex";
    roles[scheduledDateRole] = "scheduledDate";
    roles[scheduledDateDisplayRole] = "scheduledDateDisplay";
    roles[dueDateRole] = "dueDate";
    roles[dueDateDisplayRole] = "dueDateDisplay";
    roles[isCompletedRole] = "isCompleted";
    roles[isOverdueRole] = "isOverdue";
    roles[isTodayRole] = "isToday";
    roles[isUpcomingRole] = "isUpcoming";
    roles[isInboxRole] = "isInbox";
    roles[completedAtRole] = "completedAt";
    roles[createdAtRole] = "createdAt";
    roles[updatedAtRole] = "updatedAt";
    roles[sortOrderRole] = "sortOrder";
    roles[subtaskCountRole] = "subtaskCount";
    roles[completedSubtaskCountRole] = "completedSubtaskCount";
    roles[recurrenceRuleRole] = "recurrenceRule";
    roles[recurrenceTextRole] = "recurrenceText";
    roles[estimatedMinutesRole] = "estimatedMinutes";
    roles[focusedMinutesRole] = "focusedMinutes";
    roles[linkedNoteIdRole] = "linkedNoteId";
    roles[linkedNoteIdsRole] = "linkedNoteIds";
    return roles;
}

int TaskListModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid())
    {
        return 0;
    }

    return static_cast<int>(m_tasks.size());
}

QVariant TaskListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(m_tasks.size()))
    {
        return {};
    }

    const Task& task = m_tasks[static_cast<size_t>(index.row())];

    switch (role)
    {
    case taskIdRole:
        return task.taskId;
    case projectIdRole:
        return task.projectId;
    case titleRole:
        return task.title;
    case descriptionRole:
        return task.description;
    case priorityRole:
        return static_cast<int>(task.priority);
    case priorityTextRole:
        return priorityToString(task.priority);
    case categoryTagRole:
        return task.categoryTag;
    case colorHexRole:
        return task.colorHex;
    case scheduledDateRole:
        return task.scheduledDate.isValid() ? task.scheduledDate.toString(Qt::ISODate) : QString();
    case scheduledDateDisplayRole:
        return formatDateDisplay(task.scheduledDate);
    case dueDateRole:
        return task.dueDate.isValid() ? task.dueDate.toString(Qt::ISODate) : QString();
    case dueDateDisplayRole:
        return formatDateDisplay(task.dueDate);
    case isCompletedRole:
        return task.isCompleted;
    case isOverdueRole:
        return task.isOverdue();
    case isTodayRole:
        return task.isToday();
    case isUpcomingRole:
        return task.isUpcoming();
    case isInboxRole:
        return task.isInbox();
    case completedAtRole:
        return task.completedAt;
    case createdAtRole:
        return task.createdAt;
    case updatedAtRole:
        return task.updatedAt;
    case sortOrderRole:
        return task.sortOrder;
    case subtaskCountRole:
        return task.subtaskCount;
    case completedSubtaskCountRole:
        return task.completedSubtaskCount;
    case recurrenceRuleRole:
        return static_cast<int>(task.recurrenceRule);
    case recurrenceTextRole:
        return recurrenceToString(task.recurrenceRule);
    case estimatedMinutesRole:
        return task.estimatedMinutes;
    case focusedMinutesRole:
        return task.focusedMinutes;
    case linkedNoteIdRole:
        return task.linkedNoteId;
    case linkedNoteIdsRole:
    {
        QVariantList ids;
        ids.reserve(static_cast<qsizetype>(task.linkedNoteIds.size()));
        for (int nid : task.linkedNoteIds)
        {
            ids.append(nid);
        }
        return ids;
    }
    default:
        return {};
    }
}

void TaskListModel::setTasks(std::vector<Task> tasks)
{
    beginResetModel();
    m_tasks = std::move(tasks);
    endResetModel();
}

bool TaskListModel::addTask(const Task& task)
{
    if (task.taskId <= 0)
    {
        return false;
    }

    for (const auto& existing : m_tasks)
    {
        if (existing.taskId == task.taskId)
        {
            return false;
        }
    }

    const int newRow = static_cast<int>(m_tasks.size());
    beginInsertRows(QModelIndex(), newRow, newRow);
    m_tasks.push_back(task);
    endInsertRows();

    return true;
}

bool TaskListModel::updateTaskTitle(int taskId, const QString& title)
{
    if (taskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].title == title)
            {
                return true;
            }

            m_tasks[i].title = title;
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {titleRole, updatedAtRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::updateTaskDescription(int taskId, const QString& description)
{
    if (taskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].description == description)
            {
                return true;
            }

            m_tasks[i].description = description;
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {descriptionRole, updatedAtRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::updateTaskPriority(int taskId, Priority priority)
{
    if (taskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].priority == priority)
            {
                return true;
            }

            m_tasks[i].priority = priority;
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {priorityRole, priorityTextRole, updatedAtRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::updateTaskCategory(int taskId, const QString& categoryTag)
{
    if (taskId <= 0)
    {
        return false;
    }

    const QString normalized = categoryTag.trimmed().isEmpty() ? QStringLiteral("General") : categoryTag.trimmed();

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].categoryTag == normalized)
            {
                return true;
            }

            m_tasks[i].categoryTag = normalized;
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {categoryTagRole, updatedAtRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::updateTaskColor(int taskId, const QString& colorHex)
{
    if (taskId <= 0)
    {
        return false;
    }

    const QString normalized = colorHex.trimmed();

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].colorHex == normalized)
            {
                return true;
            }

            m_tasks[i].colorHex = normalized;
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {colorHexRole, updatedAtRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::updateTaskProject(int taskId, int projectId)
{
    if (taskId <= 0)
    {
        return false;
    }

    const int normalizedProjectId = (projectId > 0) ? projectId : 0;

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].projectId == normalizedProjectId)
            {
                return true;
            }

            m_tasks[i].projectId = normalizedProjectId;
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {projectIdRole, isInboxRole, updatedAtRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::updateTaskScheduledDate(int taskId, const QDate& scheduledDate)
{
    if (taskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].scheduledDate == scheduledDate)
            {
                return true;
            }

            m_tasks[i].scheduledDate = scheduledDate;
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {
                scheduledDateRole,
                scheduledDateDisplayRole,
                isTodayRole,
                isUpcomingRole,
                isInboxRole,
                updatedAtRole
            });
            return true;
        }
    }

    return false;
}

bool TaskListModel::updateTaskDueDate(int taskId, const QDate& dueDate)
{
    if (taskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].dueDate == dueDate)
            {
                return true;
            }

            m_tasks[i].dueDate = dueDate;
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {
                dueDateRole,
                dueDateDisplayRole,
                isOverdueRole,
                isTodayRole,
                isUpcomingRole,
                isInboxRole,
                updatedAtRole
            });
            return true;
        }
    }

    return false;
}

bool TaskListModel::updateTaskSortOrder(int taskId, int sortOrder)
{
    if (taskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].sortOrder == sortOrder)
            {
                return true;
            }

            m_tasks[i].sortOrder = sortOrder;
            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {sortOrderRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::updateTaskRecurrence(int taskId, RecurrenceRule rule)
{
    if (taskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].recurrenceRule == rule)
            {
                return true;
            }

            m_tasks[i].recurrenceRule = rule;
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {recurrenceRuleRole, recurrenceTextRole, updatedAtRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::updateTaskEstimatedMinutes(int taskId, int minutes)
{
    if (taskId <= 0)
    {
        return false;
    }

    const int normalized = std::max(0, minutes);

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].estimatedMinutes == normalized)
            {
                return true;
            }

            m_tasks[i].estimatedMinutes = normalized;
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {estimatedMinutesRole, updatedAtRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::addTaskFocusedMinutes(int taskId, int deltaMinutes)
{
    if (taskId <= 0 || deltaMinutes <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            m_tasks[i].focusedMinutes += deltaMinutes;
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {focusedMinutesRole, updatedAtRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::updateTaskLinkedNote(int taskId, int noteId)
{
    if (taskId <= 0)
    {
        return false;
    }

    const int normalized = std::max(0, noteId);

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            m_tasks[i].linkedNoteIds.clear();
            if (normalized > 0)
            {
                m_tasks[i].linkedNoteIds.push_back(normalized);
            }
            m_tasks[i].linkedNoteId = normalized;
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {linkedNoteIdRole, linkedNoteIdsRole, updatedAtRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::addTaskLinkedNote(int taskId, int noteId)
{
    if (taskId <= 0 || noteId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            auto& ids = m_tasks[i].linkedNoteIds;
            if (std::find(ids.begin(), ids.end(), noteId) != ids.end())
            {
                return true;
            }
            ids.push_back(noteId);
            m_tasks[i].linkedNoteId = ids.front();
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {linkedNoteIdRole, linkedNoteIdsRole, updatedAtRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::removeTaskLinkedNote(int taskId, int noteId)
{
    if (taskId <= 0 || noteId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            auto& ids = m_tasks[i].linkedNoteIds;
            const auto it = std::find(ids.begin(), ids.end(), noteId);
            if (it == ids.end())
            {
                return false;
            }
            ids.erase(it);
            m_tasks[i].linkedNoteId = ids.empty() ? 0 : ids.front();
            m_tasks[i].updatedAt = QDateTime::currentDateTime();

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {linkedNoteIdRole, linkedNoteIdsRole, updatedAtRole});
            return true;
        }
    }

    return false;
}

bool TaskListModel::setTaskCompleted(int taskId, bool completed)
{
    if (taskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].isCompleted == completed)
            {
                return true;
            }

            const QDateTime now = QDateTime::currentDateTime();
            m_tasks[i].isCompleted = completed;
            m_tasks[i].completedAt = completed ? now : QDateTime();
            m_tasks[i].updatedAt = now;

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {
                isCompletedRole,
                completedAtRole,
                isOverdueRole,
                isTodayRole,
                isUpcomingRole,
                isInboxRole,
                updatedAtRole
            });
            return true;
        }
    }

    return false;
}

void TaskListModel::updateSubtaskCounts(int taskId, int totalCount, int completedCount)
{
    if (taskId <= 0)
    {
        return;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            if (m_tasks[i].subtaskCount == totalCount && m_tasks[i].completedSubtaskCount == completedCount)
            {
                return;
            }

            m_tasks[i].subtaskCount = totalCount;
            m_tasks[i].completedSubtaskCount = completedCount;

            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {subtaskCountRole, completedSubtaskCountRole});
            return;
        }
    }
}

void TaskListModel::clearProjectFromTasks(int projectId)
{
    if (projectId <= 0)
    {
        return;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].projectId == projectId)
        {
            m_tasks[i].projectId = 0;
            const QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {projectIdRole, isInboxRole});
        }
    }
}

bool TaskListModel::removeTask(int taskId)
{
    if (taskId <= 0)
    {
        return false;
    }

    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].taskId == taskId)
        {
            const int row = static_cast<int>(i);
            beginRemoveRows(QModelIndex(), row, row);
            m_tasks.erase(m_tasks.begin() + row);
            endRemoveRows();
            return true;
        }
    }

    return false;
}

int TaskListModel::removeCompletedTasks()
{
    const auto completedCount = std::count_if(m_tasks.begin(), m_tasks.end(), [](const Task& task) {
        return task.isCompleted;
    });

    if (completedCount == 0)
    {
        return 0;
    }

    beginResetModel();
    m_tasks.erase(
        std::remove_if(m_tasks.begin(), m_tasks.end(), [](const Task& task) {
            return task.isCompleted;
        }),
        m_tasks.end());
    endResetModel();

    return static_cast<int>(completedCount);
}

std::optional<Task> TaskListModel::getTaskById(int taskId) const
{
    if (taskId <= 0)
    {
        return std::nullopt;
    }

    for (const auto& task : m_tasks)
    {
        if (task.taskId == taskId)
        {
            return task;
        }
    }

    return std::nullopt;
}

const Task* TaskListModel::taskAt(int row) const
{
    if (row < 0 || row >= static_cast<int>(m_tasks.size()))
    {
        return nullptr;
    }

    return &m_tasks[static_cast<size_t>(row)];
}

QString TaskListModel::formatDateDisplay(const QDate& date)
{
    if (!date.isValid())
    {
        return {};
    }

    const QDate today = QDate::currentDate();
    if (date == today)
    {
        return QStringLiteral("Today");
    }
    if (date == today.addDays(1))
    {
        return QStringLiteral("Tomorrow");
    }
    if (date == today.addDays(-1))
    {
        return QStringLiteral("Yesterday");
    }
    if (date.year() == today.year())
    {
        return date.toString(QStringLiteral("MMM d"));
    }

    return date.toString(QStringLiteral("MMM d, yyyy"));
}

} // namespace Beacon::Tasks
