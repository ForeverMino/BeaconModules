#include "taskmanager.h"
#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QSettings>
#include <QUuid>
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
        loadCategories();
        loadCustomTabs();
    }

    TaskManager::~TaskManager()
    {
        m_debouncedSaver.flush();
    }

    void TaskManager::selectView(int viewMode)
    {
        if (viewMode < 0 || viewMode > static_cast<int>(TaskFilterProxyModel::ViewMode::Logbook)) return;
        const auto mode = static_cast<TaskFilterProxyModel::ViewMode>(viewMode);

        m_selectedCustomTabId.clear();
        m_taskProxyModel.setViewMode(mode);
        if (mode != TaskFilterProxyModel::ViewMode::Project) m_taskProxyModel.setProjectFilter(0);

        emit filterStateChanged();
    }

    void TaskManager::selectProject(int projectId)
    {
        if (projectId <= 0) return;

        m_selectedCustomTabId.clear();
        m_taskProxyModel.setProjectFilter(projectId);
        m_taskProxyModel.setViewMode(TaskFilterProxyModel::ViewMode::Project);

        emit filterStateChanged();
    }

    bool TaskManager::selectCustomTab(const QString &tabId)
    {
        for (const auto& tab : m_customTabs)
        {
            if (tab.tabId == tabId)
            {
                m_selectedCustomTabId = tab.tabId;
                m_taskProxyModel.setProjectFilter(0);
                m_taskProxyModel.setCustomTabCriteria(tab.priorityFilter, tab.categoryFilter,
                                                      tab.projectId, tab.overdueOnly);
                m_taskProxyModel.setViewMode(TaskFilterProxyModel::ViewMode::Custom);
                emit filterStateChanged();
                return true;
            }
        }
        return false;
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

        if (m_taskProxyModel.viewMode() == TaskFilterProxyModel::ViewMode::Custom && !m_selectedCustomTabId.isEmpty())
        {
            for (const auto& tab : m_customTabs)
            {
                if (tab.tabId == m_selectedCustomTabId)
                {
                    if (tab.priorityFilter >= 0 && priority == 1)
                    {
                        newTask.priority = priorityFromInt(tab.priorityFilter);
                    }
                    if (!tab.categoryFilter.isEmpty() && newTask.categoryTag == QStringLiteral("General"))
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

        newTask.createdAt = newTask.updatedAt = QDateTime::currentDateTime();
        int maxSortOrder = -1;
        for (const auto& existingTask : m_taskListModel.tasks())
        {
            if (existingTask.sortOrder > maxSortOrder)
            {
                maxSortOrder = existingTask.sortOrder;
            }
        }
        newTask.sortOrder = maxSortOrder + 1;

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
            const bool saved = m_taskRepository.updateTask(*task);
            if (!m_customTabs.empty()) emit customTabsChanged();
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

        if (const auto task = m_taskListModel.getTaskById(taskId))
        {
            m_debouncedSaver.remove(taskId);
            const bool saved = m_taskRepository.updateTask(*task);
            if (!m_customTabs.empty()) emit customTabsChanged();
            return saved;
        }

        return false;
    }

    bool TaskManager::updateTaskColor(int taskId, const QString &colorHex)
    {
        if (taskId <= 0) return false;

        if (!m_taskListModel.updateTaskColor(taskId, colorHex)) return false;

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

        // Batch-update sortOrder atomically so the proxy re-sorts once (zero mid-loop twitch!)
        m_taskProxyModel.setDynamicSortFilter(false);
        for (size_t i = 0; i < orderedIds.size(); ++i)
        {
            const int tid = orderedIds[i];
            const int newOrder = existingSlots[i];
            if (const auto existing = m_taskListModel.getTaskById(tid);
                existing && existing->sortOrder != newOrder)
            {
                m_taskListModel.updateTaskSortOrder(tid, newOrder);
                if (const auto updated = m_taskListModel.getTaskById(tid))
                {
                    m_debouncedSaver.remove(tid);
                    m_taskRepository.updateTask(*updated);
                }
            }
        }
        m_taskProxyModel.setDynamicSortFilter(true);
        m_taskProxyModel.invalidate();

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

    bool TaskManager::isDefaultCategory(const QString &category) const
    {
        const QString trimmed = category.trimmed();
        for (const QString& def : defaultCategories())
        {
            if (def.compare(trimmed, Qt::CaseInsensitive) == 0)
            {
                return true;
            }
        }
        return false;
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

        for (qsizetype i = 0; i < m_availableCategories.size(); ++i)
        {
            if (m_availableCategories[i].compare(trimmed, Qt::CaseInsensitive) == 0)
            {
                m_availableCategories.removeAt(i);
                m_categoryColors.remove(trimmed.toLower());
                saveCustomCategories();

                if (m_taskProxyModel.categoryFilter().compare(trimmed, Qt::CaseInsensitive) == 0)
                {
                    setCategoryFilter(QString());
                }

                emit categoriesChanged();
                return true;
            }
        }
        return false;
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

    bool TaskManager::taskMatchesCustomTab(const Task &task, const CustomTab &tab) const
    {
        if (task.isCompleted) return false;
        if (tab.priorityFilter >= 0 && static_cast<int>(task.priority) != tab.priorityFilter) return false;
        if (!tab.categoryFilter.isEmpty()
            && task.categoryTag.compare(tab.categoryFilter, Qt::CaseInsensitive) != 0) return false;
        if (tab.projectId > 0 && task.projectId != tab.projectId) return false;
        if (tab.overdueOnly && !task.isOverdue()) return false;
        return true;
    }

    QVariantList TaskManager::customTabs() const
    {
        QVariantList list;
        list.reserve(static_cast<qsizetype>(m_customTabs.size()));
        const auto& allTasks = m_taskListModel.tasks();

        for (const auto& tab : m_customTabs)
        {
            int count = 0;
            for (const auto& task : allTasks)
            {
                if (taskMatchesCustomTab(task, tab)) ++count;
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
        tab.categoryFilter = normCat;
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
                tab.categoryFilter = normCat;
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
        for (const auto& task : m_taskListModel.tasks())
        {
            if (taskMatchesCustomTab(task, probe)) ++count;
        }
        return count;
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
            tab.priorityFilter = settings.value(QStringLiteral("priorityFilter"), -1).toInt();
            tab.categoryFilter = settings.value(QStringLiteral("categoryFilter")).toString().trimmed();
            tab.projectId = settings.value(QStringLiteral("projectId"), 0).toInt();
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
        emit customTabsChanged();
    }

    void TaskManager::saveCustomTabs() const
    {
        QSettings settings;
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
        if (!m_customTabs.empty())
        {
            emit customTabsChanged();
        }
    }
}
