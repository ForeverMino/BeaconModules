#include "taskmanager.h"
#include "databasemanager.h"
#include "taskparser.h"
#include "taskrepository.h"
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QUuid>
#include <algorithm>
#include <array>
#include <cmath>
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
                            m_taskProxyModel(this), m_childTaskProxyModel(this), m_projectListModel(this),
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
        m_childTaskProxyModel.setSourceModel(&m_taskListModel);
        if (TaskRepository::initialize())
        {
            m_projectListModel.setProjects(TaskRepository::loadAllProjects());
            m_taskListModel.setTasks(TaskRepository::loadAllTasks());
            m_focusSessions = TaskRepository::loadAllFocusSessions();
            recomputeTodayFocusedSeconds();
        }
        loadCategories();
        loadCustomTabs();
        recomputeCounts();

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
        const QSignalBlocker blockSelf(this);
        const QSignalBlocker blockTasks(&m_taskListModel);
        persistActiveFocusMinutes();
        m_debouncedSaver.flush();
    }

    void TaskManager::persistActiveFocusMinutes()
    {
        if (m_focusTotalSeconds <= 0) return;

        qint64 totalElapsedMs = m_focusAccumulatedMs;
        if (m_focusRunning && m_focusElapsed.isValid())
        {
            totalElapsedMs += std::max<qint64>(0, m_focusElapsed.elapsed());
        }

        const int totalElapsedSecs = static_cast<int>(totalElapsedMs / 1000);
        m_focusRemainingSeconds = std::max(0, m_focusTotalSeconds - totalElapsedSecs);

        const int elapsedSeconds = std::clamp(m_focusTotalSeconds - m_focusRemainingSeconds, 0, m_focusTotalSeconds);
        const bool completed = (m_focusRemainingSeconds <= 0);

        // Require at least 10 seconds (or full completion) so accidental start/stop clicks don't spam history
        if (elapsedSeconds < 10 && !completed) return;

        FocusSession session;
        if (const Task* task = (m_focusTaskId > 0) ? m_taskListModel.findTaskById(m_focusTaskId) : nullptr)
        {
            session.taskId = task->taskId;
            session.taskTitle = task->title;
            session.projectId = task->projectId;
            session.categoryTag = task->categoryTag;
        }
        else
        {
            session.taskId = 0;
            session.taskTitle = QStringLiteral("Free Focus");
            session.projectId = 0;
            session.categoryTag = QStringLiteral("General");
        }
        session.endedAt = QDateTime::currentDateTime();
        session.startedAt = m_focusStartedAt.isValid()
            ? m_focusStartedAt
            : session.endedAt.addSecs(-elapsedSeconds);
        session.plannedSeconds = m_focusTotalSeconds;
        session.elapsedSeconds = std::max(1, elapsedSeconds);
        session.completed = completed;

        const int newId = TaskRepository::insertFocusSession(session);
        if (newId > 0)
        {
            session.sessionId = newId;
            m_focusSessions.insert(m_focusSessions.begin(), session);
            if (session.taskId > 0)
            {
                syncTaskFocusedMinutesFromSessions(session.taskId);
            }
            recomputeTodayFocusedSeconds();
            notifyFocusAnalyticsChanged();
        }
    }

    void TaskManager::syncTaskFocusedMinutesFromSessions(const int taskId)
    {
        if (taskId <= 0) return;
        int totalSeconds = 0;
        for (const auto& session : m_focusSessions)
        {
            if (session.taskId == taskId)
            {
                totalSeconds += std::max(0, session.elapsedSeconds);
            }
        }
        const int totalMinutes = totalSeconds > 0
            ? std::max(1, static_cast<int>(std::lround(static_cast<double>(totalSeconds) / 60.0)))
            : 0;
        if (m_taskListModel.setTaskFocusedMinutes(taskId, totalMinutes))
        {
            if (const Task* updated = m_taskListModel.findTaskById(taskId))
            {
                m_debouncedSaver.remove(taskId);
                TaskRepository::updateTask(*updated);
            }
        }
    }

    void TaskManager::recomputeTodayFocusedSeconds()
    {
        const QDate today = QDate::currentDate();
        int total = 0;
        for (const auto& session : m_focusSessions)
        {
            const QDate d = session.startedAt.isValid() ? session.startedAt.date() : session.endedAt.date();
            if (d == today)
            {
                total += std::max(0, session.elapsedSeconds);
            }
        }
        m_todayFocusedSeconds = total;
    }

    void TaskManager::notifyFocusAnalyticsChanged()
    {
        ++m_analyticsRevision;
        emit focusAnalyticsChanged();
    }

    void TaskManager::onMidnightCheck()
    {
        const QDate today = QDate::currentDate();
        if (today == m_lastCheckedDate) return;
        m_lastCheckedDate = today;

        m_taskListModel.refreshDateRoles();
        m_taskProxyModel.invalidate();
        recomputeCounts();
        recomputeTodayFocusedSeconds();
        notifyFocusAnalyticsChanged();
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
        const int normalizedTaskId = taskId > 0 ? taskId : 0;
        int nextExpandedId = 0;
        if (const Task* target = (normalizedTaskId > 0) ? m_taskListModel.findTaskById(normalizedTaskId) : nullptr)
        {
            nextExpandedId = target->parentTaskId > 0 ? target->parentTaskId : target->taskId;
        }

        if (m_selectedTaskId == normalizedTaskId && m_expandedTaskId == nextExpandedId) return;
        m_selectedTaskId = normalizedTaskId;
        m_expandedTaskId = nextExpandedId;
        m_childTaskProxyModel.setParentTaskId(m_expandedTaskId);
        emit selectedTaskChanged();
    }

    void TaskManager::syncParentSubtaskCounts(const int parentTaskId)
    {
        if (parentTaskId <= 0) return;
        int total = 0;
        int completed = 0;
        for (const auto& t : m_taskListModel.tasks())
        {
            if (t.parentTaskId == parentTaskId)
            {
                ++total;
                if (t.isCompleted) ++completed;
            }
        }
        m_taskListModel.updateSubtaskCounts(parentTaskId, total, completed);
    }

    // --- Tasks CRUD ---

    int TaskManager::createTask(const QString &title, int projectId, const QString &scheduledDateIso,
        const QString &dueDateIso, int priority, const QString &categoryTag)
    {
        // Structured UI modal already pre-seeds & explicitly passes every field; never overwrite user overrides
        return createTaskInternal(title, projectId, scheduledDateIso, dueDateIso,
                                  priority, true, categoryTag, true,
                                  RecurrenceRule::None, 0, false);
    }

    int TaskManager::createTaskInternal(const QString& title, int projectId,
                                        const QString& scheduledDateIso, const QString& dueDateIso,
                                        int priority, bool hasExplicitPriority,
                                        const QString& categoryTag, bool hasExplicitCategory,
                                        RecurrenceRule recurrenceRule, int estimatedMinutes,
                                        bool applyActiveViewDefaults)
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

        if (applyActiveViewDefaults)
        {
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
        if (!m_focusSessions.empty()) notifyFocusAnalyticsChanged();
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
            if (!m_focusSessions.empty()) notifyFocusAnalyticsChanged();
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
            if (!m_focusSessions.empty()) notifyFocusAnalyticsChanged();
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
        if (!m_focusSessions.empty()) notifyFocusAnalyticsChanged();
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
            const bool saved = TaskRepository::updateTask(*task);
            if (!m_focusSessions.empty()) notifyFocusAnalyticsChanged();
            return saved;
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
            const bool saved = TaskRepository::updateTask(*task);
            if (!m_focusSessions.empty()) notifyFocusAnalyticsChanged();
            return saved;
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

    QVariantList TaskManager::searchForQuickSwitcher(const QString& query,
                                                     const int maxResults,
                                                     const int kindFilter) const
    {
        if (maxResults <= 0) return {};

        const bool includeTasks = (kindFilter == 0 || kindFilter == 1);
        const bool includeFolders = (kindFilter == 0 || kindFilter == 2);
        const QString q = query.trimmed().toLower();
        const QDate today = QDate::currentDate();

        auto scoreText = [&](const QString& rawTitle, const QString& rawSecondary) -> int {
            if (q.isEmpty()) return 50;
            const QString title = rawTitle.toLower();
            if (title == q) return 120;
            if (title.startsWith(q)) return 100;

            const qsizetype idx = title.indexOf(q);
            if (idx > 0 && (title.at(idx - 1).isSpace() || title.at(idx - 1) == QLatin1Char('-')
                            || title.at(idx - 1) == QLatin1Char('_')))
            {
                return 88;
            }
            if (idx >= 0) return 74;

            qsizetype qi = 0;
            for (qsizetype ti = 0; ti < title.size() && qi < q.size(); ++ti)
            {
                if (title.at(ti) == q.at(qi)) ++qi;
            }
            if (qi == q.size() && q.size() >= 2) return 58;

            if (!rawSecondary.isEmpty() && rawSecondary.toLower().contains(q)) return 42;
            return 0;
        };

        QHash<int, QString> projNames;
        QHash<int, int> projCounts;
        for (const Project& proj : m_projectListModel.projects())
        {
            projNames.insert(proj.projectId, proj.name);
        }
        for (const Task& task : m_taskListModel.tasks())
        {
            if (task.parentTaskId == 0 && !task.isCompleted && task.projectId > 0)
            {
                projCounts[task.projectId] += 1;
            }
        }

        struct ScoredHit
        {
            int score{0};
            qint64 recency{0};
            QVariantMap item;
        };
        std::vector<ScoredHit> taskHits;
        std::vector<ScoredHit> folderHits;

        // 1. Tasks & Subtasks
        if (includeTasks)
        for (const Task& task : m_taskListModel.tasks())
        {
            const QString projName = task.projectId > 0 ? projNames.value(task.projectId) : QString();
            const QString parentTitle = task.parentTaskId > 0
                ? (m_taskListModel.findTaskById(task.parentTaskId)
                       ? m_taskListModel.findTaskById(task.parentTaskId)->title
                       : QString())
                : QString();
            const QString secondary = projName + QLatin1Char(' ') + task.categoryTag
                + QLatin1Char(' ') + parentTitle + QLatin1Char(' ') + task.description;

            int score = scoreText(task.title, secondary);
            if (score <= 0) continue;

            if (task.isCompleted)
            {
                score -= 22;
            }
            else
            {
                if (task.isOverdue(today)) score += 6;
                else if (task.scheduledDate.isValid() && task.scheduledDate <= today) score += 4;
                if (task.priority == Priority::High) score += 3;
            }

            QStringList subParts;
            if (!parentTitle.isEmpty()) subParts.append(QStringLiteral("Subtask of ") + parentTitle);
            if (!projName.isEmpty()) subParts.append(projName);
            if (!task.categoryTag.isEmpty() && task.categoryTag != QLatin1StringView("General"))
            {
                subParts.append(task.categoryTag);
            }
            if (task.isCompleted)
            {
                subParts.append(QStringLiteral("Completed"));
            }
            else
            {
                if (task.isOverdue(today)) subParts.append(QStringLiteral("Overdue"));
                else if (task.dueDate.isValid()) subParts.append(QStringLiteral("Due ") + task.dueDate.toString(QStringLiteral("MMM d")));
                else if (task.scheduledDate.isValid()) subParts.append(task.scheduledDate.toString(QStringLiteral("MMM d")));
                if (task.priority == Priority::High) subParts.append(QStringLiteral("High priority"));
            }

            QVariantMap map;
            map.insert(QStringLiteral("kind"), QStringLiteral("task"));
            map.insert(QStringLiteral("id"), task.taskId);
            map.insert(QStringLiteral("title"), task.title);
            map.insert(QStringLiteral("subtitle"), subParts.isEmpty() ? QStringLiteral("Inbox") : subParts.join(QStringLiteral("  ·  ")));
            map.insert(QStringLiteral("badge"), task.isCompleted ? QStringLiteral("DONE") : QStringLiteral("TASK"));
            map.insert(QStringLiteral("iconName"), QStringLiteral("check"));
            map.insert(QStringLiteral("colorHex"), task.colorHex);
            map.insert(QStringLiteral("isCompleted"), task.isCompleted);
            map.insert(QStringLiteral("isOverdue"), !task.isCompleted && task.isOverdue(today));
            map.insert(QStringLiteral("priority"), static_cast<int>(task.priority));
            map.insert(QStringLiteral("score"), score);
            taskHits.push_back({.score = score,
                                .recency = task.updatedAt.toSecsSinceEpoch(),
                                .item = std::move(map)});
        }

        // 2. Projects
        if (includeFolders)
        for (const Project& proj : m_projectListModel.projects())
        {
            const int score = scoreText(proj.name, QStringLiteral("project"));
            if (score <= 0) continue;

            const int cnt = projCounts.value(proj.projectId, 0);
            const QString sub = QString::number(cnt) + (cnt == 1 ? QStringLiteral(" active task") : QStringLiteral(" active tasks"));

            QVariantMap map;
            map.insert(QStringLiteral("kind"), QStringLiteral("project"));
            map.insert(QStringLiteral("id"), proj.projectId);
            map.insert(QStringLiteral("title"), proj.name);
            map.insert(QStringLiteral("subtitle"), sub);
            map.insert(QStringLiteral("badge"), QStringLiteral("PROJECT"));
            map.insert(QStringLiteral("iconName"), QStringLiteral("folder"));
            map.insert(QStringLiteral("colorHex"), proj.colorHex);
            map.insert(QStringLiteral("score"), score - 4);
            folderHits.push_back({.score = score - 4, .recency = 0, .item = std::move(map)});
        }

        // 3. Smart Views (Custom Tabs)
        if (includeFolders)
        for (size_t ti = 0; ti < m_customTabs.size(); ++ti)
        {
            const CustomTab& tab = m_customTabs[ti];
            const int score = scoreText(tab.name, QStringLiteral("smart view filter ") + tab.categoryFilter);
            if (score <= 0) continue;

            int cnt = 0;
            if (ti < m_cachedTabCounts.size())
            {
                cnt = m_cachedTabCounts[ti];
            }
            else
            {
                for (const auto& t : m_taskListModel.tasks())
                {
                    if (taskMatchesCustomTab(t, tab, today)) ++cnt;
                }
            }
            const QString sub = QString::number(cnt) + (cnt == 1 ? QStringLiteral(" matching task") : QStringLiteral(" matching tasks"));

            QVariantMap map;
            map.insert(QStringLiteral("kind"), QStringLiteral("smartview"));
            map.insert(QStringLiteral("tabId"), tab.tabId);
            map.insert(QStringLiteral("title"), tab.name);
            map.insert(QStringLiteral("subtitle"), sub);
            map.insert(QStringLiteral("badge"), QStringLiteral("VIEW"));
            map.insert(QStringLiteral("iconName"), tab.iconName);
            map.insert(QStringLiteral("colorHex"), tab.colorHex);
            map.insert(QStringLiteral("score"), score - 3);
            folderHits.push_back({.score = score - 3, .recency = 0, .item = std::move(map)});
        }

        auto hitComparator = [](const ScoredHit& a, const ScoredHit& b) {
            if (a.score != b.score) return a.score > b.score;
            return a.recency > b.recency;
        };
        std::ranges::sort(taskHits, hitComparator);
        std::ranges::sort(folderHits, hitComparator);

        QVariantList out;
        if (kindFilter == 0)
        {
            const int taskLimit = std::min<int>(maxResults, static_cast<int>(taskHits.size()));
            const int folderLimit = std::min<int>(std::max(4, maxResults / 3), static_cast<int>(folderHits.size()));
            out.reserve(taskLimit + folderLimit);
            for (int i = 0; i < taskLimit; ++i) out.append(taskHits[static_cast<size_t>(i)].item);
            for (int i = 0; i < folderLimit; ++i) out.append(folderHits[static_cast<size_t>(i)].item);
        }
        else
        {
            const auto& selected = (kindFilter == 2) ? folderHits : taskHits;
            const int limit = std::min<int>(maxResults, static_cast<int>(selected.size()));
            out.reserve(limit);
            for (int i = 0; i < limit; ++i) out.append(selected[static_cast<size_t>(i)].item);
        }
        return out;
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
        const int newTaskId = createTaskInternal(title, 0, scheduledDateIso, {}, priority, true,
                                                 QStringLiteral("General"), true,
                                                 RecurrenceRule::None, 0, false);
        if (newTaskId <= 0) return -1;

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

        if (!TaskRepository::removeAllLinksForNote(noteId)) return;

        for (const int taskId : affectedTaskIds)
        {
            m_taskListModel.removeTaskLinkedNote(taskId, noteId);
            if (const Task* updated = m_taskListModel.findTaskById(taskId))
            {
                m_debouncedSaver.remove(taskId);
                TaskRepository::updateTask(*updated);
            }
        }

        // Also scrub the deleted note from any pending undo snapshot (parent + child subtasks)
        if (m_undoSnapshot)
        {
            auto& snapIds = m_undoSnapshot->task.linkedNoteIds;
            std::erase(snapIds, noteId);
            m_undoSnapshot->task.linkedNoteId = snapIds.empty() ? 0 : snapIds.front();
            for (auto& childSnap : m_undoSnapshot->childTasks)
            {
                auto& childIds = childSnap.task.linkedNoteIds;
                std::erase(childIds, noteId);
                childSnap.task.linkedNoteId = childIds.empty() ? 0 : childIds.front();
            }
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
                if (restored.parentTaskId > 0 && !m_taskListModel.findTaskById(restored.parentTaskId))
                {
                    restored.parentTaskId = 0;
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
                std::vector<Task> restoredChildren;
                std::vector<std::pair<int, std::vector<int>>> childSessionRelinks;
                bool childrenOk = true;
                for (const auto& childSnap : snap.childTasks)
                {
                    Task child = childSnap.task;
                    child.taskId = 0;
                    child.parentTaskId = restoredId;
                    if (child.projectId > 0 && !m_projectListModel.getProjectById(child.projectId).has_value())
                    {
                        child.projectId = 0;
                    }
                    child.updatedAt = QDateTime::currentDateTime();
                    const int newChildId = TaskRepository::insertTask(child);
                    if (newChildId <= 0)
                    {
                        childrenOk = false;
                        break;
                    }
                    child.taskId = newChildId;
                    for (int nid : child.linkedNoteIds)
                    {
                        if (nid > 0) TaskRepository::addTaskNoteLink(newChildId, nid);
                    }
                    if (!childSnap.detachedFocusSessionIds.empty())
                    {
                        if (!TaskRepository::relinkFocusSessionsToTask(childSnap.detachedFocusSessionIds, newChildId))
                        {
                            childrenOk = false;
                            break;
                        }
                        childSessionRelinks.emplace_back(newChildId, childSnap.detachedFocusSessionIds);
                    }
                    ++totalSubs;
                    if (child.isCompleted) ++completedSubs;
                    restoredChildren.push_back(std::move(child));
                }

                restored.subtaskCount = totalSubs;
                restored.completedSubtaskCount = completedSubs;
                for (int nid : snap.task.linkedNoteIds)
                {
                    if (nid > 0) TaskRepository::addTaskNoteLink(restoredId, nid);
                }
                const bool relinkedOk = childrenOk
                    && TaskRepository::relinkFocusSessionsToTask(snap.detachedFocusSessionIds, restoredId);
                if (!relinkedOk || (startedTx && !db.commit()))
                {
                    if (startedTx) db.rollback();
                    m_undoSnapshot = std::move(snap);
                    return false;
                }

                bool anySessionRelinked = false;
                if (!snap.detachedFocusSessionIds.empty())
                {
                    const QSet<int> relinkSet(snap.detachedFocusSessionIds.cbegin(), snap.detachedFocusSessionIds.cend());
                    for (auto& session : m_focusSessions)
                    {
                        if (relinkSet.contains(session.sessionId))
                        {
                            session.taskId = restoredId;
                            anySessionRelinked = true;
                        }
                    }
                }
                for (const auto& [newChildId, sessIds] : childSessionRelinks)
                {
                    const QSet<int> relinkSet(sessIds.cbegin(), sessIds.cend());
                    for (auto& session : m_focusSessions)
                    {
                        if (relinkSet.contains(session.sessionId))
                        {
                            session.taskId = newChildId;
                            anySessionRelinked = true;
                        }
                    }
                }
                if (anySessionRelinked) notifyFocusAnalyticsChanged();

                restored.linkedNoteIds = snap.task.linkedNoteIds;
                m_taskListModel.addTask(restored);
                bool anyLinkedNotes = !restored.linkedNoteIds.empty();
                for (const auto& child : restoredChildren)
                {
                    if (!child.linkedNoteIds.empty()) anyLinkedNotes = true;
                    m_taskListModel.addTask(child);
                }
                if (restored.parentTaskId > 0)
                {
                    syncParentSubtaskCounts(restored.parentTaskId);
                }
                emit undoStateChanged();
                recomputeCounts();
                if (anyLinkedNotes) emit taskNoteLinksChanged();
                return true;
            }
            case UndoSnapshot::Action::CompletedTask:
            {
                if (snap.spawnedTaskId > 0)
                {
                    QSet<int> spawnedFamilyIds;
                    spawnedFamilyIds.insert(snap.spawnedTaskId);
                    for (const auto& t : m_taskListModel.tasks())
                    {
                        if (t.parentTaskId == snap.spawnedTaskId)
                        {
                            spawnedFamilyIds.insert(t.taskId);
                            m_debouncedSaver.remove(t.taskId);
                            if (m_focusTaskId == t.taskId) stopFocusSession(false);
                        }
                    }
                    if (m_focusTaskId == snap.spawnedTaskId) stopFocusSession(false);
                    m_debouncedSaver.remove(snap.spawnedTaskId);
                    TaskRepository::deleteTask(snap.spawnedTaskId);
                    if (spawnedFamilyIds.contains(m_selectedTaskId) || m_expandedTaskId == snap.spawnedTaskId)
                    {
                        m_selectedTaskId = 0;
                        m_expandedTaskId = 0;
                        m_childTaskProxyModel.setParentTaskId(0);
                        emit selectedTaskChanged();
                    }
                    m_taskListModel.removeTasksByParent(snap.spawnedTaskId);
                    m_taskListModel.removeTask(snap.spawnedTaskId);
                    for (auto& session : m_focusSessions)
                    {
                        if (spawnedFamilyIds.contains(session.taskId)) session.taskId = 0;
                    }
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
                if (snap.task.parentTaskId > 0)
                {
                    syncParentSubtaskCounts(snap.task.parentTaskId);
                }

                emit undoStateChanged();
                recomputeCounts();
                if (!m_focusSessions.empty()) notifyFocusAnalyticsChanged();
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

        mins = std::clamp(mins, 1, 1440);
        m_focusTaskId = resolvedTaskId;
        m_focusTotalSeconds = mins * 60;
        m_focusRemainingSeconds = m_focusTotalSeconds;
        m_focusAccumulatedMs = 0;
        m_focusStartedAt = QDateTime::currentDateTime();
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
            m_focusAccumulatedMs += std::max<qint64>(0, m_focusElapsed.elapsed());
        }
        m_focusRemainingSeconds = std::max(0, m_focusTotalSeconds - static_cast<int>(m_focusAccumulatedMs / 1000));
        m_focusTimer.stop();
        m_focusRunning = false;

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

    void TaskManager::resumeFocusSession()
    {
        if (m_focusTotalSeconds <= 0 || m_focusRunning || m_focusRemainingSeconds <= 0) return;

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
        m_focusAccumulatedMs = 0;
        m_focusStartedAt = QDateTime();
        m_focusRunning = false;
        emit focusTimerChanged();
    }

    bool TaskManager::toggleTaskCompleted(int taskId)
    {
        const Task* existingPtr = m_taskListModel.findTaskById(taskId);
        if (!existingPtr) return false;
        const bool markingCompleted = !existingPtr->isCompleted;

        // If completing the task currently being focused, stop & log the Pomodoro session first so it never runs invisibly
        if (markingCompleted && m_focusTaskId == taskId)
        {
            stopFocusSession(true);
            existingPtr = m_taskListModel.findTaskById(taskId);
            if (!existingPtr) return false;
        }

        const Task existing = *existingPtr;

        // Manually uncompleting the task from a CompletedTask undo snapshot invalidates that snapshot
        if (!markingCompleted && m_undoSnapshot
            && m_undoSnapshot->action == UndoSnapshot::Action::CompletedTask
            && m_undoSnapshot->task.taskId == taskId)
        {
            dismissUndo();
        }

        // Persist DB transaction before mutating in-memory models so failures cannot desync or break recurring series
        const bool shouldSpawnRecurring = markingCompleted && existing.recurrenceRule != RecurrenceRule::None;
        Task candidate = existing;
        candidate.isCompleted = markingCompleted;
        candidate.completedAt = markingCompleted ? QDateTime::currentDateTime() : QDateTime();
        candidate.updatedAt = QDateTime::currentDateTime();
        if (shouldSpawnRecurring) candidate.recurrenceRule = RecurrenceRule::None;

        m_debouncedSaver.remove(taskId);
        QSqlDatabase db = Beacon::DatabaseManager::database();
        const bool startedTx = shouldSpawnRecurring && db.transaction();
        if (!TaskRepository::updateTask(candidate))
        {
            if (startedTx) db.rollback();
            return false;
        }

        std::optional<Task> spawnedTask;
        std::vector<Task> spawnedChildren;
        if (shouldSpawnRecurring)
        {
            Task nextTask;
            nextTask.parentTaskId = existing.parentTaskId;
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
            if (nextId <= 0)
            {
                if (startedTx) db.rollback();
                return false;
            }

            nextTask.taskId = nextId;
            int clonedCount = 0;
            for (const auto& child : m_taskListModel.tasks())
            {
                if (child.parentTaskId != taskId) continue;
                Task childCopy = child;
                childCopy.taskId = 0;
                childCopy.parentTaskId = nextId;
                childCopy.isCompleted = false;
                childCopy.completedAt = QDateTime();
                childCopy.focusedMinutes = 0;
                childCopy.createdAt = childCopy.updatedAt = QDateTime::currentDateTime();
                const int newChildId = TaskRepository::insertTask(childCopy);
                if (newChildId > 0)
                {
                    childCopy.taskId = newChildId;
                    for (int nid : childCopy.linkedNoteIds)
                    {
                        if (nid > 0) TaskRepository::addTaskNoteLink(newChildId, nid);
                    }
                    spawnedChildren.push_back(std::move(childCopy));
                    ++clonedCount;
                }
            }

            nextTask.subtaskCount = clonedCount;
            nextTask.completedSubtaskCount = 0;
            for (int nid : existing.linkedNoteIds)
            {
                if (nid > 0) TaskRepository::addTaskNoteLink(nextId, nid);
            }
            spawnedTask = std::move(nextTask);
        }

        if (startedTx && !db.commit())
        {
            db.rollback();
            return false;
        }

        m_taskListModel.setTaskCompleted(taskId, markingCompleted);
        if (shouldSpawnRecurring)
        {
            m_taskListModel.updateTaskRecurrence(taskId, RecurrenceRule::None);
        }
        if (spawnedTask)
        {
            m_taskListModel.addTask(*spawnedTask);
            for (const auto& childCopy : spawnedChildren)
            {
                m_taskListModel.addTask(childCopy);
            }
        }
        if (existing.parentTaskId > 0)
        {
            syncParentSubtaskCounts(existing.parentTaskId);
        }

        if (markingCompleted)
        {
            UndoSnapshot snapshot;
            snapshot.action = UndoSnapshot::Action::CompletedTask;
            snapshot.task = existing;
            snapshot.spawnedTaskId = spawnedTask ? spawnedTask->taskId : 0;
            snapshot.message = spawnedTask
                ? QStringLiteral("Completed \"%1\" — next %2 scheduled")
                    .arg(existing.title, recurrenceToString(existing.recurrenceRule).toLower())
                : QStringLiteral("Completed \"%1\"").arg(existing.title);
            m_undoSnapshot = std::move(snapshot);
            emit undoStateChanged();
        }

        recomputeCounts();
        if (!m_focusSessions.empty()) notifyFocusAnalyticsChanged();
        emit taskNoteLinksChanged();
        return true;
    }

    bool TaskManager::deleteTask(int taskId)
    {
        if (taskId <= 0) return false;

        const auto existing = m_taskListModel.getTaskById(taskId);
        std::vector<UndoChildSnapshot> savedChildren;
        QSet<int> familyIds;
        familyIds.insert(taskId);
        bool anyLinkedNotes = existing && !existing->linkedNoteIds.empty();

        for (const auto& t : m_taskListModel.tasks())
        {
            if (t.parentTaskId == taskId)
            {
                familyIds.insert(t.taskId);
                if (!t.linkedNoteIds.empty()) anyLinkedNotes = true;
                UndoChildSnapshot cs;
                cs.task = t;
                savedChildren.push_back(std::move(cs));
            }
        }

        if (!TaskRepository::deleteTask(taskId)) return false;

        for (int fid : familyIds)
        {
            m_debouncedSaver.remove(fid);
            if (m_focusTaskId == fid) stopFocusSession(false);
        }

        const int parentOfDeleted = existing ? existing->parentTaskId : 0;
        if (familyIds.contains(m_selectedTaskId) || m_expandedTaskId == taskId)
        {
            if (parentOfDeleted > 0)
            {
                m_selectedTaskId = parentOfDeleted;
                m_expandedTaskId = parentOfDeleted;
                m_childTaskProxyModel.setParentTaskId(parentOfDeleted);
            }
            else
            {
                m_selectedTaskId = 0;
                m_expandedTaskId = 0;
                m_childTaskProxyModel.setParentTaskId(0);
            }
            emit selectedTaskChanged();
        }

        m_taskListModel.removeTasksByParent(taskId);
        m_taskListModel.removeTask(taskId);

        if (parentOfDeleted > 0)
        {
            syncParentSubtaskCounts(parentOfDeleted);
        }

        std::vector<int> detachedSessionIds;
        bool anySessionDetached = false;
        for (auto& session : m_focusSessions)
        {
            if (session.taskId == taskId)
            {
                detachedSessionIds.push_back(session.sessionId);
                session.taskId = 0;
                anySessionDetached = true;
            }
            else if (familyIds.contains(session.taskId))
            {
                for (auto& cs : savedChildren)
                {
                    if (cs.task.taskId == session.taskId)
                    {
                        cs.detachedFocusSessionIds.push_back(session.sessionId);
                        break;
                    }
                }
                session.taskId = 0;
                anySessionDetached = true;
            }
        }
        if (anySessionDetached)
        {
            notifyFocusAnalyticsChanged();
        }
        if (existing)
        {
            UndoSnapshot snapshot;
            snapshot.action = UndoSnapshot::Action::DeletedTask;
            snapshot.task = *existing;
            snapshot.childTasks = std::move(savedChildren);
            snapshot.detachedFocusSessionIds = std::move(detachedSessionIds);
            snapshot.message = QStringLiteral("Deleted \"%1\"").arg(existing->title);
            m_undoSnapshot = std::move(snapshot);
            emit undoStateChanged();
        }
        recomputeCounts();
        if (anyLinkedNotes) emit taskNoteLinksChanged();
        return true;
    }

    bool TaskManager::clearLogbook()
    {
        if (!TaskRepository::deleteCompletedTasks()) return false;

        bool focusedTaskDeleted = false;
        bool linkedTaskDeleted = false;
        QSet<int> deletedRootIds;
        for (const auto& task : m_taskListModel.tasks())
        {
            if (task.parentTaskId <= 0 && task.isCompleted)
            {
                deletedRootIds.insert(task.taskId);
            }
        }
        QSet<int> deletedTaskIds = deletedRootIds;
        for (const auto& task : m_taskListModel.tasks())
        {
            if (deletedRootIds.contains(task.taskId) || deletedRootIds.contains(task.parentTaskId))
            {
                deletedTaskIds.insert(task.taskId);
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

        if (deletedTaskIds.contains(m_selectedTaskId) || deletedTaskIds.contains(m_expandedTaskId))
        {
            m_selectedTaskId = 0;
            m_expandedTaskId = 0;
            m_childTaskProxyModel.setParentTaskId(0);
            emit selectedTaskChanged();
        }

        m_taskListModel.removeCompletedTasks();

        bool sessionsTouched = false;
        for (auto& session : m_focusSessions)
        {
            if (session.taskId > 0 && deletedTaskIds.contains(session.taskId))
            {
                session.taskId = 0;
                sessionsTouched = true;
            }
        }
        if (sessionsTouched) notifyFocusAnalyticsChanged();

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

        // Batch-update sortOrder in memory (triggers in-place proxy re-sort without model reset/delegate flicker)
        std::vector<std::pair<int, int>> targetOrders;
        targetOrders.reserve(orderedIds.size());
        for (size_t i = 0; i < orderedIds.size(); ++i)
        {
            targetOrders.emplace_back(orderedIds[i], existingSlots[i]);
        }

        const auto dirtyOrders = m_taskListModel.updateTaskSortOrdersBatch(targetOrders);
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
        details.insert(QStringLiteral("parentTaskId"), task->parentTaskId);
        if (task->parentTaskId > 0)
        {
            if (const Task* parent = m_taskListModel.findTaskById(task->parentTaskId))
            {
                details.insert(QStringLiteral("parentTaskTitle"), parent->title);
            }
            else
            {
                details.insert(QStringLiteral("parentTaskTitle"), QString());
            }
        }
        else
        {
            details.insert(QStringLiteral("parentTaskTitle"), QString());
        }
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

        const bool updated = m_projectListModel.updateProject(projectId, existing->name, existing->colorHex);
        if (updated && !m_focusSessions.empty()) notifyFocusAnalyticsChanged();
        return updated;
    }

    bool TaskManager::deleteProject(int projectId)
    {
        if (projectId <= 0) return false;

        if (!TaskRepository::deleteProject(projectId)) return false;
        m_projectListModel.removeProject(projectId);
        m_taskListModel.clearProjectFromTasks(projectId);

        for (auto& session : m_focusSessions)
        {
            if (session.projectId == projectId)
            {
                session.projectId = 0;
            }
        }
        if (!m_focusSessions.empty())
        {
            notifyFocusAnalyticsChanged();
        }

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
            m_cachedTabCounts.clear();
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

    // --- Subtasks CRUD (First-Class Nested Child Tasks) ---

    int TaskManager::createSubtask(int taskId, const QString &title)
    {
        const QString trimmedInput = title.trimmed();
        if (taskId <= 0 || trimmedInput.isEmpty()) return -1;

        const Task* parentTask = m_taskListModel.findTaskById(taskId);
        if (!parentTask || parentTask->parentTaskId > 0) return -1;

        // Support full Quick-Add syntax directly inside the subtask input (e.g. "Warmup !high tomorrow ~15m")
        const ParsedTaskInput parsed = TaskParser::parse(trimmedInput);
        const QString cleanTitle = parsed.cleanTitle.trimmed().isEmpty() ? trimmedInput : parsed.cleanTitle.trimmed();

        int resolvedProjectId = parentTask->projectId;
        if (!parsed.projectName.isEmpty())
        {
            for (const auto& project : m_projectListModel.projects())
            {
                if (project.name.compare(parsed.projectName, Qt::CaseInsensitive) == 0)
                {
                    resolvedProjectId = project.projectId;
                    break;
                }
            }
        }

        QString resolvedCategory = parentTask->categoryTag;
        if (!parsed.categoryTag.isEmpty())
        {
            addCustomCategory(parsed.categoryTag);
            resolvedCategory = parsed.categoryTag;
        }

        int maxSortOrder = -1;
        for (const auto& t : m_taskListModel.tasks())
        {
            if (t.parentTaskId == taskId)
            {
                maxSortOrder = std::max(maxSortOrder, t.sortOrder);
            }
        }

        Task childTask;
        childTask.parentTaskId = taskId;
        childTask.projectId = resolvedProjectId;
        childTask.title = cleanTitle;
        childTask.priority = parsed.hasPriority ? parsed.priority : Priority::Medium;
        childTask.categoryTag = resolvedCategory.isEmpty() ? QStringLiteral("General") : resolvedCategory;
        childTask.scheduledDate = parsed.scheduledDate;
        childTask.dueDate = parsed.dueDate;
        childTask.recurrenceRule = parsed.recurrenceRule;
        childTask.estimatedMinutes = std::max(0, parsed.estimatedMinutes);
        childTask.sortOrder = maxSortOrder + 1;
        childTask.createdAt = childTask.updatedAt = QDateTime::currentDateTime();

        const int newId = TaskRepository::insertTask(childTask);
        if (newId <= 0) return -1;

        childTask.taskId = newId;
        m_taskListModel.addTask(childTask);
        syncParentSubtaskCounts(taskId);
        return newId;
    }

    bool TaskManager::toggleSubtask(int subtaskId)
    {
        return toggleTaskCompleted(subtaskId);
    }

    bool TaskManager::updateSubtaskTitle(int subtaskId, const QString &title)
    {
        return updateTaskTitle(subtaskId, title);
    }

    bool TaskManager::deleteSubtask(int subtaskId)
    {
        return deleteTask(subtaskId);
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
            m_cachedTabCounts.clear();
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

        if (m_undoSnapshot)
        {
            if (m_undoSnapshot->task.categoryTag.compare(trimmed, Qt::CaseInsensitive) == 0)
            {
                m_undoSnapshot->task.categoryTag = QStringLiteral("General");
            }
            for (auto& childSnap : m_undoSnapshot->childTasks)
            {
                if (childSnap.task.categoryTag.compare(trimmed, Qt::CaseInsensitive) == 0)
                {
                    childSnap.task.categoryTag = QStringLiteral("General");
                }
            }
        }

        m_availableCategories.removeAt(foundIdx);
        m_categoryColors.remove(trimmed.toLower());
        saveCustomCategories();

        if (m_taskProxyModel.categoryFilter().compare(trimmed, Qt::CaseInsensitive) == 0)
        {
            setCategoryFilter(QString());
        }

        emit categoriesChanged();
        if (!m_focusSessions.empty()) notifyFocusAnalyticsChanged();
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
        if (task.parentTaskId > 0 || task.isCompleted) return false;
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

        const qint64 elapsedMs = m_focusAccumulatedMs
            + (m_focusElapsed.isValid() ? std::max<qint64>(0, m_focusElapsed.elapsed()) : 1000);
        m_focusRemainingSeconds = std::max(0, m_focusTotalSeconds - static_cast<int>(elapsedMs / 1000));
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
        const bool hasCached = (m_cachedTabCounts.size() == m_customTabs.size());
        const auto& allTasks = m_taskListModel.tasks();
        const QDate today = QDate::currentDate();

        for (size_t i = 0; i < m_customTabs.size(); ++i)
        {
            const auto& tab = m_customTabs[i];
            int count = 0;
            if (hasCached)
            {
                count = m_cachedTabCounts[i];
            }
            else
            {
                for (const auto& task : allTasks)
                {
                    if (taskMatchesCustomTab(task, tab, today)) ++count;
                }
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
        m_cachedTabCounts.clear();
        saveCustomTabs();
        recomputeCounts();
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

                m_cachedTabCounts.clear();
                saveCustomTabs();
                recomputeCounts();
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
                m_cachedTabCounts.clear();
                saveCustomTabs();
                recomputeCounts();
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
            if (task.parentTaskId > 0) continue;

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

    bool TaskManager::deleteFocusSession(const int sessionId)
    {
        if (sessionId <= 0) return false;

        const auto it = std::ranges::find_if(m_focusSessions, [sessionId](const FocusSession& s) {
            return s.sessionId == sessionId;
        });
        if (it == m_focusSessions.end()) return false;

        if (!TaskRepository::deleteFocusSession(sessionId)) return false;

        const int affectedTaskId = it->taskId;
        m_focusSessions.erase(it);
        if (affectedTaskId > 0)
        {
            syncTaskFocusedMinutesFromSessions(affectedTaskId);
        }

        recomputeTodayFocusedSeconds();
        notifyFocusAnalyticsChanged();
        return true;
    }

    QVariantMap TaskManager::getTaskFocusSummary(const int taskId) const
    {
        QVariantMap summary;
        if (taskId <= 0)
        {
            summary.insert(QStringLiteral("estimatedMinutes"), 0);
            summary.insert(QStringLiteral("totalSeconds"), 0);
            summary.insert(QStringLiteral("sessionCount"), 0);
            summary.insert(QStringLiteral("completedCount"), 0);
            summary.insert(QStringLiteral("stoppedEarlyCount"), 0);
            summary.insert(QStringLiteral("lastFocusedLabel"), QString());
            summary.insert(QStringLiteral("recentSessions"), QVariantList());
            return summary;
        }

        int totalSeconds = 0;
        int sessionCount = 0;
        int completedCount = 0;
        int stoppedEarlyCount = 0;
        QDateTime lastFocusedAt;
        QVariantList recentSessions;

        const QDate today = QDate::currentDate();
        const Task* liveTask = (taskId > 0) ? m_taskListModel.findTaskById(taskId) : nullptr;
        summary.insert(QStringLiteral("estimatedMinutes"), liveTask ? liveTask->estimatedMinutes : 0);

        for (const auto& session : m_focusSessions)
        {
            if (session.taskId != taskId) continue;

            totalSeconds += std::max(0, session.elapsedSeconds);
            ++sessionCount;
            if (session.completed) ++completedCount;
            else ++stoppedEarlyCount;

            const QDateTime ts = session.startedAt.isValid() ? session.startedAt : session.endedAt;
            if (!lastFocusedAt.isValid() || (ts.isValid() && ts > lastFocusedAt))
            {
                lastFocusedAt = ts;
            }

            if (recentSessions.size() < 6)
            {
                const QDate d = ts.date();
                QString dateLabel;
                if (d == today) dateLabel = QStringLiteral("Today");
                else if (d == today.addDays(-1)) dateLabel = QStringLiteral("Yesterday");
                else dateLabel = d.toString(QStringLiteral("MMM d"));

                const QString startStr = session.startedAt.isValid()
                    ? session.startedAt.toString(QStringLiteral("HH:mm"))
                    : QString();
                const QString endStr = session.endedAt.isValid()
                    ? session.endedAt.toString(QStringLiteral("HH:mm"))
                    : QString();
                const QString timeLabel = (!startStr.isEmpty() && !endStr.isEmpty() && startStr != endStr)
                    ? QStringLiteral("%1 – %2").arg(startStr, endStr)
                    : startStr;

                QVariantMap row;
                row.insert(QStringLiteral("sessionId"), session.sessionId);
                row.insert(QStringLiteral("dateLabel"), dateLabel);
                row.insert(QStringLiteral("timeLabel"), timeLabel);
                row.insert(QStringLiteral("elapsedSeconds"), session.elapsedSeconds);
                row.insert(QStringLiteral("plannedSeconds"), session.plannedSeconds);
                row.insert(QStringLiteral("completed"), session.completed);
                recentSessions.append(row);
            }
        }

        QString lastLabel;
        if (lastFocusedAt.isValid())
        {
            const QDate d = lastFocusedAt.date();
            if (d == today) lastLabel = QStringLiteral("Today · ") + lastFocusedAt.toString(QStringLiteral("HH:mm"));
            else if (d == today.addDays(-1)) lastLabel = QStringLiteral("Yesterday · ") + lastFocusedAt.toString(QStringLiteral("HH:mm"));
            else lastLabel = lastFocusedAt.toString(QStringLiteral("MMM d · HH:mm"));
        }

        summary.insert(QStringLiteral("totalSeconds"), totalSeconds);
        summary.insert(QStringLiteral("sessionCount"), sessionCount);
        summary.insert(QStringLiteral("completedCount"), completedCount);
        summary.insert(QStringLiteral("stoppedEarlyCount"), stoppedEarlyCount);
        summary.insert(QStringLiteral("lastFocusedLabel"), lastLabel);
        summary.insert(QStringLiteral("recentSessions"), recentSessions);
        return summary;
    }

    QVariantMap TaskManager::getFocusAnalytics(const int rangeMode, const int filterTaskId) const
    {
        const QDate today = QDate::currentDate();
        QDate rangeStart;
        if (rangeMode == 0) rangeStart = today;
        else if (rangeMode == 1) rangeStart = today.addDays(-6);
        else if (rangeMode == 2) rangeStart = today.addDays(-29);

        // Build lookup map for live projects
        QHash<int, std::pair<QString, QString>> projectInfoById;
        for (const auto& proj : m_projectListModel.projects())
        {
            projectInfoById.insert(proj.projectId, {proj.name, proj.colorHex});
        }

        // Global streak + today stats (respecting filterTaskId if active, independent of rangeMode)
        QSet<QDate> allActiveDates;
        int todaySeconds = 0;
        int todaySessions = 0;

        // Range-filtered accumulators
        int totalSeconds = 0;
        int sessionCount = 0;
        int completedCount = 0;
        int stoppedEarlyCount = 0;
        QSet<QDate> rangeActiveDates;

        struct TaskAgg
        {
            int taskId{0};
            QString title;
            QString colorHex;
            QString projectName;
            QString projectColor;
            QString categoryTag;
            int totalSeconds{0};
            int sessionCount{0};
            int completedCount{0};
            int estimatedMinutes{0};
            bool isCompleted{false};
            bool exists{false};
        };
        QHash<QString, TaskAgg> taskAggs;

        struct GroupAgg
        {
            int id{0};
            QString name;
            QString colorHex;
            int totalSeconds{0};
            int sessionCount{0};
        };
        QHash<int, GroupAgg> projectAggs;
        QHash<QString, GroupAgg> categoryAggs;

        // Trend buckets: date -> {seconds, sessions}, plus 24 hourly buckets for Today
        QHash<QDate, std::pair<int, int>> dailyBuckets;
        std::array<int, 24> hourlySeconds{};
        std::array<int, 24> hourlySessions{};
        QVariantList sessionsList;

        for (const auto& session : m_focusSessions)
        {
            if (filterTaskId > 0 && session.taskId != filterTaskId) continue;

            const QDateTime ts = session.startedAt.isValid() ? session.startedAt : session.endedAt;
            const QDate sessionDate = ts.isValid() ? ts.date() : today;
            const int secs = std::max(0, session.elapsedSeconds);

            allActiveDates.insert(sessionDate);
            if (sessionDate == today)
            {
                todaySeconds += secs;
                ++todaySessions;
            }

            if (rangeStart.isValid() && sessionDate < rangeStart) continue;
            if (rangeMode == 0 && sessionDate > today) continue;

            totalSeconds += secs;
            ++sessionCount;
            if (session.completed) ++completedCount;
            else ++stoppedEarlyCount;
            rangeActiveDates.insert(sessionDate);

            if (rangeMode == 0)
            {
                // Distribute today's session seconds accurately across the exact hour(s) worked
                const QTime startTime = ts.isValid() ? ts.time() : QTime(0, 0);
                int startSec = startTime.hour() * 3600 + startTime.minute() * 60 + startTime.second();
                // For legacy backfilled sessions (startedAt == endedAt) or late sessions, anchor inside [0, 86400]
                if (startSec + secs > 86400)
                {
                    startSec = std::max(0, 86400 - secs);
                }
                int cursorSec = startSec;
                int remaining = secs;
                while (remaining > 0 && cursorSec < 86400)
                {
                    const int h = cursorSec / 3600;
                    const int nextHourBoundary = (h + 1) * 3600;
                    const int chunk = std::min(remaining, nextHourBoundary - cursorSec);
                    hourlySeconds[static_cast<size_t>(h)] += chunk;
                    hourlySessions[static_cast<size_t>(h)] += 1;
                    cursorSec += chunk;
                    remaining -= chunk;
                }
            }
            else
            {
                auto& [bSecs, bCount] = dailyBuckets[sessionDate];
                bSecs += secs;
                bCount += 1;
            }

            const Task* liveTask = (session.taskId > 0) ? m_taskListModel.findTaskById(session.taskId) : nullptr;
            const QString resolvedTitle = liveTask
                ? liveTask->title
                : (session.taskTitle.trimmed().isEmpty() ? QStringLiteral("Free Focus") : session.taskTitle);
            const int resolvedProjectId = liveTask ? liveTask->projectId : session.projectId;
            const QString resolvedCategory = liveTask
                ? (liveTask->categoryTag.trimmed().isEmpty() ? QStringLiteral("General") : liveTask->categoryTag)
                : (session.categoryTag.trimmed().isEmpty() ? QStringLiteral("General") : session.categoryTag);

            const auto projIt = projectInfoById.constFind(resolvedProjectId);
            const QString projName = (projIt != projectInfoById.cend()) ? projIt->first : QString();
            const QString projColor = (projIt != projectInfoById.cend()) ? projIt->second : QStringLiteral("#5C6B73");
            const QString catColor = categoryColorHex(resolvedCategory);

            static constexpr std::array<const char*, 8> kFallbackTaskPalette = {
                "#2E8B82", // Beacon Teal
                "#D96B52", // Terracotta
                "#3E6B89", // Denim Blue
                "#704264", // Plum
                "#D49B42", // Ochre Gold
                "#6B8E23", // Olive Sage
                "#9B4D63", // Berry Rose
                "#4E6E58"  // Pine Green
            };

            QString resolvedColor;
            if (liveTask && !liveTask->colorHex.trimmed().isEmpty())
            {
                resolvedColor = liveTask->colorHex;
            }
            else if (projIt != projectInfoById.cend() && !projColor.isEmpty())
            {
                resolvedColor = projColor;
            }
            else if (resolvedCategory.compare(QLatin1StringView("General"), Qt::CaseInsensitive) != 0)
            {
                resolvedColor = catColor;
            }
            else
            {
                const size_t hashKey = (session.taskId > 0)
                    ? static_cast<size_t>(session.taskId)
                    : qHash(resolvedTitle.toLower());
                resolvedColor = QString::fromLatin1(kFallbackTaskPalette[hashKey % kFallbackTaskPalette.size()]);
            }

            // Task aggregation
            const QString taskKey = (session.taskId > 0)
                ? QStringLiteral("id:%1").arg(session.taskId)
                : QStringLiteral("snap:%1").arg(resolvedTitle.toLower());
            auto& tAgg = taskAggs[taskKey];
            if (tAgg.sessionCount == 0)
            {
                tAgg.taskId = session.taskId;
                tAgg.title = resolvedTitle;
                tAgg.colorHex = resolvedColor;
                tAgg.projectName = projName;
                tAgg.projectColor = projColor;
                tAgg.categoryTag = resolvedCategory;
                tAgg.estimatedMinutes = liveTask ? liveTask->estimatedMinutes : 0;
                tAgg.isCompleted = liveTask ? liveTask->isCompleted : false;
                tAgg.exists = (liveTask != nullptr);
            }
            tAgg.totalSeconds += secs;
            tAgg.sessionCount += 1;
            if (session.completed) tAgg.completedCount += 1;

            // Project aggregation
            auto& pAgg = projectAggs[resolvedProjectId];
            if (pAgg.sessionCount == 0)
            {
                pAgg.id = resolvedProjectId;
                pAgg.name = projName.isEmpty() ? QStringLiteral("No Project") : projName;
                pAgg.colorHex = projName.isEmpty() ? QStringLiteral("#5C6B73") : projColor;
            }
            pAgg.totalSeconds += secs;
            pAgg.sessionCount += 1;

            // Category aggregation
            auto& cAgg = categoryAggs[resolvedCategory.toLower()];
            if (cAgg.sessionCount == 0)
            {
                cAgg.name = resolvedCategory;
                cAgg.colorHex = catColor;
            }
            cAgg.totalSeconds += secs;
            cAgg.sessionCount += 1;

            // Recent session history rows (capped at 100)
            if (sessionsList.size() < 100)
            {
                QString dateLabel;
                if (sessionDate == today) dateLabel = QStringLiteral("Today");
                else if (sessionDate == today.addDays(-1)) dateLabel = QStringLiteral("Yesterday");
                else dateLabel = sessionDate.toString(QStringLiteral("MMM d, yyyy"));

                const QString startStr = session.startedAt.isValid()
                    ? session.startedAt.toString(QStringLiteral("HH:mm"))
                    : QString();
                const QString endStr = session.endedAt.isValid()
                    ? session.endedAt.toString(QStringLiteral("HH:mm"))
                    : QString();
                const QString timeLabel = (!startStr.isEmpty() && !endStr.isEmpty() && startStr != endStr)
                    ? QStringLiteral("%1 – %2").arg(startStr, endStr)
                    : startStr;

                QVariantMap row;
                row.insert(QStringLiteral("sessionId"), session.sessionId);
                row.insert(QStringLiteral("taskId"), session.taskId);
                row.insert(QStringLiteral("taskTitle"), resolvedTitle);
                row.insert(QStringLiteral("colorHex"), resolvedColor);
                row.insert(QStringLiteral("projectName"), projName);
                row.insert(QStringLiteral("categoryTag"), resolvedCategory);
                row.insert(QStringLiteral("dateLabel"), dateLabel);
                row.insert(QStringLiteral("timeLabel"), timeLabel);
                row.insert(QStringLiteral("elapsedSeconds"), secs);
                row.insert(QStringLiteral("plannedSeconds"), session.plannedSeconds);
                row.insert(QStringLiteral("completed"), session.completed);
                row.insert(QStringLiteral("taskExists"), liveTask != nullptr);
                sessionsList.append(row);
            }
        }

        // Compute current & longest focus streak (in days)
        int currentStreakDays = 0;
        {
            QDate cursor = allActiveDates.contains(today) ? today : today.addDays(-1);
            while (allActiveDates.contains(cursor))
            {
                ++currentStreakDays;
                cursor = cursor.addDays(-1);
            }
        }

        int longestStreakDays = 0;
        if (!allActiveDates.isEmpty())
        {
            std::vector<QDate> sortedDates(allActiveDates.cbegin(), allActiveDates.cend());
            std::ranges::sort(sortedDates);
            int run = 1;
            longestStreakDays = 1;
            for (size_t i = 1; i < sortedDates.size(); ++i)
            {
                if (sortedDates[i - 1].addDays(1) == sortedDates[i])
                {
                    ++run;
                    longestStreakDays = std::max(longestStreakDays, run);
                }
                else
                {
                    run = 1;
                }
            }
        }

        // Build Trend Bar Chart series
        struct TrendBar
        {
            QString label;
            QString fullLabel;
            int seconds{0};
            int sessions{0};
            bool isHighlight{false};
        };
        std::vector<TrendBar> trendBars;

        if (rangeMode == 0)
        {
            // Today: 24 hourly buckets (00:00..23:00) showing exact hours worked today
            const int currentHour = QTime::currentTime().hour();
            auto formatHourAmPm = [](const int hour24) -> QString {
                const int h = ((hour24 % 24) + 24) % 24;
                if (h == 0) return QStringLiteral("12 AM");
                if (h < 12) return QStringLiteral("%1 AM").arg(h);
                if (h == 12) return QStringLiteral("12 PM");
                return QStringLiteral("%1 PM").arg(h - 12);
            };
            trendBars.reserve(24);
            for (int h = 0; h < 24; ++h)
            {
                const QString axisLabel = (h % 3 == 0) ? formatHourAmPm(h) : QString();
                trendBars.push_back({
                    .label = axisLabel,
                    .fullLabel = QStringLiteral("%1 – %2").arg(formatHourAmPm(h), formatHourAmPm(h + 1)),
                    .seconds = hourlySeconds[static_cast<size_t>(h)],
                    .sessions = hourlySessions[static_cast<size_t>(h)],
                    .isHighlight = (h == currentHour)
                });
            }
        }
        else if (rangeMode == 1)
        {
            trendBars.reserve(7);
            for (int offset = 6; offset >= 0; --offset)
            {
                const QDate d = today.addDays(-offset);
                const auto [bSecs, bCount] = dailyBuckets.value(d);
                trendBars.push_back({
                    .label = d.toString(QStringLiteral("ddd")),
                    .fullLabel = d.toString(QStringLiteral("ddd, MMM d")),
                    .seconds = bSecs,
                    .sessions = bCount,
                    .isHighlight = (d == today)
                });
            }
        }
        else if (rangeMode == 2)
        {
            trendBars.reserve(30);
            for (int offset = 29; offset >= 0; --offset)
            {
                const QDate d = today.addDays(-offset);
                const auto [bSecs, bCount] = dailyBuckets.value(d);
                const bool showLabel = (offset == 0 || offset == 29 || offset % 5 == 0);
                trendBars.push_back({
                    .label = showLabel ? d.toString(QStringLiteral("d")) : QString(),
                    .fullLabel = d.toString(QStringLiteral("ddd, MMM d")),
                    .seconds = bSecs,
                    .sessions = bCount,
                    .isHighlight = (d == today)
                });
            }
        }
        else
        {
            // All Time: 12 rolling weekly buckets ending on the current week
            const QDate thisWeekMonday = today.addDays(-(today.dayOfWeek() - 1));
            trendBars.reserve(12);
            for (int w = 11; w >= 0; --w)
            {
                const QDate weekStart = thisWeekMonday.addDays(-w * 7);
                const QDate weekEnd = weekStart.addDays(6);
                int wSecs = 0;
                int wCount = 0;
                for (int d = 0; d < 7; ++d)
                {
                    const auto [bSecs, bCount] = dailyBuckets.value(weekStart.addDays(d));
                    wSecs += bSecs;
                    wCount += bCount;
                }
                trendBars.push_back({
                    .label = (w == 0) ? QStringLiteral("Now") : weekStart.toString(QStringLiteral("M/d")),
                    .fullLabel = QStringLiteral("%1 – %2")
                        .arg(weekStart.toString(QStringLiteral("MMM d")),
                             weekEnd.toString(QStringLiteral("MMM d"))),
                    .seconds = wSecs,
                    .sessions = wCount,
                    .isHighlight = (w == 0)
                });
            }
        }

        int maxTrendSeconds = 0;
        for (const auto& bar : trendBars)
        {
            maxTrendSeconds = std::max(maxTrendSeconds, bar.seconds);
        }

        QVariantList dailyTrendList;
        dailyTrendList.reserve(static_cast<qsizetype>(trendBars.size()));
        for (const auto& bar : trendBars)
        {
            QVariantMap item;
            item.insert(QStringLiteral("label"), bar.label);
            item.insert(QStringLiteral("fullLabel"), bar.fullLabel);
            item.insert(QStringLiteral("seconds"), bar.seconds);
            item.insert(QStringLiteral("minutes"), static_cast<int>(std::lround(bar.seconds / 60.0)));
            item.insert(QStringLiteral("sessions"), bar.sessions);
            item.insert(QStringLiteral("isHighlight"), bar.isHighlight);
            item.insert(QStringLiteral("ratio"),
                        maxTrendSeconds > 0 ? (static_cast<double>(bar.seconds) / static_cast<double>(maxTrendSeconds)) : 0.0);
            dailyTrendList.append(item);
        }

        // Sort & serialize Task breakdown
        std::vector<TaskAgg> sortedTasks(taskAggs.cbegin(), taskAggs.cend());
        std::ranges::sort(sortedTasks, [](const TaskAgg& a, const TaskAgg& b) {
            if (a.totalSeconds != b.totalSeconds) return a.totalSeconds > b.totalSeconds;
            return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
        });
        const int topTaskSeconds = sortedTasks.empty() ? 0 : sortedTasks.front().totalSeconds;

        QVariantList taskBreakdownList;
        taskBreakdownList.reserve(static_cast<qsizetype>(sortedTasks.size()));
        for (const auto& t : sortedTasks)
        {
            QVariantMap item;
            item.insert(QStringLiteral("taskId"), t.taskId);
            item.insert(QStringLiteral("title"), t.title);
            item.insert(QStringLiteral("colorHex"), t.colorHex);
            item.insert(QStringLiteral("projectName"), t.projectName);
            item.insert(QStringLiteral("projectColor"), t.projectColor);
            item.insert(QStringLiteral("categoryTag"), t.categoryTag);
            item.insert(QStringLiteral("totalSeconds"), t.totalSeconds);
            item.insert(QStringLiteral("sessionCount"), t.sessionCount);
            item.insert(QStringLiteral("completedCount"), t.completedCount);
            item.insert(QStringLiteral("estimatedMinutes"), t.estimatedMinutes);
            item.insert(QStringLiteral("isCompleted"), t.isCompleted);
            item.insert(QStringLiteral("exists"), t.exists);
            item.insert(QStringLiteral("shareRatio"),
                        totalSeconds > 0 ? (static_cast<double>(t.totalSeconds) / static_cast<double>(totalSeconds)) : 0.0);
            item.insert(QStringLiteral("maxRatio"),
                        topTaskSeconds > 0 ? (static_cast<double>(t.totalSeconds) / static_cast<double>(topTaskSeconds)) : 0.0);
            taskBreakdownList.append(item);
        }

        auto serializeGroups = [totalSeconds](const auto& map) -> QVariantList {
            std::vector<GroupAgg> list(map.cbegin(), map.cend());
            std::ranges::sort(list, [](const GroupAgg& a, const GroupAgg& b) {
                if (a.totalSeconds != b.totalSeconds) return a.totalSeconds > b.totalSeconds;
                return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
            });
            const int topSecs = list.empty() ? 0 : list.front().totalSeconds;
            QVariantList out;
            out.reserve(static_cast<qsizetype>(list.size()));
            for (const auto& g : list)
            {
                QVariantMap item;
                item.insert(QStringLiteral("id"), g.id);
                item.insert(QStringLiteral("name"), g.name);
                item.insert(QStringLiteral("colorHex"), g.colorHex);
                item.insert(QStringLiteral("totalSeconds"), g.totalSeconds);
                item.insert(QStringLiteral("sessionCount"), g.sessionCount);
                item.insert(QStringLiteral("shareRatio"),
                            totalSeconds > 0 ? (static_cast<double>(g.totalSeconds) / static_cast<double>(totalSeconds)) : 0.0);
                item.insert(QStringLiteral("maxRatio"),
                            topSecs > 0 ? (static_cast<double>(g.totalSeconds) / static_cast<double>(topSecs)) : 0.0);
                out.append(item);
            }
            return out;
        };

        QString filterTaskTitle;
        if (filterTaskId > 0)
        {
            if (const Task* filtered = m_taskListModel.findTaskById(filterTaskId))
            {
                filterTaskTitle = filtered->title;
            }
        }

        QVariantMap result;
        result.insert(QStringLiteral("totalSeconds"), totalSeconds);
        result.insert(QStringLiteral("sessionCount"), sessionCount);
        result.insert(QStringLiteral("completedCount"), completedCount);
        result.insert(QStringLiteral("stoppedEarlyCount"), stoppedEarlyCount);
        result.insert(QStringLiteral("completionRate"),
                      sessionCount > 0 ? static_cast<int>(std::lround((100.0 * completedCount) / sessionCount)) : 0);
        result.insert(QStringLiteral("avgSessionSeconds"), sessionCount > 0 ? (totalSeconds / sessionCount) : 0);
        result.insert(QStringLiteral("activeDays"), static_cast<int>(rangeActiveDates.size()));
        result.insert(QStringLiteral("currentStreakDays"), currentStreakDays);
        result.insert(QStringLiteral("longestStreakDays"), longestStreakDays);
        result.insert(QStringLiteral("todaySeconds"), todaySeconds);
        result.insert(QStringLiteral("todaySessions"), todaySessions);
        result.insert(QStringLiteral("maxTrendSeconds"), maxTrendSeconds);
        result.insert(QStringLiteral("filterTaskId"), filterTaskId);
        result.insert(QStringLiteral("filterTaskTitle"), filterTaskTitle);
        result.insert(QStringLiteral("dailyTrend"), dailyTrendList);
        result.insert(QStringLiteral("taskBreakdown"), taskBreakdownList);
        result.insert(QStringLiteral("projectBreakdown"), serializeGroups(projectAggs));
        result.insert(QStringLiteral("categoryBreakdown"), serializeGroups(categoryAggs));
        result.insert(QStringLiteral("sessions"), sessionsList);
        return result;
    }
}
