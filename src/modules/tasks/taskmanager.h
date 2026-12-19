#ifndef BEACONMODULES_TASKMANAGER_H
#define BEACONMODULES_TASKMANAGER_H

#include <QHash>
#include <QObject>
#include <qqmlintegration.h>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <vector>
#include "debouncedsaver.h"
#include "projectlistmodel.h"
#include "subtasklistmodel.h"
#include "taskfilterproxymodel.h"
#include "tasklistmodel.h"
#include "taskrepository.h"

namespace Beacon::Tasks
{
    class TaskManager : public QObject
    {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON

        Q_PROPERTY(Beacon::Tasks::TaskFilterProxyModel* taskProxyModel READ getTaskProxyModel CONSTANT)
        Q_PROPERTY(Beacon::Tasks::ProjectListModel* projectListModel READ getProjectListModel CONSTANT)
        Q_PROPERTY(Beacon::Tasks::SubtaskListModel* subtaskListModel READ getSubtaskListModel CONSTANT)

        Q_PROPERTY(int currentView READ currentView NOTIFY filterStateChanged)
        Q_PROPERTY(int selectedProjectId READ selectedProjectId NOTIFY filterStateChanged)
        Q_PROPERTY(QString selectedCustomTabId READ selectedCustomTabId NOTIFY filterStateChanged)
        Q_PROPERTY(int priorityFilter READ priorityFilter NOTIFY filterStateChanged)
        Q_PROPERTY(QString categoryFilter READ categoryFilter NOTIFY filterStateChanged)
        Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY filterStateChanged)
        Q_PROPERTY(int selectedTaskId READ selectedTaskId NOTIFY selectedTaskChanged)

        Q_PROPERTY(int inboxCount READ inboxCount NOTIFY countsChanged)
        Q_PROPERTY(int todayCount READ todayCount NOTIFY countsChanged)
        Q_PROPERTY(int upcomingCount READ upcomingCount NOTIFY countsChanged)
        Q_PROPERTY(int logbookCount READ logbookCount NOTIFY countsChanged)
        Q_PROPERTY(int overdueCount READ overdueCount NOTIFY countsChanged)
        Q_PROPERTY(QStringList availableCategories READ availableCategories NOTIFY categoriesChanged)
        Q_PROPERTY(QVariantList customTabs READ customTabs NOTIFY customTabsChanged)

    public:
        explicit TaskManager(QObject* parent = nullptr);
        ~TaskManager() override;

        Q_INVOKABLE void selectView(int viewMode);
        Q_INVOKABLE void selectProject(int projectId);
        Q_INVOKABLE bool selectCustomTab(const QString& tabId);
        Q_INVOKABLE void setPriorityFilter(int priority);
        Q_INVOKABLE void setCategoryFilter(const QString& category);
        Q_INVOKABLE void setSearchQuery(const QString& query);
        Q_INVOKABLE void clearFilters();
        Q_INVOKABLE void selectTask(int taskId);
        
        int currentView() const { return static_cast<int>(m_taskProxyModel.viewMode()); }
        int selectedProjectId() const { return m_taskProxyModel.projectFilter(); }
        QString selectedCustomTabId() const { return m_selectedCustomTabId; }
        int priorityFilter() const { return m_taskProxyModel.priorityFilter(); }
        QString categoryFilter() const { return m_taskProxyModel.categoryFilter(); }
        QString searchQuery() const { return m_taskProxyModel.searchQuery(); }
        int selectedTaskId() const { return m_selectedTaskId; }

        int inboxCount() const { return m_inboxCount; }
        int todayCount() const { return m_todayCount; }
        int upcomingCount() const { return m_upcomingCount; }
        int logbookCount() const { return m_logbookCount; }
        int overdueCount() const { return m_overdueCount; }
        QStringList availableCategories() const { return m_availableCategories; }
        QVariantList customTabs() const;

        TaskFilterProxyModel* getTaskProxyModel() {return &m_taskProxyModel;}
        ProjectListModel* getProjectListModel() {return &m_projectListModel;}
        SubtaskListModel* getSubtaskListModel() {return &m_subtaskListModel;}

        Q_INVOKABLE int createTask(const QString& title, int projectId = 0, const QString& scheduledDateIso = {},
            const QString& dueDateIso = {}, int priority = 1, const QString& categoryTag = QStringLiteral("General"));

        Q_INVOKABLE bool updateTaskTitle(int taskId, const QString& title);
        Q_INVOKABLE bool updateTaskDescription(int taskId, const QString& description);
        Q_INVOKABLE bool updateTaskPriority(int taskId, int priority);
        Q_INVOKABLE bool updateTaskCategory(int taskId, const QString& categoryTag);
        Q_INVOKABLE bool updateTaskColor(int taskId, const QString& colorHex);
        Q_INVOKABLE bool updateTaskProject(int taskId, int projectId);
        Q_INVOKABLE bool updateTaskScheduledDate(int taskId, const QString& isoDate);
        Q_INVOKABLE bool updateTaskDueDate(int taskId, const QString& isoDate);
        Q_INVOKABLE bool toggleTaskCompleted(int taskId);
        Q_INVOKABLE bool deleteTask(int taskId);
        Q_INVOKABLE bool clearLogbook();
        Q_INVOKABLE bool reorderVisibleTask(int fromRow, int toRow);

        Q_INVOKABLE QVariantMap getTaskDetails(int taskId) const;

        Q_INVOKABLE int createProject(const QString& name, const QString& colorHex = QStringLiteral("#2E8B82"));
        Q_INVOKABLE bool updateProject(int projectId, const QString& name, const QString& colorHex);
        Q_INVOKABLE bool deleteProject(int projectId);

        Q_INVOKABLE int createSubtask(int taskId, const QString& title);
        Q_INVOKABLE bool toggleSubtask(int subtaskId);
        Q_INVOKABLE bool updateSubtaskTitle(int subtaskId, const QString& title);
        Q_INVOKABLE bool deleteSubtask(int subtaskId);

        Q_INVOKABLE bool addCustomCategory(const QString& category, const QString& colorHex = {});
        Q_INVOKABLE bool removeCustomCategory(const QString& category);
        Q_INVOKABLE bool isDefaultCategory(const QString& category) const;
        Q_INVOKABLE QString categoryColorHex(const QString& category) const;

        Q_INVOKABLE QString createCustomTab(const QString& name, const QString& iconName,
                                            const QString& colorHex, int priorityFilter = -1,
                                            const QString& categoryFilter = {}, int projectId = 0,
                                            bool overdueOnly = false);
        Q_INVOKABLE bool updateCustomTab(const QString& tabId, const QString& name,
                                         const QString& iconName, const QString& colorHex,
                                         int priorityFilter = -1, const QString& categoryFilter = {},
                                         int projectId = 0, bool overdueOnly = false);
        Q_INVOKABLE bool deleteCustomTab(const QString& tabId);
        Q_INVOKABLE int countTasksMatchingSmartView(int priorityFilter, const QString& categoryFilter,
                                                    int projectId, bool overdueOnly) const;


    private:
        TaskRepository m_taskRepository;
        TaskListModel m_taskListModel;
        TaskFilterProxyModel m_taskProxyModel;
        ProjectListModel m_projectListModel;
        SubtaskListModel m_subtaskListModel;
        Beacon::DebouncedSaver m_debouncedSaver;

        int m_selectedTaskId{0};
        int m_inboxCount{0};
        int m_todayCount{0};
        int m_upcomingCount{0};
        int m_logbookCount{0};
        int m_overdueCount{0};
        QStringList m_availableCategories;
        QHash<QString, QString> m_categoryColors;
        std::vector<CustomTab> m_customTabs;
        QString m_selectedCustomTabId;

        void recomputeCounts();
        void loadCategories();
        void saveCustomCategories() const;
        void loadCustomTabs();
        void saveCustomTabs() const;
        bool taskMatchesCustomTab(const Task& task, const CustomTab& tab) const;


        signals:
            void filterStateChanged();
            void selectedTaskChanged();
            void countsChanged();
            void categoriesChanged();
            void customTabsChanged();
    };
}

#endif //BEACONMODULES_TASKMANAGER_H
