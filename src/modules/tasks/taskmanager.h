#ifndef BEACONMODULES_TASKMANAGER_H
#define BEACONMODULES_TASKMANAGER_H

#include <QObject>
#include <qqmlintegration.h>
#include <QString>
#include <QVariantMap>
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
        Q_PROPERTY(int priorityFilter READ priorityFilter NOTIFY filterStateChanged)
        Q_PROPERTY(QString categoryFilter READ categoryFilter NOTIFY filterStateChanged)
        Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY filterStateChanged)
        Q_PROPERTY(int selectedTaskId READ selectedTaskId NOTIFY selectedTaskChanged)

        Q_PROPERTY(int inboxCount READ inboxCount NOTIFY countsChanged)
        Q_PROPERTY(int todayCount READ todayCount NOTIFY countsChanged)
        Q_PROPERTY(int upcomingCount READ upcomingCount NOTIFY countsChanged)
        Q_PROPERTY(int logbookCount READ logbookCount NOTIFY countsChanged)
        Q_PROPERTY(int overdueCount READ overdueCount NOTIFY countsChanged)

    public:
        explicit TaskManager(QObject* parent = nullptr);
        ~TaskManager() override;

        Q_INVOKABLE void selectView(int viewMode);
        Q_INVOKABLE void selectProject(int projectId);
        Q_INVOKABLE void setPriorityFilter(int priority);
        Q_INVOKABLE void setCategoryFilter(const QString& category);
        Q_INVOKABLE void setSearchQuery(const QString& query);
        Q_INVOKABLE void clearFilters();
        Q_INVOKABLE void selectTask(int taskId);
        
        int currentView() const { return static_cast<int>(m_taskProxyModel.viewMode()); }
        int selectedProjectId() const { return m_taskProxyModel.projectFilter(); }
        int priorityFilter() const { return m_taskProxyModel.priorityFilter(); }
        QString categoryFilter() const { return m_taskProxyModel.categoryFilter(); }
        QString searchQuery() const { return m_taskProxyModel.searchQuery(); }
        int selectedTaskId() const { return m_selectedTaskId; }

        int inboxCount() const { return m_inboxCount; }
        int todayCount() const { return m_todayCount; }
        int upcomingCount() const { return m_upcomingCount; }
        int logbookCount() const { return m_logbookCount; }
        int overdueCount() const { return m_overdueCount; }

        TaskFilterProxyModel* getTaskProxyModel() {return &m_taskProxyModel;}
        ProjectListModel* getProjectListModel() {return &m_projectListModel;}
        SubtaskListModel* getSubtaskListModel() {return &m_subtaskListModel;}

        Q_INVOKABLE int createTask(const QString& title, int projectId = 0, const QString& scheduledDateIso = {},
            const QString& dueDateIso = {}, int priority = 1, const QString& categoryTag = QStringLiteral("General"));

        Q_INVOKABLE bool updateTaskTitle(int taskId, const QString& title);
        Q_INVOKABLE bool updateTaskDescription(int taskId, const QString& description);
        Q_INVOKABLE bool updateTaskPriority(int taskId, int priority);
        Q_INVOKABLE bool updateTaskCategory(int taskId, const QString& categoryTag);
        Q_INVOKABLE bool updateTaskProject(int taskId, int projectId);
        Q_INVOKABLE bool updateTaskScheduledDate(int taskId, const QString& isoDate);
        Q_INVOKABLE bool updateTaskDueDate(int taskId, const QString& isoDate);
        Q_INVOKABLE bool toggleTaskCompleted(int taskId);
        Q_INVOKABLE bool deleteTask(int taskId);
        Q_INVOKABLE bool clearLogbook();

        Q_INVOKABLE QVariantMap getTaskDetails(int taskId) const;

        Q_INVOKABLE int createProject(const QString& name, const QString& colorHex = QStringLiteral("#2E8B82"));
        Q_INVOKABLE bool updateProject(int projectId, const QString& name, const QString& colorHex);
        Q_INVOKABLE bool deleteProject(int projectId);

        Q_INVOKABLE int createSubtask(int taskId, const QString& title);
        Q_INVOKABLE bool toggleSubtask(int subtaskId);
        Q_INVOKABLE bool updateSubtaskTitle(int subtaskId, const QString& title);
        Q_INVOKABLE bool deleteSubtask(int subtaskId);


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

        void recomputeCounts();


        signals:
            void filterStateChanged();
            void selectedTaskChanged();
            void countsChanged();
    };
}

#endif //BEACONMODULES_TASKMANAGER_H
