#include "tasklistmodel.h"
#include <QSet>
#include <algorithm>
#include <limits>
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
    roles[parentTaskIdRole] = "parentTaskId";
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
    case parentTaskIdRole:
        return task.parentTaskId;
    default:
        return {};
    }
}

void TaskListModel::rebuildIdIndex()
{
    m_idToRow.clear();
    m_idToRow.reserve(static_cast<qsizetype>(m_tasks.size()));
    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        m_idToRow.insert(m_tasks[i].taskId, static_cast<int>(i));
    }
}

void TaskListModel::setTasks(std::vector<Task> tasks)
{
    beginResetModel();
    m_tasks = std::move(tasks);
    rebuildIdIndex();
    endResetModel();
}

bool TaskListModel::addTask(const Task& task)
{
    if (task.taskId <= 0 || m_idToRow.contains(task.taskId))
    {
        return false;
    }

    const int newRow = static_cast<int>(m_tasks.size());
    beginInsertRows(QModelIndex(), newRow, newRow);
    m_tasks.push_back(task);
    m_idToRow.insert(task.taskId, newRow);
    endInsertRows();

    return true;
}

bool TaskListModel::updateTaskTitle(int taskId, const QString& title)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.title == title) return false;

    task.title = title;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {titleRole, updatedAtRole});
    return true;
}

bool TaskListModel::updateTaskDescription(int taskId, const QString& description)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.description == description) return false;

    task.description = description;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {descriptionRole, updatedAtRole});
    return true;
}

bool TaskListModel::updateTaskPriority(int taskId, Priority priority)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.priority == priority) return false;

    task.priority = priority;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {priorityRole, priorityTextRole, updatedAtRole});
    return true;
}

bool TaskListModel::updateTaskCategory(int taskId, const QString& categoryTag)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const QString normalized = categoryTag.trimmed().isEmpty() ? QStringLiteral("General") : categoryTag.trimmed();
    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.categoryTag == normalized) return false;

    task.categoryTag = normalized;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {categoryTagRole, updatedAtRole});
    return true;
}

bool TaskListModel::updateTaskColor(int taskId, const QString& colorHex)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const QString normalized = colorHex.trimmed();
    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.colorHex == normalized) return false;

    task.colorHex = normalized;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {colorHexRole, updatedAtRole});
    return true;
}

bool TaskListModel::updateTaskProject(int taskId, int projectId)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int normalizedProjectId = projectId > 0 ? projectId : 0;
    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.projectId == normalizedProjectId) return false;

    task.projectId = normalizedProjectId;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {projectIdRole, isInboxRole, updatedAtRole});
    return true;
}

bool TaskListModel::updateTaskScheduledDate(int taskId, const QDate& scheduledDate)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.scheduledDate == scheduledDate) return false;

    task.scheduledDate = scheduledDate;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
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

bool TaskListModel::updateTaskDueDate(int taskId, const QDate& dueDate)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.dueDate == dueDate) return false;

    task.dueDate = dueDate;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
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

bool TaskListModel::updateTaskSortOrder(int taskId, int sortOrder)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.sortOrder == sortOrder) return false;

    task.sortOrder = sortOrder;
    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {sortOrderRole});
    return true;
}

std::vector<std::pair<int, int>> TaskListModel::updateTaskSortOrdersBatch(
    const std::vector<std::pair<int, int>>& taskOrders)
{
    std::vector<std::pair<int, int>> dirty;
    dirty.reserve(taskOrders.size());
    int minRow = std::numeric_limits<int>::max();
    int maxRow = -1;

    for (const auto& [taskId, sortOrder] : taskOrders)
    {
        const auto it = m_idToRow.constFind(taskId);
        if (it == m_idToRow.cend()) continue;

        const int row = it.value();
        Task& task = m_tasks[static_cast<size_t>(row)];
        if (task.sortOrder == sortOrder) continue;

        task.sortOrder = sortOrder;
        dirty.emplace_back(taskId, sortOrder);
        minRow = std::min(minRow, row);
        maxRow = std::max(maxRow, row);
    }

    if (maxRow >= minRow)
    {
        // Single range dataChanged lets QSortFilterProxyModel re-sort in-place via layoutChanged
        // without resetting the model or destroying any ListView delegates.
        emit dataChanged(index(minRow), index(maxRow), {sortOrderRole});
    }
    return dirty;
}

bool TaskListModel::updateTaskRecurrence(int taskId, RecurrenceRule rule)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.recurrenceRule == rule) return false;

    task.recurrenceRule = rule;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {recurrenceRuleRole, recurrenceTextRole, updatedAtRole});
    return true;
}

bool TaskListModel::updateTaskEstimatedMinutes(int taskId, int minutes)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int normalized = std::max(0, minutes);
    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.estimatedMinutes == normalized) return false;

    task.estimatedMinutes = normalized;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {estimatedMinutesRole, updatedAtRole});
    return true;
}

bool TaskListModel::addTaskFocusedMinutes(int taskId, int deltaMinutes)
{
    if (deltaMinutes <= 0) return false;
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    task.focusedMinutes += deltaMinutes;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {focusedMinutesRole, updatedAtRole});
    return true;
}

bool TaskListModel::setTaskFocusedMinutes(int taskId, int focusedMinutes)
{
    const int normalized = std::max(0, focusedMinutes);
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.focusedMinutes == normalized) return false;

    task.focusedMinutes = normalized;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {focusedMinutesRole, updatedAtRole});
    return true;
}

bool TaskListModel::updateTaskLinkedNote(int taskId, int noteId)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int normalized = std::max(0, noteId);
    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];

    const std::vector<int> nextIds = normalized > 0 ? std::vector<int>{normalized} : std::vector<int>{};
    if (task.linkedNoteId == normalized && task.linkedNoteIds == nextIds) return false;

    task.linkedNoteIds = nextIds;
    task.linkedNoteId = normalized;
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {linkedNoteIdRole, linkedNoteIdsRole, updatedAtRole});
    return true;
}

bool TaskListModel::addTaskLinkedNote(int taskId, int noteId)
{
    if (noteId <= 0) return false;
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (std::ranges::find(task.linkedNoteIds, noteId) != task.linkedNoteIds.end()) return false;

    task.linkedNoteIds.push_back(noteId);
    task.linkedNoteId = task.linkedNoteIds.front();
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {linkedNoteIdRole, linkedNoteIdsRole, updatedAtRole});
    return true;
}

bool TaskListModel::removeTaskLinkedNote(int taskId, int noteId)
{
    if (noteId <= 0) return false;
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    const auto nidIt = std::ranges::find(task.linkedNoteIds, noteId);
    if (nidIt == task.linkedNoteIds.end()) return false;

    task.linkedNoteIds.erase(nidIt);
    task.linkedNoteId = task.linkedNoteIds.empty() ? 0 : task.linkedNoteIds.front();
    task.updatedAt = QDateTime::currentDateTime();

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {linkedNoteIdRole, linkedNoteIdsRole, updatedAtRole});
    return true;
}

bool TaskListModel::setTaskCompleted(int taskId, bool completed)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.isCompleted == completed) return false;

    const QDateTime now = QDateTime::currentDateTime();
    task.isCompleted = completed;
    task.completedAt = completed ? now : QDateTime();
    task.updatedAt = now;

    const QModelIndex modelIndex = index(row);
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

void TaskListModel::updateSubtaskCounts(int taskId, int totalCount, int completedCount)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return;

    const int row = it.value();
    Task& task = m_tasks[static_cast<size_t>(row)];
    if (task.subtaskCount == totalCount && task.completedSubtaskCount == completedCount) return;

    task.subtaskCount = totalCount;
    task.completedSubtaskCount = completedCount;

    const QModelIndex modelIndex = index(row);
    emit dataChanged(modelIndex, modelIndex, {subtaskCountRole, completedSubtaskCountRole});
}

void TaskListModel::clearProjectFromTasks(int projectId)
{
    if (projectId <= 0) return;

    int firstChanged = -1;
    int lastChanged = -1;
    for (size_t i = 0; i < m_tasks.size(); ++i)
    {
        if (m_tasks[i].projectId == projectId)
        {
            m_tasks[i].projectId = 0;
            const int row = static_cast<int>(i);
            if (firstChanged < 0) firstChanged = row;
            lastChanged = row;
        }
    }

    if (firstChanged >= 0)
    {
        emit dataChanged(index(firstChanged), index(lastChanged), {projectIdRole, isInboxRole});
    }
}

void TaskListModel::refreshDateRoles()
{
    if (m_tasks.empty()) return;
    emit dataChanged(index(0), index(static_cast<int>(m_tasks.size()) - 1), {
        scheduledDateDisplayRole,
        dueDateDisplayRole,
        isOverdueRole,
        isTodayRole,
        isUpcomingRole
    });
}

bool TaskListModel::removeTask(int taskId)
{
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return false;

    const int row = it.value();
    beginRemoveRows(QModelIndex(), row, row);
    m_tasks.erase(m_tasks.begin() + row);
    rebuildIdIndex();
    endRemoveRows();
    return true;
}

int TaskListModel::removeTasksByParent(int parentTaskId)
{
    if (parentTaskId <= 0) return 0;
    const auto childCount = std::ranges::count_if(m_tasks, [parentTaskId](const Task& task) {
        return task.parentTaskId == parentTaskId;
    });
    if (childCount == 0) return 0;

    beginResetModel();
    std::erase_if(m_tasks, [parentTaskId](const Task& task) {
        return task.parentTaskId == parentTaskId;
    });
    rebuildIdIndex();
    endResetModel();
    return static_cast<int>(childCount);
}

int TaskListModel::removeCompletedTasks()
{
    QSet<int> removedRootIds;
    for (const auto& task : m_tasks)
    {
        if (task.parentTaskId <= 0 && task.isCompleted)
        {
            removedRootIds.insert(task.taskId);
        }
    }

    if (removedRootIds.isEmpty())
    {
        return 0;
    }

    beginResetModel();
    std::erase_if(m_tasks, [&removedRootIds](const Task& task) {
        return removedRootIds.contains(task.taskId) || removedRootIds.contains(task.parentTaskId);
    });
    rebuildIdIndex();
    endResetModel();

    return static_cast<int>(removedRootIds.size());
}

const Task* TaskListModel::findTaskById(int taskId) const
{
    if (taskId <= 0) return nullptr;
    const auto it = m_idToRow.constFind(taskId);
    if (it == m_idToRow.cend()) return nullptr;
    return &m_tasks[static_cast<size_t>(it.value())];
}

std::optional<Task> TaskListModel::getTaskById(int taskId) const
{
    if (const Task* task = findTaskById(taskId))
    {
        return *task;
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
