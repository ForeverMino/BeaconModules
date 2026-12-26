#include "taskmanager.h"
#include "databasemanager.h"
#include "taskparser.h"
#include "taskrepository.h"
#include <QSettings>
#include <QUuid>
#include <algorithm>
#include <utility>

namespace Beacon::Tasks
{
    namespace
    {
        const QStringList& defaultCategories()
        {
            static const QStringList defaults = {
                QStringLiteral("General"),
                QStringLiteral("Work"),
                QStringLiteral("Health"),
                QStringLiteral("Finance"),
                QStringLiteral("Personal")
            };
            return defaults;
        }

        QString defaultCategoryColor(const QString& lowerName)
        {
            if (lowerName == QStringLiteral("general")) return QStringLiteral("#5C6B73");  // Slate
            if (lowerName == QStringLiteral("work")) return QStringLiteral("#3E6B89");     // Denim
            if (lowerName == QStringLiteral("health")) return QStringLiteral("#6B8E23");   // Sage
            if (lowerName == QStringLiteral("finance")) return QStringLiteral("#D49B42");  // Ochre
            if (lowerName == QStringLiteral("personal")) return QStringLiteral("#704264"); // Plum
            return QStringLiteral("#704264");
        }
    }
    TaskManager::TaskManager(QObject *parent) : QObject(parent), m_taskListModel(this),
                            m_taskProxyModel(this), m_projectListModel(this),
                            m_subtaskListModel(this), m_debouncedSaver([this](int taskId)
                            {
                                if (const Task* task = m_taskListModel.findTaskById(taskId))
                                {
                                    TaskRepository::updateTask(*task);
                                }
                            }, 400, this),
                            m_lastCheckedDate(QDate::currentDate())
    {
        m_taskProxyModel.setSourceModel(&m_taskListModel);
        if (TaskRepository::initialize())
        {
            m_projectListModel.setProjects(TaskRepository::loadAllProjects());
            m_taskListModel.setTasks(TaskRepository::loadAllTasks());
            recomputeCounts();
        }
        loadCategories();
        loadCustomTabs();

        m_focusTimer.setInterval(1000);
        connect(&m_focusTimer, &QTimer::timeout, this, &TaskManager::onFocusTick);

        // Refresh date-derived views & counts automatically if the app remains open past midnight
        m_midnightTimer.setInterval(60000);
        connect(&m_midnightTimer, &QTimer::timeout, this, &TaskManager::onMidnightCheck);
        m_midnightTimer.start();
    }

    TaskManager::~TaskManager()
    {
        m_focusTimer.stop();
        m_midnightTimer.stop();
        persistActiveFocusMinutes();
        m_debouncedSaver.flush();
    }

    void TaskManager::persistActiveFocusMinutes()
    {
        if (m_focusTotalSeconds <= 0 || m_focusTaskId <= 0) return;

        if (m_focusRunning && m_focusElapsed.isValid())
        {
            const int elapsed = static_cast<int>(m_focusElapsed.elapsed() / 1000);
            m_focusRemainingSeconds = std::max(0, m_focusRemainingAtResume - elapsed);
        }

        const int elapsedMins = (m_focusTotalSeconds - m_focusRemainingSeconds) / 60;
        if (elapsedMins > 0)
        {
            m_taskListModel.addTaskFocusedMinutes(m_focusTaskId, elapsedMins);
            if (const Task* updated = m_taskListModel.findTaskById(m_focusTaskId))
            {
                m_debouncedSaver.remove(m_focusTaskId);
                TaskRepository::updateTask(*updated);
            }
        }
    }

    void TaskManager::onMidnightCheck()
    {
        const QDate today = QDate::currentDate();
        if (today == m_lastCheckedDate) return;
        m_lastCheckedDate = today;

        m_taskListModel.refreshDateRoles();
        m_taskProxyModel.invalidate();
        recomputeCounts();
    }

    QString TaskManager::focusTimeDisplay() const
    {
        const int mins = m_focusRemainingSeconds / 60;
        const int secs = m_focusRemainingSeconds % 60;

        QString timer = QStringLiteral("%1:%2").arg(mins, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));

        return timer;
    }

    // --- Navigation & Filtering ---

    void TaskManager::selectView(int viewMode)
    {
        if (viewMode < 0 || viewMode > static_cast<int>(TaskFilterProxyModel::ViewMode::Logbook)) return;
        const auto mode = static_cast<TaskFilterProxyModel::ViewMode>(viewMode);

        const bool hadCustom = !m_selectedCustomTabId.isEmpty();
        m_selectedCustomTabId.clear();
        if (m_taskProxyModel.selectStandardView(mode) || hadCustom)
        {
            emit filterStateChanged();
        }
    }

    void TaskManager::selectProject(int projectId)
    {
        if (projectId <= 0) return;

        const bool hadCustom = !m_selectedCustomTabId.isEmpty();
        m_selectedCustomTabId.clear();
        if (m_taskProxyModel.selectProjectView(projectId) || hadCustom)
        {
            emit filterStateChanged();
        }
    }

    bool TaskManager::selectCustomTab(const QString& tabId)
    {
        const auto it = std::ranges::find_if(m_customTabs, [&tabId](const CustomTab& tab) {
            return tab.tabId == tabId;
        });
        if (it == m_customTabs.end()) return false;

        const bool tabChanged = m_selectedCustomTabId != it->tabId;
        m_selectedCustomTabId = it->tabId;
        if (m_taskProxyModel.selectCustomView(it->priorityFilter, it->categoryFilter,
                                              it->projectId, it->overdueOnly) || tabChanged)
        {
            emit filterStateChanged();
        }
        return true;
    }

    void TaskManager::setPriorityFilter(int priority)
    {
        if (m_taskProxyModel.setPriorityFilter(priority))
        {
            emit filterStateChanged();
        }
    }

    void TaskManager::setCategoryFilter(const QString &category)
    {
        if (m_taskProxyModel.setCategoryFilter(category))
        {
            emit filterStateChanged();
        }
    }

    void TaskManager::setSearchQuery(const QString &query)
    {
        if (m_taskProxyModel.setSearchQuery(query))
        {
            emit filterStateChanged();
        }
    }

    void TaskManager::clearFilters()
    {
        if (m_taskProxyModel.clearFilters())
        {
            emit filterStateChanged();
        }
    }

    void TaskManager::selectTask(int taskId)
    {
        int normalizedTaskId = taskId;
        if (taskId <= 0) normalizedTaskId = 0;

        if (m_selectedTaskId == normalizedTaskId) return;
        m_selectedTaskId = normalizedTaskId;

        if (m_selectedTaskId > 0)
        {
            m_subtaskListModel.setSubtasks(TaskRepository::loadSubtasksForTask(m_selectedTaskId));
        }
        else
        {
            m_subtaskListModel.clear();
        }

        emit selectedTaskChanged();
    }

    // --- Tasks CRUD ---

    int TaskManager::createTask(const QString &title, int projectId, const QString &scheduledDateIso,
        const QString &dueDateIso, int priority, const QString &categoryTag)
    {
        return createTaskInternal(title, projectId, scheduledDateIso, dueDateIso,
                                  priority, false, categoryTag, false);
    }

    int TaskManager::createTaskInternal(const QString& title, int projectId,
                                        const QString& scheduledDateIso, const QString& dueDateIso,
                                        int priority, bool hasExplicitPriority,
                                        const QString& categoryTag, bool hasExplicitCategory,
                                        RecurrenceRule recurrenceRule, int estimatedMinutes)
    {
        const QString trimmedTitle = title.trimmed();
        if (trimmedTitle.isEmpty()) return -1;

        Task newTask;
        newTask.title = trimmedTitle;
        newTask.projectId = (projectId > 0 && m_projectListModel.getProjectById(projectId).has_value())
            ? projectId : 0;
        newTask.priority = priorityFromInt(priority);

        QString trimmedCategoryTag = categoryTag.trimmed();
        if (trimmedCategoryTag.isEmpty()) trimmedCategoryTag = QStringLiteral("General");
        newTask.categoryTag = trimmedCategoryTag;
        newTask.recurrenceRule = recurrenceRule;
        newTask.estimatedMinutes = std::max(0, estimatedMinutes);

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

        if (m_taskProxyModel.viewMode() == TaskFilterProxyModel::ViewMode::Custom && !m_selectedCustomTabId.isEmpty())
        {
            for (const auto& tab : m_customTabs)
            {
                if (tab.tabId == m_selectedCustomTabId)
                {
                    if (tab.priorityFilter >= 0 && !hasExplicitPriority && priority == 1)
                    {
                        newTask.priority = priorityFromInt(tab.priorityFilter);
                    }
                    if (!tab.categoryFilter.isEmpty() && !hasExplicitCategory
                        && newTask.categoryTag == QStringLiteral("General"))
                    {
                        newTask.categoryTag = tab.categoryFilter;
                    }
                    if (tab.projectId > 0 && newTask.projectId <= 0)
                    {
                        newTask.projectId = tab.projectId;
                    }
                    break;
                }
            }
        }

        if (!isDefaultCategory(newTask.categoryTag))
        {
            addCustomCategory(newTask.categoryTag);
        }

        newTask.createdAt = newTask.updatedAt = QDateTime::currentDateTime();
        int maxSortOrder = -1;
        for (const auto& existingTask : m_taskListModel.tasks())
        {
            maxSortOrder = std::max(maxSortOrder, existingTask.sortOrder);
        }
        newTask.sortOrder = maxSortOrder + 1;

        const int newId = TaskRepository::insertTask(newTask);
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
        if (taskId == m_focusTaskId) emit focusTimerChanged();
        if (const Task* task = m_taskListModel.findTaskById(taskId); task && !task->linkedNoteIds.empty())
        {
            emit taskNoteLinksChanged();
        }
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

        if (const Task* task = m_taskListModel.findTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            const bool saved = TaskRepository::updateTask(*task);
            recomputeCounts();
            if (!task->linkedNoteIds.empty()) emit taskNoteLinksChanged();
            return saved;
        }

        return false;
    }

    bool TaskManager::updateTaskCategory(int taskId, const QString &categoryTag)
    {
        if (taskId <= 0) return false;

        const QString trimmed = categoryTag.trimmed();
        if (!trimmed.isEmpty())
        {
            addCustomCategory(trimmed);
        }

        if (!m_taskListModel.updateTaskCategory(taskId, categoryTag)) return false;

        if (const Task* task = m_taskListModel.findTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            const bool saved = TaskRepository::updateTask(*task);
            recomputeCounts();
            return saved;
        }

        return false;
    }

    bool TaskManager::updateTaskColor(int taskId, const QString &colorHex)
    {
        if (taskId <= 0) return false;

        if (!m_taskListModel.updateTaskColor(taskId, colorHex)) return false;

        if (const Task* task = m_taskListModel.findTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            const bool saved = TaskRepository::updateTask(*task);
            if (!task->linkedNoteIds.empty()) emit taskNoteLinksChanged();
            return saved;
        }

        return false;
    }

    bool TaskManager::updateTaskProject(int taskId, int projectId)
    {
        if (taskId <= 0) return false;

        const int normalizedProjectId = projectId > 0 ? projectId : 0;
        if (normalizedProjectId > 0 && !m_projectListModel.getProjectById(normalizedProjectId).has_value())
        {
            return false;
        }

        const Task* existing = m_taskListModel.findTaskById(taskId);
        if (!existing) return false;
        if (existing->projectId == normalizedProjectId) return true;

        Task candidate = *existing;
        candidate.projectId = normalizedProjectId;
        candidate.updatedAt = QDateTime::currentDateTime();
        if (!TaskRepository::updateTask(candidate)) return false;

        m_debouncedSaver.remove(taskId);
        m_taskListModel.updateTaskProject(taskId, normalizedProjectId);
        recomputeCounts();
        return true;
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
            const bool saved = TaskRepository::updateTask(*task);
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

        if (const Task* task = m_taskListModel.findTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            const bool saved = TaskRepository::updateTask(*task);
            recomputeCounts();
            if (!task->linkedNoteIds.empty()) emit taskNoteLinksChanged();
            return saved;
        }

        return false;
    }

    bool TaskManager::updateTaskRecurrence(int taskId, int recurrenceRule)
    {
        if (taskId <= 0) return false;

        if (!m_taskListModel.updateTaskRecurrence(taskId, recurrenceFromInt(recurrenceRule))) return false;

        if (const Task* task = m_taskListModel.findTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            return TaskRepository::updateTask(*task);
        }

        return false;
    }

    bool TaskManager::updateTaskEstimatedMinutes(int taskId, int minutes)
    {
        if (taskId <= 0) return false;

        if (!m_taskListModel.updateTaskEstimatedMinutes(taskId, minutes)) return false;

        if (const Task* task = m_taskListModel.findTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            return TaskRepository::updateTask(*task);
        }

        return false;
    }

    bool TaskManager::updateTaskLinkedNote(int taskId, int noteId)
    {
        if (taskId <= 0) return false;

        if (!m_taskListModel.updateTaskLinkedNote(taskId, noteId)) return false;

        if (const Task* task = m_taskListModel.findTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            QSqlDatabase db = Beacon::DatabaseManager::database();
            const bool startedTx = db.transaction();
            bool ok = TaskRepository::removeAllLinksForTask(taskId);
            if (ok && noteId > 0) ok = TaskRepository::addTaskNoteLink(taskId, noteId);
            if (ok) ok = TaskRepository::updateTask(*task);
            if (startedTx)
            {
                if (ok) ok = db.commit();
                else db.rollback();
            }
            emit taskNoteLinksChanged();
            return ok;
        }

        emit taskNoteLinksChanged();
        return false;
    }

    bool TaskManager::addTaskLinkedNote(int taskId, int noteId)
    {
        if (taskId <= 0 || noteId <= 0) return false;

        if (!m_taskListModel.addTaskLinkedNote(taskId, noteId)) return false;

        TaskRepository::addTaskNoteLink(taskId, noteId);
        if (const Task* task = m_taskListModel.findTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            const bool saved = TaskRepository::updateTask(*task);
            emit taskNoteLinksChanged();
            return saved;
        }

        emit taskNoteLinksChanged();
        return true;
    }

    bool TaskManager::removeTaskLinkedNote(int taskId, int noteId)
    {
        if (taskId <= 0 || noteId <= 0) return false;

        if (!m_taskListModel.removeTaskLinkedNote(taskId, noteId)) return false;

        TaskRepository::removeTaskNoteLink(taskId, noteId);
        if (const Task* task = m_taskListModel.findTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            const bool saved = TaskRepository::updateTask(*task);
            emit taskNoteLinksChanged();
            return saved;
        }

        emit taskNoteLinksChanged();
        return true;
    }

    QVariantList TaskManager::getTasksLinkedToNote(int noteId) const
    {
        if (noteId <= 0) return {};

        QVariantList active;
        QVariantList completed;

        for (const Task& task : m_taskListModel.tasks())
        {
            if (std::ranges::find(task.linkedNoteIds, noteId) == task.linkedNoteIds.end()) continue;
            QVariantMap item;
            item["taskId"] = task.taskId;
            item["title"] = task.title;
            item["isCompleted"] = task.isCompleted;
            item["priority"] = static_cast<int>(task.priority);
            item["dueDateDisplay"] = task.dueDate.isValid() ?  task.dueDate.toString(QStringLiteral("MMM d")) : QString();
            item["isOverdue"] = task.isOverdue();
            item["colorHex"] = task.colorHex;
            (task.isCompleted ? completed : active).append(item);
        }

        for (const auto& item : completed)
        {
            active.append(item);
        }

        return active;
    }

    QVariantList TaskManager::getUnlinkedTasksForNote(int noteId) const
    {
        if (noteId <= 0) return {};

        QVariantList result;
        for (const Task& task : m_taskListModel.tasks())
        {
            if (task.isCompleted) continue;
            if (std::ranges::find(task.linkedNoteIds, noteId) != task.linkedNoteIds.end()) continue;

            QVariantMap item;
            item[QStringLiteral("taskId")] = task.taskId;
            item[QStringLiteral("title")] = task.title;
            item[QStringLiteral("name")] = task.title;
            item[QStringLiteral("colorHex")] = task.colorHex;
            result.append(item);
        }

        return result;
    }

    QVariantList TaskManager::searchTasksForMention(const QString& query, const int maxResults) const
    {
        if (maxResults <= 0) return {};

        const QString lowerQuery = query.trimmed().toLower();
        QVariantList activePrefix;
        QVariantList activeContains;
        QVariantList donePrefix;
        QVariantList doneContains;

        for (const Task& task : m_taskListModel.tasks())
        {
            const QString lowerTitle = task.title.toLower();
            const bool isPrefix = lowerQuery.isEmpty() || lowerTitle.startsWith(lowerQuery);
            const bool isContains = !isPrefix && lowerTitle.contains(lowerQuery);
            if (!isPrefix && !isContains) continue;

            QVariantMap item;
            item[QStringLiteral("taskId")] = task.taskId;
            item[QStringLiteral("title")] = task.title;
            item[QStringLiteral("colorHex")] = task.colorHex;
            item[QStringLiteral("isCompleted")] = task.isCompleted;

            if (!task.isCompleted)
            {
                (isPrefix ? activePrefix : activeContains).append(item);
            }
            else
            {
                (isPrefix ? donePrefix : doneContains).append(item);
            }
        }

        QVariantList result;
        result.reserve(maxResults);
        auto appendUpTo = [&](const QVariantList& bucket) {
            for (const auto& entry : bucket)
            {
                if (result.size() >= maxResults) return;
                result.append(entry);
            }
        };
        appendUpTo(activePrefix);
        appendUpTo(activeContains);
        appendUpTo(donePrefix);
        appendUpTo(doneContains);
        return result;
    }

    int TaskManager::findTaskIdByTitle(const QString& title) const
    {
        const QString trimmed = title.trimmed();
        if (trimmed.isEmpty()) return -1;

        int completedFallbackId = -1;
        for (const Task& task : m_taskListModel.tasks())
        {
            if (task.title.compare(trimmed, Qt::CaseInsensitive) != 0) continue;
            if (!task.isCompleted) return task.taskId;
            if (completedFallbackId < 0) completedFallbackId = task.taskId;
        }
        return completedFallbackId;
    }

    int TaskManager::createTaskLinkedToNote(const QString &title, int noteId, const QString &scheduledDateIso,
        int priority)
    {
        const int newTaskId = createTask(title, 0, scheduledDateIso, {}, priority);
        if (newTaskId <= 0 ) return -1;

        if (noteId > 0) addTaskLinkedNote(newTaskId, noteId);

        return newTaskId;
    }

    void TaskManager::unlinkNoteFromAllTasks(int noteId)
    {
        if (noteId <= 0) return;

        std::vector<int> affectedTaskIds;
        for (const auto& task : m_taskListModel.tasks())
        {
            if (std::ranges::find(task.linkedNoteIds, noteId) != task.linkedNoteIds.end())
                affectedTaskIds.push_back(task.taskId);
        }

        QSqlDatabase db = Beacon::DatabaseManager::database();
        const bool startedTx = db.transaction();
        TaskRepository::removeAllLinksForNote(noteId);

        for (const int taskId : affectedTaskIds)
        {
            m_taskListModel.removeTaskLinkedNote(taskId, noteId);
            if (const Task* updated = m_taskListModel.findTaskById(taskId))
            {
                m_debouncedSaver.remove(taskId);
                TaskRepository::updateTask(*updated);
            }
        }
        if (startedTx) db.commit();

        // Also scrub the deleted note from any pending undo snapshot so Undo cannot resurrect an orphan link
        if (m_undoSnapshot)
        {
            auto& snapIds = m_undoSnapshot->task.linkedNoteIds;
            std::erase(snapIds, noteId);
            m_undoSnapshot->task.linkedNoteId = snapIds.empty() ? 0 : snapIds.front();
        }

        if (!affectedTaskIds.empty()) emit taskNoteLinksChanged();
    }

    // --- Undo ---

    bool TaskManager::undoLastAction()
    {
        if (!m_undoSnapshot) return false;

        UndoSnapshot snap = std::move(*m_undoSnapshot);
        m_undoSnapshot.reset();

        switch (snap.action)
        {
            case UndoSnapshot::Action::DeletedTask:
            {
                Task restored = snap.task;
                restored.taskId = 0;
                if (restored.projectId > 0 && !m_projectListModel.getProjectById(restored.projectId).has_value())
                {
                    restored.projectId = 0;
                }
                restored.updatedAt = QDateTime::currentDateTime();

                QSqlDatabase db = Beacon::DatabaseManager::database();
                const bool startedTx = db.transaction();

                const int restoredId = TaskRepository::insertTask(restored);
                if (restoredId <= 0)
                {
                    if (startedTx) db.rollback();
                    m_undoSnapshot = std::move(snap);
                    return false;
                }
                restored.taskId = restoredId;

                int totalSubs = 0;
                int completedSubs = 0;
                for (const auto& sub : snap.subtasks)
                {
                    Subtask copy = sub;
                    copy.subtaskId = 0;
                    copy.taskId = restoredId;
                    if (TaskRepository::insertSubtask(copy) > 0)
                    {
                        ++totalSubs;
                        if (copy.isCompleted) ++completedSubs;
                    }
                }

                restored.subtaskCount = totalSubs;
                restored.completedSubtaskCount = completedSubs;
                for (int nid : snap.task.linkedNoteIds)
                {
                    if (nid > 0) TaskRepository::addTaskNoteLink(restoredId, nid);
                }
                if (startedTx) db.commit();

                restored.linkedNoteIds = snap.task.linkedNoteIds;
                m_taskListModel.addTask(restored);
                emit undoStateChanged();
                recomputeCounts();
                if (!restored.linkedNoteIds.empty()) emit taskNoteLinksChanged();
                return true;
            }
            case UndoSnapshot::Action::CompletedTask:
            {
                if (snap.spawnedTaskId > 0)
                {
                    if (m_focusTaskId == snap.spawnedTaskId) stopFocusSession(false);
                    m_debouncedSaver.remove(snap.spawnedTaskId);
                    TaskRepository::deleteTask(snap.spawnedTaskId);
                    if (m_selectedTaskId == snap.spawnedTaskId)
                    {
                        m_selectedTaskId = 0;
                        m_subtaskListModel.clear();
                        emit selectedTaskChanged();
                    }
                    m_taskListModel.removeTask(snap.spawnedTaskId);
                }

                // Restore both completion state and original recurrenceRule (which was cleared on completion)
                if (m_taskListModel.setTaskCompleted(snap.task.taskId, false))
                {
                    if (snap.task.recurrenceRule != RecurrenceRule::None)
                    {
                        m_taskListModel.updateTaskRecurrence(snap.task.taskId, snap.task.recurrenceRule);
                    }
                    if (const Task* restored = m_taskListModel.findTaskById(snap.task.taskId))
                    {
                        m_debouncedSaver.remove(snap.task.taskId);
                        TaskRepository::updateTask(*restored);
                    }
                }

                emit undoStateChanged();
                recomputeCounts();
                emit taskNoteLinksChanged();
                return true;
            }
        }

        emit undoStateChanged();
        return false;
    }

    void TaskManager::dismissUndo()
    {
        if (!m_undoSnapshot) return;
        m_undoSnapshot.reset();
        emit undoStateChanged();
    }

    // --- Focus / Pomodoro Timer ---

    void TaskManager::startFocusSession(int taskId, int durationMinutes)
    {
        int resolvedTaskId = -1;
        int mins = durationMinutes;

        if (taskId > 0)
        {
            const Task* task = m_taskListModel.findTaskById(taskId);
            if (!task) return;
            resolvedTaskId = taskId;
            if (mins <= 0) mins = task->estimatedMinutes > 0 ? task->estimatedMinutes : 25;
        }
        else if (mins <= 0)
        {
            mins = 25;
        }

        if (m_focusTotalSeconds > 0) stopFocusSession(true);

        m_focusTaskId = resolvedTaskId;
        m_focusTotalSeconds = mins * 60;
        m_focusRemainingSeconds = m_focusTotalSeconds;
        m_focusRemainingAtResume = m_focusTotalSeconds;
        m_focusElapsed.restart();
        m_focusRunning = true;
        m_focusTimer.start();
        emit focusTimerChanged();
    }

    void TaskManager::pauseFocusSession()
    {
        if (!m_focusRunning) return;

        if (m_focusElapsed.isValid())
        {
            const int elapsed = static_cast<int>(m_focusElapsed.elapsed() / 1000);
            m_focusRemainingSeconds = std::max(0, m_focusRemainingAtResume - elapsed);
        }
        m_focusTimer.stop();
        m_focusRunning = false;
        emit focusTimerChanged();
    }

    void TaskManager::resumeFocusSession()
    {
        if (m_focusTotalSeconds <= 0 || m_focusRunning || m_focusRemainingSeconds <= 0) return;

        m_focusRemainingAtResume = m_focusRemainingSeconds;
        m_focusElapsed.restart();
        m_focusRunning = true;
        m_focusTimer.start();
        emit focusTimerChanged();
    }

    void TaskManager::stopFocusSession(bool logElapsed)
    {
        m_focusTimer.stop();
        if (m_focusTotalSeconds <= 0) return;

        if (logElapsed)
        {
            persistActiveFocusMinutes();
        }
        m_focusTaskId = 0;
        m_focusTotalSeconds = 0;
        m_focusRemainingSeconds = 0;
        m_focusRemainingAtResume = 0;
        m_focusRunning = false;
        emit focusTimerChanged();
    }

    bool TaskManager::toggleTaskCompleted(int taskId)
    {
        const Task* existingPtr = m_taskListModel.findTaskById(taskId);
        if (!existingPtr) return false;
        const Task existing = *existingPtr;
        const bool markingCompleted = !existing.isCompleted;

        // Manually uncompleting the task from a CompletedTask undo snapshot invalidates that snapshot
        if (!markingCompleted && m_undoSnapshot
            && m_undoSnapshot->action == UndoSnapshot::Action::CompletedTask
            && m_undoSnapshot->task.taskId == taskId)
        {
            dismissUndo();
        }

        if (!m_taskListModel.setTaskCompleted(taskId, markingCompleted)) return false;

        // Clear recurrenceRule on the completed instance so toggling in Logbook can never spawn duplicates
        const bool shouldSpawnRecurring = markingCompleted && existing.recurrenceRule != RecurrenceRule::None;
        if (shouldSpawnRecurring)
        {
            m_taskListModel.updateTaskRecurrence(taskId, RecurrenceRule::None);
        }

        const Task* updated = m_taskListModel.findTaskById(taskId);
        if (!updated) return false;

        m_debouncedSaver.remove(taskId);
        QSqlDatabase db = Beacon::DatabaseManager::database();
        const bool startedTx = shouldSpawnRecurring && db.transaction();
        const bool saved = TaskRepository::updateTask(*updated);

        if (saved && markingCompleted)
        {
            UndoSnapshot snapshot;
            snapshot.action = UndoSnapshot::Action::CompletedTask;
            snapshot.task = existing;
            snapshot.message = QStringLiteral("Completed \"%1\"").arg(existing.title);

            if (shouldSpawnRecurring)
            {
                Task nextTask;
                nextTask.projectId = existing.projectId;
                nextTask.title = existing.title;
                nextTask.description = existing.description;
                nextTask.priority = existing.priority;
                nextTask.categoryTag = existing.categoryTag;
                nextTask.colorHex = existing.colorHex;
                nextTask.recurrenceRule = existing.recurrenceRule;
                nextTask.estimatedMinutes = existing.estimatedMinutes;
                nextTask.linkedNoteId = existing.linkedNoteId;
                nextTask.linkedNoteIds = existing.linkedNoteIds;

                const QDate today = QDate::currentDate();
                if (existing.scheduledDate.isValid() && existing.dueDate.isValid())
                {
                    const qint64 offsetDays = existing.scheduledDate.daysTo(existing.dueDate);
                    nextTask.scheduledDate = nextOccurrenceDate(existing.scheduledDate, existing.recurrenceRule, today);
                    nextTask.dueDate = nextTask.scheduledDate.addDays(offsetDays);
                }
                else if (existing.scheduledDate.isValid())
                {
                    nextTask.scheduledDate = nextOccurrenceDate(existing.scheduledDate, existing.recurrenceRule, today);
                }
                else if (existing.dueDate.isValid())
                {
                    nextTask.dueDate = nextOccurrenceDate(existing.dueDate, existing.recurrenceRule, today);
                }
                else
                {
                    nextTask.scheduledDate = nextOccurrenceDate(today, existing.recurrenceRule, today);
                }

                int maxSortOrder = -1;
                for (const auto& task : m_taskListModel.tasks())
                {
                    maxSortOrder = std::max(maxSortOrder, task.sortOrder);
                }

                nextTask.sortOrder = maxSortOrder + 1;
                nextTask.createdAt = nextTask.updatedAt = QDateTime::currentDateTime();

                const int nextId = TaskRepository::insertTask(nextTask);
                if (nextId > 0)
                {
                    nextTask.taskId = nextId;
                    int clonedCount = 0;

                    for (const auto& subtask : TaskRepository::loadSubtasksForTask(taskId))
                    {
                        Subtask copy = subtask;
                        copy.subtaskId = 0;
                        copy.taskId = nextId;
                        copy.isCompleted = false;

                        if (TaskRepository::insertSubtask(copy) > 0)
                            ++clonedCount;
                    }

                    nextTask.subtaskCount = clonedCount;
                    nextTask.completedSubtaskCount = 0;
                    for (int nid : existing.linkedNoteIds)
                    {
                        if (nid > 0) TaskRepository::addTaskNoteLink(nextId, nid);
                    }
                    m_taskListModel.addTask(nextTask);

                    snapshot.spawnedTaskId = nextId;
                    snapshot.message = QStringLiteral("Completed \"%1\" — next %2 scheduled")
                        .arg(existing.title, recurrenceToString(existing.recurrenceRule).toLower());
                }
            }

            if (startedTx) db.commit();

            m_undoSnapshot = std::move(snapshot);
            emit undoStateChanged();
        }
        else if (startedTx)
        {
            db.rollback();
        }

        recomputeCounts();
        emit taskNoteLinksChanged();
        return saved;
    }

    bool TaskManager::deleteTask(int taskId)
    {
        if (taskId <= 0) return false;

        const auto existing = m_taskListModel.getTaskById(taskId);
        std::vector<Subtask> savedSubtasks;
        if (existing) savedSubtasks = TaskRepository::loadSubtasksForTask(taskId);

        if (!TaskRepository::deleteTask(taskId)) return false;

        m_debouncedSaver.remove(taskId);
        if (m_focusTaskId == taskId) stopFocusSession(false);

        if (m_selectedTaskId == taskId)
        {
            m_selectedTaskId = 0;
            m_subtaskListModel.clear();
            emit selectedTaskChanged();
        }

        m_taskListModel.removeTask(taskId);
        if (existing)
        {
            UndoSnapshot snapshot;
            snapshot.action = UndoSnapshot::Action::DeletedTask;
            snapshot.task = *existing;
            snapshot.subtasks = std::move(savedSubtasks);
            snapshot.message = QStringLiteral("Deleted \"%1\"").arg(existing->title);
            m_undoSnapshot = std::move(snapshot);
            emit undoStateChanged();
        }
        recomputeCounts();
        if (existing && !existing->linkedNoteIds.empty()) emit taskNoteLinksChanged();
        return true;
    }

    bool TaskManager::clearLogbook()
    {
        if (!TaskRepository::deleteCompletedTasks()) return false;

        bool focusedTaskDeleted = false;
        bool linkedTaskDeleted = false;
        for (const auto& task : m_taskListModel.tasks())
        {
            if (task.isCompleted)
            {
                m_debouncedSaver.remove(task.taskId);
                if (task.taskId == m_focusTaskId) focusedTaskDeleted = true;
                if (!task.linkedNoteIds.empty()) linkedTaskDeleted = true;
            }
        }

        if (focusedTaskDeleted) stopFocusSession(false);

        if (m_undoSnapshot && m_undoSnapshot->action == UndoSnapshot::Action::CompletedTask)
        {
            dismissUndo();
        }

        if (const Task* selected = m_taskListModel.findTaskById(m_selectedTaskId);
            selected && selected->isCompleted)
        {
            m_selectedTaskId = 0;
            m_subtaskListModel.clear();
            emit selectedTaskChanged();
        }

        m_taskListModel.removeCompletedTasks();
        recomputeCounts();
        if (linkedTaskDeleted) emit taskNoteLinksChanged();
        return true;
    }

    bool TaskManager::reorderVisibleTask(int fromRow, int toRow)
    {
        if (m_taskProxyModel.viewMode() == TaskFilterProxyModel::ViewMode::Logbook) return false;

        const int count = m_taskProxyModel.rowCount();
        if (fromRow < 0 || fromRow >= count || toRow < 0 || toRow >= count || fromRow == toRow)
        {
            return false;
        }

        std::vector<int> orderedIds;
        std::vector<int> existingSlots;
        orderedIds.reserve(static_cast<size_t>(count));
        existingSlots.reserve(static_cast<size_t>(count));

        for (int row = 0; row < count; ++row)
        {
            const QModelIndex proxyIdx = m_taskProxyModel.index(row, 0);
            const int tid = m_taskProxyModel.data(proxyIdx, TaskListModel::taskIdRole).toInt();
            const int order = m_taskProxyModel.data(proxyIdx, TaskListModel::sortOrderRole).toInt();
            orderedIds.push_back(tid);
            existingSlots.push_back(order);
        }

        // Ensure target slots are strictly ascending
        for (size_t i = 1; i < existingSlots.size(); ++i)
        {
            if (existingSlots[i] <= existingSlots[i - 1])
            {
                existingSlots[i] = existingSlots[i - 1] + 1;
            }
        }

        const int movedId = orderedIds[static_cast<size_t>(fromRow)];
        orderedIds.erase(orderedIds.begin() + fromRow);
        orderedIds.insert(orderedIds.begin() + toRow, movedId);

        // Batch-update sortOrder in memory + a single SQLite transaction
        std::vector<std::pair<int, int>> dirtyOrders;
        dirtyOrders.reserve(orderedIds.size());
        m_taskProxyModel.setDynamicSortFilter(false);
        for (size_t i = 0; i < orderedIds.size(); ++i)
        {
            const int tid = orderedIds[i];
            const int newOrder = existingSlots[i];
            if (m_taskListModel.updateTaskSortOrder(tid, newOrder))
            {
                dirtyOrders.emplace_back(tid, newOrder);
            }
        }
        m_taskProxyModel.setDynamicSortFilter(true);
        m_taskProxyModel.invalidate();

        if (!dirtyOrders.empty())
        {
            TaskRepository::updateTaskSortOrders(dirtyOrders);
        }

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
        details.insert(QStringLiteral("colorHex"), task->colorHex);
        details.insert(QStringLiteral("scheduledDate"),
                       task->scheduledDate.isValid() ? task->scheduledDate.toString(Qt::ISODate) : QString());
        details.insert(QStringLiteral("dueDate"),
                       task->dueDate.isValid() ? task->dueDate.toString(Qt::ISODate) : QString());
        details.insert(QStringLiteral("isCompleted"), task->isCompleted);
        details.insert(QStringLiteral("isOverdue"), task->isOverdue());
        details.insert(QStringLiteral("subtaskCount"), task->subtaskCount);
        details.insert(QStringLiteral("completedSubtaskCount"), task->completedSubtaskCount);
        details.insert(QStringLiteral("recurrenceRule"), static_cast<int>(task->recurrenceRule));
        details.insert(QStringLiteral("recurrenceText"), recurrenceToString(task->recurrenceRule));
        details.insert(QStringLiteral("estimatedMinutes"), task->estimatedMinutes);
        details.insert(QStringLiteral("focusedMinutes"), task->focusedMinutes);
        details.insert(QStringLiteral("linkedNoteId"), task->linkedNoteId);
        QVariantList linkedIds;
        linkedIds.reserve(static_cast<qsizetype>(task->linkedNoteIds.size()));
        for (int nid : task->linkedNoteIds)
        {
            linkedIds.append(nid);
        }
        details.insert(QStringLiteral("linkedNoteIds"), linkedIds);
        return details;
    }

    // --- Projects CRUD ---

    int TaskManager::createProject(const QString &name, const QString &colorHex)
    {
        const QString trimmedName = name.trimmed();
        if (trimmedName.isEmpty()) return -1;

        const QString trimmedColor = colorHex.trimmed();

        int maxSort = -1;
        for (const auto& p : m_projectListModel.projects())
        {
            maxSort = std::max(maxSort, p.sortOrder);
        }

        Project newProject;
        newProject.name = trimmedName;
        newProject.colorHex = !trimmedColor.isEmpty() ? trimmedColor : QStringLiteral("#2E8B82");
        newProject.sortOrder = maxSort + 1;
        newProject.createdAt = QDateTime::currentDateTime();

        const int newId = TaskRepository::insertProject(newProject);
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

        if (!TaskRepository::updateProject(*existing)) return false;

        return m_projectListModel.updateProject(projectId, existing->name, existing->colorHex);
    }

    bool TaskManager::deleteProject(int projectId)
    {
        if (projectId <= 0) return false;

        if (!TaskRepository::deleteProject(projectId)) return false;
        m_projectListModel.removeProject(projectId);
        m_taskListModel.clearProjectFromTasks(projectId);

        if (m_undoSnapshot && m_undoSnapshot->task.projectId == projectId)
        {
            m_undoSnapshot->task.projectId = 0;
        }

        bool customTabModified = false;
        bool selectedTabRemoved = false;
        for (auto it = m_customTabs.begin(); it != m_customTabs.end(); )
        {
            if (it->projectId == projectId)
            {
                it->projectId = 0;
                customTabModified = true;
                const bool hasRemainingRule = it->priorityFilter >= 0
                                              || !it->categoryFilter.isEmpty()
                                              || it->overdueOnly;
                if (!hasRemainingRule)
                {
                    if (it->tabId == m_selectedCustomTabId) selectedTabRemoved = true;
                    it = m_customTabs.erase(it);
                    continue;
                }
            }
            ++it;
        }
        if (customTabModified)
        {
            saveCustomTabs();
            if (selectedTabRemoved)
            {
                selectView(static_cast<int>(TaskFilterProxyModel::ViewMode::Today));
            }
            else if (m_taskProxyModel.viewMode() == TaskFilterProxyModel::ViewMode::Custom)
            {
                selectCustomTab(m_selectedCustomTabId);
            }
            emit customTabsChanged();
        }

        if (m_taskProxyModel.viewMode() == TaskFilterProxyModel::ViewMode::Project
            && m_taskProxyModel.projectFilter() == projectId)
        {
            selectView(static_cast<int>(TaskFilterProxyModel::ViewMode::Inbox));
        }

        recomputeCounts();
        return true;
    }

    // --- Subtasks CRUD ---

    int TaskManager::createSubtask(int taskId, const QString &title)
    {
        const QString trimmedTitle = title.trimmed();
        if (taskId <= 0 || trimmedTitle.isEmpty()) return -1;

        const int nextSortOrder = [&]() {
            if (taskId == m_selectedTaskId)
            {
                int maxSort = -1;
                for (const auto& sub : m_subtaskListModel.subtasks())
                {
                    maxSort = std::max(maxSort, sub.sortOrder);
                }
                return maxSort + 1;
            }
            return TaskRepository::nextSubtaskSortOrder(taskId);
        }();

        Subtask newSubtask;
        newSubtask.taskId = taskId;
        newSubtask.title = trimmedTitle;
        newSubtask.isCompleted = false;
        newSubtask.sortOrder = nextSortOrder;

        const int newId = TaskRepository::insertSubtask(newSubtask);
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
        if (!TaskRepository::updateSubtask(*existing)) return false;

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
        if (!TaskRepository::updateSubtask(*existing)) return false;

        return m_subtaskListModel.updateSubtaskTitle(subtaskId, trimmedTitle);
    }

    bool TaskManager::deleteSubtask(int subtaskId)
    {
        if (subtaskId <= 0) return false;

        const auto existing = m_subtaskListModel.getSubtaskById(subtaskId);
        if (!existing) return false;

        if (!TaskRepository::deleteSubtask(subtaskId)) return false;

        m_subtaskListModel.removeSubtask(subtaskId);
        const auto summary = m_subtaskListModel.currentSummary();
        m_taskListModel.updateSubtaskCounts(existing->taskId, summary.total, summary.completed);
        return true;
    }

    // --- Category Tags ---

    bool TaskManager::isDefaultCategory(const QString& category)
    {
        const QString trimmed = category.trimmed();
        return std::ranges::any_of(defaultCategories(), [&trimmed](const QString& def) {
            return def.compare(trimmed, Qt::CaseInsensitive) == 0;
        });
    }

    bool TaskManager::addCustomCategory(const QString &category, const QString &colorHex)
    {
        const QString trimmed = category.trimmed();
        if (trimmed.isEmpty()) return false;

        const QString lowerKey = trimmed.toLower();
        const QString trimmedColor = colorHex.trimmed();

        for (const QString& existing : m_availableCategories)
        {
            if (existing.compare(trimmed, Qt::CaseInsensitive) == 0)
            {
                if (!trimmedColor.isEmpty() && !isDefaultCategory(trimmed)
                    && m_categoryColors.value(lowerKey).compare(trimmedColor, Qt::CaseInsensitive) != 0)
                {
                    m_categoryColors.insert(lowerKey, trimmedColor);
                    saveCustomCategories();
                    emit categoriesChanged();
                    return true;
                }
                return false;
            }
        }

        m_availableCategories.append(trimmed);
        m_categoryColors.insert(lowerKey, !trimmedColor.isEmpty() ? trimmedColor : QStringLiteral("#704264"));
        saveCustomCategories();
        emit categoriesChanged();
        return true;
    }

    bool TaskManager::removeCustomCategory(const QString &category)
    {
        const QString trimmed = category.trimmed();
        if (trimmed.isEmpty() || isDefaultCategory(trimmed)) return false;

        qsizetype foundIdx = -1;
        for (qsizetype i = 0; i < m_availableCategories.size(); ++i)
        {
            if (m_availableCategories[i].compare(trimmed, Qt::CaseInsensitive) == 0)
            {
                foundIdx = i;
                break;
            }
        }
        if (foundIdx < 0) return false;

        // Reassign tasks using this category back to "General" so it cannot resurrect on restart
        std::vector<Task> affectedTasks;
        for (const auto& task : m_taskListModel.tasks())
        {
            if (task.categoryTag.compare(trimmed, Qt::CaseInsensitive) == 0)
            {
                Task updated = task;
                updated.categoryTag = QStringLiteral("General");
                updated.updatedAt = QDateTime::currentDateTime();
                affectedTasks.push_back(std::move(updated));
            }
        }

        if (!affectedTasks.empty())
        {
            QSqlDatabase db = Beacon::DatabaseManager::database();
            const bool startedTx = db.transaction();
            for (const auto& updated : affectedTasks)
            {
                if (!TaskRepository::updateTask(updated))
                {
                    if (startedTx) db.rollback();
                    return false;
                }
            }
            if (startedTx && !db.commit())
            {
                db.rollback();
                return false;
            }

            for (const auto& updated : affectedTasks)
            {
                m_debouncedSaver.remove(updated.taskId);
                m_taskListModel.updateTaskCategory(updated.taskId, QStringLiteral("General"));
            }
        }

        // Prune or clear Smart Views targeting the deleted category
        bool customTabModified = false;
        bool selectedTabRemoved = false;
        for (auto it = m_customTabs.begin(); it != m_customTabs.end(); )
        {
            if (it->categoryFilter.compare(trimmed, Qt::CaseInsensitive) == 0)
            {
                it->categoryFilter.clear();
                customTabModified = true;
                if (it->priorityFilter < 0 && it->projectId <= 0 && !it->overdueOnly)
                {
                    if (it->tabId == m_selectedCustomTabId) selectedTabRemoved = true;
                    it = m_customTabs.erase(it);
                    continue;
                }
            }
            ++it;
        }
        if (customTabModified)
        {
            saveCustomTabs();
            if (selectedTabRemoved)
            {
                selectView(static_cast<int>(TaskFilterProxyModel::ViewMode::Today));
            }
            else if (m_taskProxyModel.viewMode() == TaskFilterProxyModel::ViewMode::Custom)
            {
                selectCustomTab(m_selectedCustomTabId);
            }
            emit customTabsChanged();
        }

        m_availableCategories.removeAt(foundIdx);
        m_categoryColors.remove(trimmed.toLower());
        saveCustomCategories();

        if (m_taskProxyModel.categoryFilter().compare(trimmed, Qt::CaseInsensitive) == 0)
        {
            setCategoryFilter(QString());
        }

        emit categoriesChanged();
        recomputeCounts();
        return true;
    }

    QString TaskManager::categoryColorHex(const QString &category) const
    {
        const QString lowerKey = category.trimmed().toLower();
        if (const auto it = m_categoryColors.find(lowerKey); it != m_categoryColors.end() && !it.value().isEmpty())
        {
            return it.value();
        }
        return defaultCategoryColor(lowerKey);
    }

    void TaskManager::loadCategories()
    {
        QStringList merged = defaultCategories();
        m_categoryColors.clear();
        for (const QString& def : merged)
        {
            m_categoryColors.insert(def.toLower(), defaultCategoryColor(def.toLower()));
        }

        auto appendUnique = [&merged](const QString& raw) {
            const QString trimmed = raw.trimmed();
            if (trimmed.isEmpty()) return;
            for (const QString& existing : merged)
            {
                if (existing.compare(trimmed, Qt::CaseInsensitive) == 0) return;
            }
            merged.append(trimmed);
        };

        QSettings settings;
        const QStringList saved = settings.value(QStringLiteral("tasks/customCategories")).toStringList();
        const QVariantMap savedColors = settings.value(QStringLiteral("tasks/categoryColors")).toMap();

        for (auto it = savedColors.cbegin(); it != savedColors.cend(); ++it)
        {
            const QString hex = it.value().toString().trimmed();
            if (!hex.isEmpty())
            {
                m_categoryColors.insert(it.key().toLower(), hex);
            }
        }

        for (const QString& cat : saved)
        {
            appendUnique(cat);
        }

        for (const auto& task : m_taskListModel.tasks())
        {
            appendUnique(task.categoryTag);
        }

        if (m_availableCategories != merged)
        {
            m_availableCategories = merged;
            emit categoriesChanged();
        }
    }

    void TaskManager::saveCustomCategories() const
    {
        QStringList customOnly;
        QVariantMap customColorMap;
        for (const QString& cat : m_availableCategories)
        {
            if (!isDefaultCategory(cat))
            {
                customOnly.append(cat);
                const QString lowerKey = cat.toLower();
                if (m_categoryColors.contains(lowerKey))
                {
                    customColorMap.insert(lowerKey, m_categoryColors.value(lowerKey));
                }
            }
        }
        QSettings settings;
        settings.setValue(QStringLiteral("tasks/customCategories"), customOnly);
        settings.setValue(QStringLiteral("tasks/categoryColors"), customColorMap);
    }

    bool TaskManager::taskMatchesCustomTab(const Task& task, const CustomTab& tab, const QDate today)
    {
        if (task.isCompleted) return false;
        if (tab.priorityFilter >= 0 && static_cast<int>(task.priority) != tab.priorityFilter) return false;
        if (!tab.categoryFilter.isEmpty()
            && task.categoryTag.compare(tab.categoryFilter, Qt::CaseInsensitive) != 0) return false;
        if (tab.projectId > 0 && task.projectId != tab.projectId) return false;
        if (tab.overdueOnly && !task.isOverdue(today)) return false;
        return true;
    }

    void TaskManager::onFocusTick()
    {
        if (!m_focusRunning || m_focusTotalSeconds <= 0) return;

        const int elapsed = m_focusElapsed.isValid()
            ? static_cast<int>(m_focusElapsed.elapsed() / 1000)
            : (m_focusRemainingAtResume - m_focusRemainingSeconds + 1);
        m_focusRemainingSeconds = std::max(0, m_focusRemainingAtResume - elapsed);
        if (m_focusRemainingSeconds <= 0)
        {
            const QString title = focusTaskTitle();
            const int loggedMins = std::max(1, m_focusTotalSeconds / 60);
            stopFocusSession(true);
            emit focusSessionCompleted(title, loggedMins);
            return;
        }

        emit focusTimerChanged();
    }

    QVariantList TaskManager::customTabs() const
    {
        QVariantList list;
        list.reserve(static_cast<qsizetype>(m_customTabs.size()));
        const auto& allTasks = m_taskListModel.tasks();
        const QDate today = QDate::currentDate();

        for (const auto& tab : m_customTabs)
        {
            int count = 0;
            for (const auto& task : allTasks)
            {
                if (taskMatchesCustomTab(task, tab, today)) ++count;
            }

            QVariantMap item;
            item.insert(QStringLiteral("tabId"), tab.tabId);
            item.insert(QStringLiteral("name"), tab.name);
            item.insert(QStringLiteral("iconName"), tab.iconName);
            item.insert(QStringLiteral("colorHex"), tab.colorHex);
            item.insert(QStringLiteral("priorityFilter"), tab.priorityFilter);
            item.insert(QStringLiteral("categoryFilter"), tab.categoryFilter);
            item.insert(QStringLiteral("projectId"), tab.projectId);
            item.insert(QStringLiteral("overdueOnly"), tab.overdueOnly);
            item.insert(QStringLiteral("taskCount"), count);
            list.append(item);
        }
        return list;
    }

    QString TaskManager::focusTaskTitle() const
    {
        if (m_focusTaskId == -1) return QStringLiteral("Free Focus");
        if (m_focusTaskId <= 0) return {};

        if (const Task* task = m_taskListModel.findTaskById(m_focusTaskId)) return task->title;

        return {};
    }

    // --- Smart Views ---

    QString TaskManager::createCustomTab(const QString &name, const QString &iconName,
                                         const QString &colorHex, int priorityFilter,
                                         const QString &categoryFilter, int projectId,
                                         bool overdueOnly)
    {
        const QString trimmedName = name.trimmed();
        if (trimmedName.isEmpty()) return {};

        const int normPri = (priorityFilter >= 0 && priorityFilter <= 2) ? priorityFilter : -1;
        QString normCat = categoryFilter.trimmed();
        if (normCat.compare(QStringLiteral("All"), Qt::CaseInsensitive) == 0)
        {
            normCat.clear();
        }
        const int normProj = (projectId > 0) ? projectId : 0;

        // Smart Views must have at least one active rule
        if (normPri < 0 && normCat.isEmpty() && normProj <= 0 && !overdueOnly) return {};

        CustomTab tab;
        tab.tabId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        tab.name = trimmedName;
        tab.iconName = iconName.trimmed().isEmpty() ? QStringLiteral("target") : iconName.trimmed();
        tab.colorHex = colorHex.trimmed().isEmpty() ? QStringLiteral("#2E8B82") : colorHex.trimmed();
        tab.priorityFilter = normPri;
        tab.categoryFilter = std::move(normCat);
        tab.projectId = normProj;
        tab.overdueOnly = overdueOnly;

        m_customTabs.push_back(tab);
        saveCustomTabs();
        emit customTabsChanged();
        return tab.tabId;
    }

    bool TaskManager::updateCustomTab(const QString &tabId, const QString &name,
                                      const QString &iconName, const QString &colorHex,
                                      int priorityFilter, const QString &categoryFilter,
                                      int projectId, bool overdueOnly)
    {
        const QString trimmedName = name.trimmed();
        if (tabId.isEmpty() || trimmedName.isEmpty()) return false;

        const int normPri = (priorityFilter >= 0 && priorityFilter <= 2) ? priorityFilter : -1;
        QString normCat = categoryFilter.trimmed();
        if (normCat.compare(QStringLiteral("All"), Qt::CaseInsensitive) == 0)
        {
            normCat.clear();
        }
        const int normProj = (projectId > 0) ? projectId : 0;
        if (normPri < 0 && normCat.isEmpty() && normProj <= 0 && !overdueOnly) return false;

        for (auto& tab : m_customTabs)
        {
            if (tab.tabId == tabId)
            {
                tab.name = trimmedName;
                tab.iconName = iconName.trimmed().isEmpty() ? QStringLiteral("target") : iconName.trimmed();
                tab.colorHex = colorHex.trimmed().isEmpty() ? QStringLiteral("#2E8B82") : colorHex.trimmed();
                tab.priorityFilter = normPri;
                tab.categoryFilter = std::move(normCat);
                tab.projectId = normProj;
                tab.overdueOnly = overdueOnly;

                saveCustomTabs();
                if (m_selectedCustomTabId == tabId
                    && m_taskProxyModel.viewMode() == TaskFilterProxyModel::ViewMode::Custom)
                {
                    m_taskProxyModel.setCustomTabCriteria(tab.priorityFilter, tab.categoryFilter,
                                                          tab.projectId, tab.overdueOnly);
                    emit filterStateChanged();
                }
                emit customTabsChanged();
                return true;
            }
        }
        return false;
    }

    bool TaskManager::deleteCustomTab(const QString &tabId)
    {
        for (size_t i = 0; i < m_customTabs.size(); ++i)
        {
            if (m_customTabs[i].tabId == tabId)
            {
                m_customTabs.erase(m_customTabs.begin() + static_cast<std::ptrdiff_t>(i));
                saveCustomTabs();
                if (m_selectedCustomTabId == tabId)
                {
                    selectView(static_cast<int>(TaskFilterProxyModel::ViewMode::Today));
                }
                emit customTabsChanged();
                return true;
            }
        }
        return false;
    }

    int TaskManager::countTasksMatchingSmartView(int priorityFilter, const QString &categoryFilter,
                                                 int projectId, bool overdueOnly) const
    {
        CustomTab probe;
        probe.priorityFilter = (priorityFilter >= 0 && priorityFilter <= 2) ? priorityFilter : -1;
        probe.categoryFilter = categoryFilter.trimmed();
        if (probe.categoryFilter.compare(QStringLiteral("All"), Qt::CaseInsensitive) == 0)
        {
            probe.categoryFilter.clear();
        }
        probe.projectId = (projectId > 0) ? projectId : 0;
        probe.overdueOnly = overdueOnly;

        if (probe.priorityFilter < 0 && probe.categoryFilter.isEmpty()
            && probe.projectId <= 0 && !probe.overdueOnly)
        {
            return 0;
        }

        int count = 0;
        const QDate today = QDate::currentDate();
        for (const auto& task : m_taskListModel.tasks())
        {
            if (taskMatchesCustomTab(task, probe, today)) ++count;
        }
        return count;
    }

    // --- Quick-Add ---

    QVariantMap TaskManager::previewQuickAdd(const QString &rawInput) const
    {
        const ParsedTaskInput parsed = TaskParser::parse(rawInput);

        int matchedProjectId = 0;
        QString matchedProjectName;
        if (!parsed.projectName.isEmpty())
        {
            for (const auto& project : m_projectListModel.projects())
            {
                if (project.name.compare(parsed.projectName, Qt::CaseInsensitive) == 0)
                {
                    matchedProjectId = project.projectId;
                    matchedProjectName = project.name;
                    break;
                }
            }
        }

        QVariantMap result;
        result.insert(QStringLiteral("cleanTitle"), parsed.cleanTitle);
        result.insert(QStringLiteral("hasPriority"), parsed.hasPriority);
        result.insert(QStringLiteral("priority"), static_cast<int>(parsed.priority));
        result.insert(QStringLiteral("priorityText"), priorityToString(parsed.priority));
        result.insert(QStringLiteral("categoryTag"), parsed.categoryTag);
        result.insert(QStringLiteral("projectId"), matchedProjectId);
        result.insert(QStringLiteral("projectName"), matchedProjectName);
        result.insert(QStringLiteral("scheduledDate"),
                      parsed.scheduledDate.isValid() ? parsed.scheduledDate.toString(Qt::ISODate) : QString());
        result.insert(QStringLiteral("dueDate"),
                      parsed.dueDate.isValid() ? parsed.dueDate.toString(Qt::ISODate) : QString());
        result.insert(QStringLiteral("recurrenceRule"), static_cast<int>(parsed.recurrenceRule));
        result.insert(QStringLiteral("recurrenceText"), recurrenceToString(parsed.recurrenceRule));
        result.insert(QStringLiteral("estimatedMinutes"), parsed.estimatedMinutes);
        return result;
    }

    int TaskManager::createTaskFromQuickAdd(const QString &rawInput)
    {
        const ParsedTaskInput parsed = TaskParser::parse(rawInput);
        if (parsed.cleanTitle.trimmed().isEmpty()) return -1;

        int projectId = 0;
        if (!parsed.projectName.isEmpty())
        {
            for (const auto& project : m_projectListModel.projects())
            {
                if (project.name.compare(parsed.projectName, Qt::CaseInsensitive) == 0)
                {
                    projectId = project.projectId;
                    break;
                }
            }
        }

        if (!parsed.categoryTag.isEmpty()) addCustomCategory(parsed.categoryTag);

        const QString scheduledIso = parsed.scheduledDate.isValid()
                                         ? parsed.scheduledDate.toString(Qt::ISODate)
                                         : QString();
        const QString dueIso = parsed.dueDate.isValid()
                                   ? parsed.dueDate.toString(Qt::ISODate)
                                   : QString();

        const int newId = createTaskInternal(
            parsed.cleanTitle,
            projectId,
            scheduledIso,
            dueIso,
            parsed.hasPriority ? static_cast<int>(parsed.priority) : 1,
            parsed.hasPriority,
            parsed.categoryTag.isEmpty() ? QStringLiteral("General") : parsed.categoryTag,
            !parsed.categoryTag.isEmpty(),
            parsed.recurrenceRule,
            parsed.estimatedMinutes);

        return newId;
    }

    void TaskManager::loadCustomTabs()
    {
        m_customTabs.clear();
        QSettings settings;
        bool prunedLegacy = false;
        const int size = settings.beginReadArray(QStringLiteral("tasks/customTabs"));
        for (int i = 0; i < size; ++i)
        {
            settings.setArrayIndex(i);
            CustomTab tab;
            tab.tabId = settings.value(QStringLiteral("tabId")).toString();
            tab.name = settings.value(QStringLiteral("name")).toString().trimmed();
            tab.iconName = settings.value(QStringLiteral("iconName"), QStringLiteral("target")).toString();
            tab.colorHex = settings.value(QStringLiteral("colorHex"), QStringLiteral("#2E8B82")).toString();
            const int rawPri = settings.value(QStringLiteral("priorityFilter"), -1).toInt();
            tab.priorityFilter = (rawPri >= 0 && rawPri <= 2) ? rawPri : -1;
            tab.categoryFilter = settings.value(QStringLiteral("categoryFilter")).toString().trimmed();
            if (tab.categoryFilter.compare(QStringLiteral("All"), Qt::CaseInsensitive) == 0)
            {
                tab.categoryFilter.clear();
            }
            const int rawProj = settings.value(QStringLiteral("projectId"), 0).toInt();
            tab.projectId = (rawProj > 0 && m_projectListModel.getProjectById(rawProj).has_value()) ? rawProj : 0;
            tab.overdueOnly = settings.value(QStringLiteral("overdueOnly"), false).toBool();

            const bool hasRule = tab.priorityFilter >= 0 || !tab.categoryFilter.isEmpty()
                                 || tab.projectId > 0 || tab.overdueOnly;

            if (!tab.tabId.isEmpty() && !tab.name.isEmpty() && hasRule)
            {
                m_customTabs.push_back(std::move(tab));
            }
            else if (!tab.tabId.isEmpty())
            {
                prunedLegacy = true;
            }
        }
        settings.endArray();
        if (prunedLegacy)
        {
            saveCustomTabs();
        }
        m_cachedTabCounts.clear();
        recomputeCounts();
        emit customTabsChanged();
    }

    void TaskManager::saveCustomTabs() const
    {
        QSettings settings;
        settings.remove(QStringLiteral("tasks/customTabs"));
        settings.beginWriteArray(QStringLiteral("tasks/customTabs"));
        for (size_t i = 0; i < m_customTabs.size(); ++i)
        {
            settings.setArrayIndex(static_cast<int>(i));
            const auto& tab = m_customTabs[i];
            settings.setValue(QStringLiteral("tabId"), tab.tabId);
            settings.setValue(QStringLiteral("name"), tab.name);
            settings.setValue(QStringLiteral("iconName"), tab.iconName);
            settings.setValue(QStringLiteral("colorHex"), tab.colorHex);
            settings.setValue(QStringLiteral("priorityFilter"), tab.priorityFilter);
            settings.setValue(QStringLiteral("categoryFilter"), tab.categoryFilter);
            settings.setValue(QStringLiteral("projectId"), tab.projectId);
            settings.setValue(QStringLiteral("overdueOnly"), tab.overdueOnly);
        }
        settings.endArray();
    }

    // --- Counts & Persistence ---

    void TaskManager::recomputeCounts()
    {
        int inbox{0};
        int today{0};
        int upcoming{0};
        int logbook{0};
        int overdue{0};

        const QDate currentDate = QDate::currentDate();
        QHash<int, std::pair<int, int>> projectCounts;

        std::vector<int> nextTabCounts(m_customTabs.size(), 0);

        for (const auto& task : m_taskListModel.tasks())
        {
            if (task.projectId > 0)
            {
                auto& [total, completed] = projectCounts[task.projectId];
                total += 1;
                if (task.isCompleted) completed += 1;
            }

            if (task.isCompleted)
            {
                ++logbook;
            }
            else
            {
                if (task.isInbox()) ++inbox;
                if (task.isToday(currentDate)) ++today;
                if (task.isUpcoming(currentDate)) ++upcoming;
                if (task.isOverdue(currentDate)) ++overdue;

                for (size_t ti = 0; ti < m_customTabs.size(); ++ti)
                {
                    if (taskMatchesCustomTab(task, m_customTabs[ti], currentDate))
                    {
                        nextTabCounts[ti] += 1;
                    }
                }
            }
        }

        m_projectListModel.updateAllTaskCounts(projectCounts);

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

        if (m_cachedTabCounts != nextTabCounts)
        {
            m_cachedTabCounts = std::move(nextTabCounts);
            emit customTabsChanged();
        }
    }
}
