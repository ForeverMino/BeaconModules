#include "taskmanager.h"
#include <QDate>
#include <QDateTime>
#include <QHash>
#include <utility>

namespace Beacon::Tasks
{
    TaskManager::TaskManager(QObject *parent) : QObject(parent), m_taskListModel(this),
                            m_taskProxyModel(this), m_projectListModel(this),
                            m_subtaskListModel(this), m_debouncedSaver([this](int taskId)
                            {
                                std::optional<Task> task = m_taskListModel.getTaskById(taskId);
                                if (task) m_taskRepository.updateTask(*task);
                            }, 400, this)
    {
        m_taskProxyModel.setSourceModel(&m_taskListModel);
        if (m_taskRepository.initialize())
        {
            m_projectListModel.setProjects(m_taskRepository.loadAllProjects());
            m_taskListModel.setTasks(m_taskRepository.loadAllTasks());
            recomputeCounts();
        }
    }

    TaskManager::~TaskManager()
    {
        m_debouncedSaver.flush();
    }

    void TaskManager::selectView(int viewMode)
    {
        if (viewMode < 0 || viewMode > static_cast<int>(TaskFilterProxyModel::ViewMode::Logbook)) return;
        const auto mode =  static_cast<TaskFilterProxyModel::ViewMode>(viewMode);

        m_taskProxyModel.setViewMode(mode);
        if (mode != TaskFilterProxyModel::ViewMode::Project) m_taskProxyModel.setProjectFilter(0);

        emit filterStateChanged();
    }

    void TaskManager::selectProject(int projectId)
    {
        if (projectId <= 0) return;

        m_taskProxyModel.setProjectFilter(projectId);
        m_taskProxyModel.setViewMode(TaskFilterProxyModel::ViewMode::Project);

        emit filterStateChanged();
    }

    void TaskManager::setPriorityFilter(int priority)
    {
        m_taskProxyModel.setPriorityFilter(priority);
        emit filterStateChanged();
    }

    void TaskManager::setCategoryFilter(const QString &category)
    {
        m_taskProxyModel.setCategoryFilter(category);
        emit filterStateChanged();
    }

    void TaskManager::setSearchQuery(const QString &query)
    {
        m_taskProxyModel.setSearchQuery(query);
        emit filterStateChanged();
    }

    void TaskManager::clearFilters()
    {
        m_taskProxyModel.clearFilters();
        emit filterStateChanged();
    }

    void TaskManager::selectTask(int taskId)
    {
        int normalizedTaskId = taskId;
        if (taskId <= 0) normalizedTaskId = 0;

        if (m_selectedTaskId == normalizedTaskId) return;
        m_selectedTaskId = normalizedTaskId;

        if (m_selectedTaskId > 0)
            m_subtaskListModel.setSubtasks(m_taskRepository.loadSubtasksForTask(m_selectedTaskId));
        else m_subtaskListModel.clear();

        emit selectedTaskChanged();
    }

    int TaskManager::createTask(const QString &title, int projectId, const QString &scheduledDateIso,
        const QString &dueDateIso, int priority, const QString &categoryTag)
    {
        const QString trimmedTitle = title.trimmed();
        if (trimmedTitle.isEmpty()) return -1;

        Task newTask;
        newTask.title = trimmedTitle;
        newTask.projectId = (projectId > 0) ? projectId : 0;
        newTask.priority = priorityFromInt(priority);

        QString trimmedCategoryTag = categoryTag.trimmed();
        if (trimmedCategoryTag.isEmpty()) trimmedCategoryTag = "General";
        newTask.categoryTag = trimmedCategoryTag;

        if (!scheduledDateIso.isEmpty())
            newTask.scheduledDate = QDate::fromString(scheduledDateIso, Qt::ISODate);

        if (!dueDateIso.isEmpty())
            newTask.dueDate = QDate::fromString(dueDateIso, Qt::ISODate);

        if (m_taskProxyModel.viewMode() == TaskFilterProxyModel::ViewMode::Today
            && !newTask.scheduledDate.isValid() && !newTask.dueDate.isValid())
        {
            newTask.scheduledDate = QDate::currentDate();
        }

        if (m_taskProxyModel.viewMode() == TaskFilterProxyModel::ViewMode::Project && newTask.projectId <= 0)
            newTask.projectId = m_taskProxyModel.projectFilter();

        newTask.createdAt = newTask.updatedAt = QDateTime::currentDateTime();
        newTask.sortOrder = static_cast<int>(m_taskListModel.tasks().size());

        const int newId = m_taskRepository.insertTask(newTask);
        if (newId <= 0) return -1;
        newTask.taskId = newId;
        m_taskListModel.addTask(newTask);

        recomputeCounts();
        return newId;
    }

    bool TaskManager::updateTaskTitle(int taskId, const QString &title)
    {
        const QString trimmed = title.trimmed();
        if (taskId <= 0 || trimmed.isEmpty()) return false;

        if (!m_taskListModel.updateTaskTitle(taskId, trimmed)) return false;

        m_debouncedSaver.markDirty(taskId);
        return true;
    }

    bool TaskManager::updateTaskDescription(int taskId, const QString &description)
    {
        if (taskId <= 0) return false;

        if (!m_taskListModel.updateTaskDescription(taskId, description)) return false;

        m_debouncedSaver.markDirty(taskId);
        return true;
    }

    bool TaskManager::updateTaskPriority(int taskId, int priority)
    {
        if (taskId <= 0) return false;

        if (!m_taskListModel.updateTaskPriority(taskId, priorityFromInt(priority))) return false;

        if (const auto task = m_taskListModel.getTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            return m_taskRepository.updateTask(*task);
        }

        return false;
    }

    bool TaskManager::updateTaskCategory(int taskId, const QString &categoryTag)
    {
        if (taskId <= 0) return false;

        if (!m_taskListModel.updateTaskCategory(taskId, categoryTag)) return false;

        if (const auto task = m_taskListModel.getTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            return m_taskRepository.updateTask(*task);
        }

        return false;
    }

    bool TaskManager::updateTaskProject(int taskId, int projectId)
    {
        if (taskId <= 0) return false;

        if (!m_taskListModel.updateTaskProject(taskId, projectId)) return false;

        if (const auto task = m_taskListModel.getTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            const bool saved = m_taskRepository.updateTask(*task);
            recomputeCounts();
            return saved;
        }

        return false;
    }

    bool TaskManager::updateTaskScheduledDate(int taskId, const QString &isoDate)
    {
        if (taskId <= 0) return false;

        const QString trimmed = isoDate.trimmed();
        const QDate parsedDate = trimmed.isEmpty() ? QDate() : QDate::fromString(trimmed, Qt::ISODate);
        if (!trimmed.isEmpty() && !parsedDate.isValid()) return false;

        if (!m_taskListModel.updateTaskScheduledDate(taskId, parsedDate)) return false;

        if (const auto task = m_taskListModel.getTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            const bool saved = m_taskRepository.updateTask(*task);
            recomputeCounts();
            return saved;
        }

        return false;
    }

    bool TaskManager::updateTaskDueDate(int taskId, const QString &isoDate)
    {
        if (taskId <= 0) return false;

        const QString trimmed = isoDate.trimmed();
        const QDate parsedDate = trimmed.isEmpty() ? QDate() : QDate::fromString(trimmed, Qt::ISODate);
        if (!trimmed.isEmpty() && !parsedDate.isValid()) return false;

        if (!m_taskListModel.updateTaskDueDate(taskId, parsedDate)) return false;

        if (const auto task = m_taskListModel.getTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            const bool saved = m_taskRepository.updateTask(*task);
            recomputeCounts();
            return saved;
        }

        return false;
    }

    bool TaskManager::toggleTaskCompleted(int taskId)
    {
        const auto existing = m_taskListModel.getTaskById(taskId);
        if (!existing) return false;

        m_taskListModel.setTaskCompleted(taskId, !existing->isCompleted);

        const auto updated = m_taskListModel.getTaskById(taskId);
        if (!updated) return false;

        m_debouncedSaver.remove(taskId);
        const bool saved = m_taskRepository.updateTask(*updated);
        recomputeCounts();
        return saved;
    }

    bool TaskManager::deleteTask(int taskId)
    {
        if (taskId <= 0) return false;

        if (!m_taskRepository.deleteTask(taskId)) return false;

        m_debouncedSaver.remove(taskId);

        if (m_selectedTaskId == taskId)
        {
            m_selectedTaskId = 0;
            m_subtaskListModel.clear();
            emit selectedTaskChanged();
        }

        m_taskListModel.removeTask(taskId);
        recomputeCounts();
        return true;
    }

    bool TaskManager::clearLogbook()
    {
        if (!m_taskRepository.deleteCompletedTasks()) return false;

        for (const auto& task : m_taskListModel.tasks())
        {
            if (task.isCompleted)
            {
                m_debouncedSaver.remove(task.taskId);
            }
        }

        if (const auto selected = m_taskListModel.getTaskById(m_selectedTaskId);
            selected && selected->isCompleted)
        {
            m_selectedTaskId = 0;
            m_subtaskListModel.clear();
            emit selectedTaskChanged();
        }

        m_taskListModel.removeCompletedTasks();
        recomputeCounts();
        return true;
    }

    QVariantMap TaskManager::getTaskDetails(int taskId) const
    {
        const auto task = m_taskListModel.getTaskById(taskId);
        if (!task) return {};

        QVariantMap details;
        details.insert(QStringLiteral("taskId"), task->taskId);
        details.insert(QStringLiteral("projectId"), task->projectId);
        details.insert(QStringLiteral("title"), task->title);
        details.insert(QStringLiteral("description"), task->description);
        details.insert(QStringLiteral("priority"), static_cast<int>(task->priority));
        details.insert(QStringLiteral("priorityText"), priorityToString(task->priority));
        details.insert(QStringLiteral("categoryTag"), task->categoryTag);
        details.insert(QStringLiteral("scheduledDate"),
                       task->scheduledDate.isValid() ? task->scheduledDate.toString(Qt::ISODate) : QString());
        details.insert(QStringLiteral("dueDate"),
                       task->dueDate.isValid() ? task->dueDate.toString(Qt::ISODate) : QString());
        details.insert(QStringLiteral("isCompleted"), task->isCompleted);
        details.insert(QStringLiteral("isOverdue"), task->isOverdue());
        details.insert(QStringLiteral("subtaskCount"), task->subtaskCount);
        details.insert(QStringLiteral("completedSubtaskCount"), task->completedSubtaskCount);
        return details;
    }

    int TaskManager::createProject(const QString &name, const QString &colorHex)
    {
        const QString trimmedName = name.trimmed();
        if (trimmedName.isEmpty()) return -1;

        const QString trimmedColor = colorHex.trimmed();

        Project newProject;
        newProject.name = trimmedName;
        newProject.colorHex = !trimmedColor.isEmpty() ? trimmedColor : QStringLiteral("#2E8B82");
        newProject.sortOrder = static_cast<int>(m_projectListModel.projects().size());
        newProject.createdAt = QDateTime::currentDateTime();

        const int newId = m_taskRepository.insertProject(newProject);
        if (newId <= 0) return -1;

        newProject.projectId = newId;
        m_projectListModel.addProject(newProject);

        return newId;
    }

    bool TaskManager::updateProject(int projectId, const QString &name, const QString &colorHex)
    {
        const QString trimmedName = name.trimmed();
        if (projectId <= 0 || trimmedName.isEmpty()) return false;

        auto existing = m_projectListModel.getProjectById(projectId);
        if (!existing) return false;

        const QString trimmedColor = colorHex.trimmed();
        existing->name = trimmedName;
        existing->colorHex = !trimmedColor.isEmpty() ? trimmedColor : existing->colorHex;

        if (!m_taskRepository.updateProject(*existing)) return false;

        return m_projectListModel.updateProject(projectId, existing->name, existing->colorHex);
    }

    bool TaskManager::deleteProject(int projectId)
    {
        if (projectId <= 0) return false;

        if (!m_taskRepository.deleteProject(projectId)) return false;
        m_projectListModel.removeProject(projectId);
        m_taskListModel.clearProjectFromTasks(projectId);

        if (m_taskProxyModel.viewMode() == TaskFilterProxyModel::ViewMode::Project
            && m_taskProxyModel.projectFilter() == projectId)
        {
            selectView(static_cast<int>(TaskFilterProxyModel::ViewMode::Inbox));
        }

        recomputeCounts();
        return true;
    }

    int TaskManager::createSubtask(int taskId, const QString &title)
    {
        const QString trimmedTitle = title.trimmed();
        if (taskId <= 0 || trimmedTitle.isEmpty()) return -1;

        Subtask newSubtask;
        newSubtask.taskId = taskId;
        newSubtask.title = trimmedTitle;
        newSubtask.isCompleted = false;
        newSubtask.sortOrder = (taskId == m_selectedTaskId)
            ? static_cast<int>(m_subtaskListModel.subtasks().size())
            : 0;

        const int newId = m_taskRepository.insertSubtask(newSubtask);
        if (newId <= 0) return -1;

        newSubtask.subtaskId = newId;

        if (taskId == m_selectedTaskId)
        {
            m_subtaskListModel.addSubtask(newSubtask);
            const auto summary = m_subtaskListModel.currentSummary();
            m_taskListModel.updateSubtaskCounts(taskId, summary.total, summary.completed);
        }
        else if (const auto parentTask = m_taskListModel.getTaskById(taskId))
        {
            m_taskListModel.updateSubtaskCounts(taskId, parentTask->subtaskCount + 1, parentTask->completedSubtaskCount);
        }

        return newId;
    }

    bool TaskManager::toggleSubtask(int subtaskId)
    {
        if (subtaskId <= 0) return false;

        auto existing = m_subtaskListModel.getSubtaskById(subtaskId);
        if (!existing) return false;

        existing->isCompleted = !existing->isCompleted;
        if (!m_taskRepository.updateSubtask(*existing)) return false;

        m_subtaskListModel.setSubtaskCompleted(subtaskId, existing->isCompleted);
        const auto summary = m_subtaskListModel.currentSummary();
        m_taskListModel.updateSubtaskCounts(existing->taskId, summary.total, summary.completed);
        return true;
    }

    bool TaskManager::updateSubtaskTitle(int subtaskId, const QString &title)
    {
        const QString trimmedTitle = title.trimmed();
        if (subtaskId <= 0 || trimmedTitle.isEmpty()) return false;

        auto existing = m_subtaskListModel.getSubtaskById(subtaskId);
        if (!existing) return false;

        existing->title = trimmedTitle;
        if (!m_taskRepository.updateSubtask(*existing)) return false;

        return m_subtaskListModel.updateSubtaskTitle(subtaskId, trimmedTitle);
    }

    bool TaskManager::deleteSubtask(int subtaskId)
    {
        if (subtaskId <= 0) return false;

        const auto existing = m_subtaskListModel.getSubtaskById(subtaskId);
        if (!existing) return false;

        if (!m_taskRepository.deleteSubtask(subtaskId)) return false;

        m_subtaskListModel.removeSubtask(subtaskId);
        const auto summary = m_subtaskListModel.currentSummary();
        m_taskListModel.updateSubtaskCounts(existing->taskId, summary.total, summary.completed);
        return true;
    }

    void TaskManager::recomputeCounts()
    {
        int inbox{0};
        int today{0};
        int upcoming{0};
        int logbook{0};
        int overdue{0};

        struct ProjectCounts { int total{0}; int completed{0}; };
        QHash<int,ProjectCounts> projectCounts;

        for (const auto& task : m_taskListModel.tasks())
        {
            if (task.projectId > 0)
            {
                projectCounts[task.projectId].total += 1;
                if (task.isCompleted) projectCounts[task.projectId].completed += 1;
            }

            if (task.isCompleted)
            {
                ++logbook;
            }
            else
            {
                if (task.isInbox()) ++inbox;
                if (task.isToday()) ++today;
                if (task.isUpcoming()) ++upcoming;
                if (task.isOverdue()) ++overdue;
            }
        }

        for (const auto& project : m_projectListModel.projects())
        {
            const auto counts = projectCounts.value(project.projectId);
            m_projectListModel.updateTaskCounts(project.projectId, counts.total, counts.completed);
        }

        if (m_inboxCount != inbox || m_todayCount != today ||
            m_upcomingCount != upcoming || m_logbookCount != logbook ||
            m_overdueCount != overdue)
        {
            m_inboxCount = inbox;
            m_todayCount = today;
            m_upcomingCount = upcoming;
            m_logbookCount = logbook;
            m_overdueCount = overdue;
            emit countsChanged();
        }
    }
}
