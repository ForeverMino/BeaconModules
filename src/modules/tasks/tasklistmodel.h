#ifndef TASKLISTMODEL_H
#define TASKLISTMODEL_H

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QQmlEngine>
#include <QString>
#include <QVariant>
#include <cstdint>
#include <optional>
#include <vector>
#include "tasktypes.h"

namespace Beacon::Tasks
{

// Primary in-memory store for all tasks; filtered and sorted via TaskFilterProxyModel.
class TaskListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS

public:
    explicit TaskListModel(QObject* parent = nullptr);

    enum TaskRoles : std::uint16_t
    {
        taskIdRole = Qt::UserRole + 1,
        projectIdRole,
        titleRole,
        descriptionRole,
        priorityRole,
        priorityTextRole,
        categoryTagRole,
        colorHexRole,
        scheduledDateRole,
        scheduledDateDisplayRole,
        dueDateRole,
        dueDateDisplayRole,
        isCompletedRole,
        isOverdueRole,
        isTodayRole,
        isUpcomingRole,
        isInboxRole,
        completedAtRole,
        createdAtRole,
        updatedAtRole,
        sortOrderRole,
        subtaskCountRole,
        completedSubtaskCountRole,
        recurrenceRuleRole,
        recurrenceTextRole,
        estimatedMinutesRole,
        focusedMinutesRole,
        linkedNoteIdRole,
        linkedNoteIdsRole,
        parentTaskIdRole
    };

    QHash<int, QByteArray> roleNames() const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    void setTasks(std::vector<Task> tasks);
    bool addTask(const Task& task);
    bool updateTaskTitle(int taskId, const QString& title);
    bool updateTaskDescription(int taskId, const QString& description);
    bool updateTaskPriority(int taskId, Priority priority);
    bool updateTaskCategory(int taskId, const QString& categoryTag);
    bool updateTaskColor(int taskId, const QString& colorHex);
    bool updateTaskProject(int taskId, int projectId);
    bool updateTaskScheduledDate(int taskId, const QDate& scheduledDate);
    bool updateTaskDueDate(int taskId, const QDate& dueDate);
    bool updateTaskSortOrder(int taskId, int sortOrder);
    std::vector<std::pair<int, int>> updateTaskSortOrdersBatch(const std::vector<std::pair<int, int>>& taskOrders);
    bool updateTaskRecurrence(int taskId, RecurrenceRule rule);
    bool updateTaskEstimatedMinutes(int taskId, int minutes);
    bool addTaskFocusedMinutes(int taskId, int deltaMinutes);
    bool setTaskFocusedMinutes(int taskId, int focusedMinutes);
    bool updateTaskLinkedNote(int taskId, int noteId);
    bool addTaskLinkedNote(int taskId, int noteId);
    bool removeTaskLinkedNote(int taskId, int noteId);
    bool setTaskCompleted(int taskId, bool completed);
    void updateSubtaskCounts(int taskId, int totalCount, int completedCount);
    void clearProjectFromTasks(int projectId);
    void refreshDateRoles();
    bool removeTask(int taskId);
    int removeTasksByParent(int parentTaskId);
    int removeCompletedTasks();

    std::optional<Task> getTaskById(int taskId) const;
    const Task* findTaskById(int taskId) const;
    const Task* taskAt(int row) const;
    const std::vector<Task>& tasks() const { return m_tasks; }

private:
    void rebuildIdIndex();
    static QString formatDateDisplay(const QDate& date);

    std::vector<Task> m_tasks;
    QHash<int, int> m_idToRow;
};

} // namespace Beacon::Tasks

#endif // TASKLISTMODEL_H
