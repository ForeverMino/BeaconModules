#ifndef BEACONMODULES_TASKMANAGER_H
#define BEACONMODULES_TASKMANAGER_H

#include <QDate>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <cstdint>
#include <optional>
#include <qqmlintegration.h>
#include <vector>

#include "debouncedsaver.h"
#include "projectlistmodel.h"
#include "subtasklistmodel.h"
#include "taskfilterproxymodel.h"
#include "tasklistmodel.h"

namespace Beacon::Tasks
{
    // QML singleton coordinating tasks, projects, subtasks, smart views, undo, and Pomodoro focus sessions.
    class TaskManager : public QObject
    {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON

        // Models
        Q_PROPERTY(Beacon::Tasks::TaskFilterProxyModel* taskProxyModel READ getTaskProxyModel CONSTANT)
        Q_PROPERTY(Beacon::Tasks::ChildTaskProxyModel* childTaskProxyModel READ getChildTaskProxyModel CONSTANT)
        Q_PROPERTY(Beacon::Tasks::ProjectListModel* projectListModel READ getProjectListModel CONSTANT)
        Q_PROPERTY(Beacon::Tasks::SubtaskListModel* subtaskListModel READ getSubtaskListModel CONSTANT)

        // Navigation & Filtering
        Q_PROPERTY(int currentView READ currentView NOTIFY filterStateChanged)
        Q_PROPERTY(int selectedProjectId READ selectedProjectId NOTIFY filterStateChanged)
        Q_PROPERTY(QString selectedCustomTabId READ selectedCustomTabId NOTIFY filterStateChanged)
        Q_PROPERTY(int priorityFilter READ priorityFilter NOTIFY filterStateChanged)
        Q_PROPERTY(QString categoryFilter READ categoryFilter NOTIFY filterStateChanged)
        Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY filterStateChanged)
        Q_PROPERTY(int selectedTaskId READ selectedTaskId NOTIFY selectedTaskChanged)
        Q_PROPERTY(int expandedTaskId READ expandedTaskId NOTIFY selectedTaskChanged)

        // Live Counts, Tags & Smart Views
        Q_PROPERTY(int inboxCount READ inboxCount NOTIFY countsChanged)
        Q_PROPERTY(int todayCount READ todayCount NOTIFY countsChanged)
        Q_PROPERTY(int upcomingCount READ upcomingCount NOTIFY countsChanged)
        Q_PROPERTY(int logbookCount READ logbookCount NOTIFY countsChanged)
        Q_PROPERTY(int overdueCount READ overdueCount NOTIFY countsChanged)
        Q_PROPERTY(QStringList availableCategories READ availableCategories NOTIFY categoriesChanged)
        Q_PROPERTY(QVariantList customTabs READ customTabs NOTIFY customTabsChanged)

        // Undo Toast
        Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoStateChanged)
        Q_PROPERTY(QString undoMessage READ undoMessage NOTIFY undoStateChanged)

        // Focus / Pomodoro Timer
        Q_PROPERTY(int focusTaskId READ focusTaskId NOTIFY focusTimerChanged)
        Q_PROPERTY(QString focusTaskTitle READ focusTaskTitle NOTIFY focusTimerChanged)
        Q_PROPERTY(int focusTotalSeconds READ focusTotalSeconds NOTIFY focusTimerChanged)
        Q_PROPERTY(int focusRemainingSeconds READ focusRemainingSeconds NOTIFY focusTimerChanged)
        Q_PROPERTY(bool focusRunning READ focusRunning NOTIFY focusTimerChanged)
        Q_PROPERTY(QString focusTimeDisplay READ focusTimeDisplay NOTIFY focusTimerChanged)

        // Focus Analytics
        Q_PROPERTY(int analyticsRevision READ analyticsRevision NOTIFY focusAnalyticsChanged)
        Q_PROPERTY(int todayFocusedSeconds READ todayFocusedSeconds NOTIFY focusAnalyticsChanged)

    public:
        explicit TaskManager(QObject* parent = nullptr);
        ~TaskManager() override;

        // Model Accessors
        TaskFilterProxyModel* getTaskProxyModel() { return &m_taskProxyModel; }
        ChildTaskProxyModel* getChildTaskProxyModel() { return &m_childTaskProxyModel; }
        ProjectListModel* getProjectListModel() { return &m_projectListModel; }
        SubtaskListModel* getSubtaskListModel() { return &m_subtaskListModel; }

        // Navigation & Filter Getters
        int currentView() const { return static_cast<int>(m_taskProxyModel.viewMode()); }
        int selectedProjectId() const { return m_taskProxyModel.projectFilter(); }
        QString selectedCustomTabId() const { return m_selectedCustomTabId; }
        int priorityFilter() const { return m_taskProxyModel.priorityFilter(); }
        QString categoryFilter() const { return m_taskProxyModel.categoryFilter(); }
        QString searchQuery() const { return m_taskProxyModel.searchQuery(); }
        int selectedTaskId() const { return m_selectedTaskId; }
        int expandedTaskId() const { return m_expandedTaskId; }

        // Counts, Tags & Smart Views Getters
        int inboxCount() const { return m_inboxCount; }
        int todayCount() const { return m_todayCount; }
        int upcomingCount() const { return m_upcomingCount; }
        int logbookCount() const { return m_logbookCount; }
        int overdueCount() const { return m_overdueCount; }
        QStringList availableCategories() const { return m_availableCategories; }
        QVariantList customTabs() const;

        // Undo Getters
        bool canUndo() const { return m_undoSnapshot.has_value(); }
        QString undoMessage() const { return m_undoSnapshot ? m_undoSnapshot->message : QString(); }

        // Focus Timer Getters
        int focusTaskId() const { return m_focusTaskId; }
        QString focusTaskTitle() const;
        int focusTotalSeconds() const { return m_focusTotalSeconds; }
        int focusRemainingSeconds() const { return m_focusRemainingSeconds; }
        bool focusRunning() const { return m_focusRunning; }
        QString focusTimeDisplay() const;

        // Focus Analytics Getters
        int analyticsRevision() const { return m_analyticsRevision; }
        int todayFocusedSeconds() const { return m_todayFocusedSeconds; }

        // Navigation & Filtering
        Q_INVOKABLE void selectView(int viewMode);
        Q_INVOKABLE void selectProject(int projectId);
        Q_INVOKABLE bool selectCustomTab(const QString& tabId);
        Q_INVOKABLE void setPriorityFilter(int priority);
        Q_INVOKABLE void setCategoryFilter(const QString& category);
        Q_INVOKABLE void setSearchQuery(const QString& query);
        Q_INVOKABLE void clearFilters();
        Q_INVOKABLE void selectTask(int taskId);

        // Tasks CRUD & Quick-Add
        Q_INVOKABLE QVariantMap previewQuickAdd(const QString& rawInput) const;
        Q_INVOKABLE int createTaskFromQuickAdd(const QString& rawInput);
        Q_INVOKABLE int createTask(const QString& title, int projectId = 0,
                                   const QString& scheduledDateIso = {},
                                   const QString& dueDateIso = {}, int priority = 1,
                                   const QString& categoryTag = QStringLiteral("General"));
        Q_INVOKABLE bool updateTaskTitle(int taskId, const QString& title);
        Q_INVOKABLE bool updateTaskDescription(int taskId, const QString& description);
        Q_INVOKABLE bool updateTaskPriority(int taskId, int priority);
        Q_INVOKABLE bool updateTaskCategory(int taskId, const QString& categoryTag);
        Q_INVOKABLE bool updateTaskColor(int taskId, const QString& colorHex);
        Q_INVOKABLE bool updateTaskProject(int taskId, int projectId);
        Q_INVOKABLE bool updateTaskScheduledDate(int taskId, const QString& isoDate);
        Q_INVOKABLE bool updateTaskDueDate(int taskId, const QString& isoDate);
        Q_INVOKABLE bool updateTaskRecurrence(int taskId, int recurrenceRule);
        Q_INVOKABLE bool updateTaskEstimatedMinutes(int taskId, int minutes);
        Q_INVOKABLE bool updateTaskLinkedNote(int taskId, int noteId);
        Q_INVOKABLE bool addTaskLinkedNote(int taskId, int noteId);
        Q_INVOKABLE bool removeTaskLinkedNote(int taskId, int noteId);
        Q_INVOKABLE QVariantList getTasksLinkedToNote(int noteId) const;
        Q_INVOKABLE QVariantList getUnlinkedTasksForNote(int noteId) const;
        Q_INVOKABLE QVariantList searchTasksForMention(const QString& query, int maxResults = 6) const;
        Q_INVOKABLE QVariantList searchForQuickSwitcher(const QString& query, int maxResults = 24, int kindFilter = 0) const;
        Q_INVOKABLE int findTaskIdByTitle(const QString& title) const;
        Q_INVOKABLE int createTaskLinkedToNote(const QString& title, int noteId,
                                               const QString& scheduledDateIso = {},
                                               int priority = 1);
        Q_INVOKABLE void unlinkNoteFromAllTasks(int noteId);
        Q_INVOKABLE bool toggleTaskCompleted(int taskId);
        Q_INVOKABLE bool deleteTask(int taskId);
        Q_INVOKABLE bool clearLogbook();
        Q_INVOKABLE bool reorderVisibleTask(int fromRow, int toRow);
        Q_INVOKABLE QVariantMap getTaskDetails(int taskId) const;

        // Undo
        Q_INVOKABLE bool undoLastAction();
        Q_INVOKABLE void dismissUndo();

        // Focus / Pomodoro Timer & Analytics
        Q_INVOKABLE void startFocusSession(int taskId, int durationMinutes = 0);
        Q_INVOKABLE void pauseFocusSession();
        Q_INVOKABLE void resumeFocusSession();
        Q_INVOKABLE void stopFocusSession(bool logElapsed = true);
        Q_INVOKABLE QVariantMap getFocusAnalytics(int rangeMode = 1, int filterTaskId = 0) const;
        Q_INVOKABLE QVariantMap getTaskFocusSummary(int taskId) const;
        Q_INVOKABLE bool deleteFocusSession(int sessionId);

        // Projects CRUD
        Q_INVOKABLE int createProject(const QString& name, const QString& colorHex = QStringLiteral("#2E8B82"));
        Q_INVOKABLE bool updateProject(int projectId, const QString& name, const QString& colorHex);
        Q_INVOKABLE bool deleteProject(int projectId);

        // Subtasks CRUD
        Q_INVOKABLE int createSubtask(int taskId, const QString& title);
        Q_INVOKABLE bool toggleSubtask(int subtaskId);
        Q_INVOKABLE bool updateSubtaskTitle(int subtaskId, const QString& title);
        Q_INVOKABLE bool deleteSubtask(int subtaskId);

        // Category Tags
        Q_INVOKABLE bool addCustomCategory(const QString& category, const QString& colorHex = {});
        Q_INVOKABLE bool removeCustomCategory(const QString& category);
        Q_INVOKABLE static bool isDefaultCategory(const QString& category);
        Q_INVOKABLE QString categoryColorHex(const QString& category) const;

        // Smart Views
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

    signals:
        void filterStateChanged();
        void selectedTaskChanged();
        void countsChanged();
        void categoriesChanged();
        void customTabsChanged();
        void undoStateChanged();
        void focusTimerChanged();
        void focusSessionCompleted(const QString& taskTitle, int minutesLogged);
        void focusAnalyticsChanged();
        void taskNoteLinksChanged();

    private:
        struct UndoChildSnapshot
        {
            Task task;
            std::vector<int> detachedFocusSessionIds;
        };

        struct UndoSnapshot
        {
            enum class Action : std::uint8_t { DeletedTask, CompletedTask };
            Action action{Action::DeletedTask};
            Task task;
            std::vector<UndoChildSnapshot> childTasks;
            std::vector<int> detachedFocusSessionIds;
            int spawnedTaskId{0};
            QString message;
        };

        int createTaskInternal(const QString& title, int projectId,
                               const QString& scheduledDateIso, const QString& dueDateIso,
                               int priority, bool hasExplicitPriority,
                               const QString& categoryTag, bool hasExplicitCategory,
                               RecurrenceRule recurrenceRule = RecurrenceRule::None,
                               int estimatedMinutes = 0,
                               bool applyActiveViewDefaults = true);
        void syncParentSubtaskCounts(int parentTaskId);
        void recomputeCounts();
        void recomputeTodayFocusedSeconds();
        void notifyFocusAnalyticsChanged();
        void loadCategories();
        void saveCustomCategories() const;
        void loadCustomTabs();
        void saveCustomTabs() const;
        static bool taskMatchesCustomTab(const Task& task, const CustomTab& tab, QDate today);
        void onFocusTick();
        void persistActiveFocusMinutes();
        void syncTaskFocusedMinutesFromSessions(int taskId);
        void onMidnightCheck();

        // Models (declared before m_debouncedSaver so saver flushes first on destruction)
        TaskListModel m_taskListModel;
        TaskFilterProxyModel m_taskProxyModel;
        ChildTaskProxyModel m_childTaskProxyModel;
        ProjectListModel m_projectListModel;
        SubtaskListModel m_subtaskListModel;
        Beacon::DebouncedSaver m_debouncedSaver;

        int m_selectedTaskId{0};
        int m_expandedTaskId{0};
        int m_inboxCount{0};
        int m_todayCount{0};
        int m_upcomingCount{0};
        int m_logbookCount{0};
        int m_overdueCount{0};
        QStringList m_availableCategories;
        QHash<QString, QString> m_categoryColors;
        std::vector<CustomTab> m_customTabs;
        std::vector<int> m_cachedTabCounts;
        QString m_selectedCustomTabId;

        std::optional<UndoSnapshot> m_undoSnapshot;

        std::vector<FocusSession> m_focusSessions;
        int m_analyticsRevision{0};
        int m_todayFocusedSeconds{0};

        QTimer m_focusTimer;
        QElapsedTimer m_focusElapsed;
        QDateTime m_focusStartedAt;
        qint64 m_focusAccumulatedMs{0};
        int m_focusTaskId{0};
        int m_focusTotalSeconds{0};
        int m_focusRemainingSeconds{0};
        bool m_focusRunning{false};

        QTimer m_midnightTimer;
        QDate m_lastCheckedDate;
    };
} // namespace Beacon::Tasks

#endif // BEACONMODULES_TASKMANAGER_H
