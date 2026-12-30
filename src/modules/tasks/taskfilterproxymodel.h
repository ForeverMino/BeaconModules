#ifndef BEACONMODULES_TASKFILTERPROXYMODEL_H
#define BEACONMODULES_TASKFILTERPROXYMODEL_H

#include <QSortFilterProxyModel>
#include <QString>
#include <QtTypes>
#include <qqmlintegration.h>

namespace Beacon::Tasks
{
    class TaskListModel;

    // Filters and sorts TaskListModel by active view, smart view rules, priority, tag, and search query.
    class TaskFilterProxyModel : public QSortFilterProxyModel
    {
        Q_OBJECT
        QML_ANONYMOUS

    public:
        explicit TaskFilterProxyModel(QObject* parent = nullptr);

        enum class ViewMode : quint8
        {
            Inbox,
            Today,
            Upcoming,
            Project,
            Logbook,
            Custom
        };
        Q_ENUM(ViewMode)

        void setSourceModel(QAbstractItemModel* sourceModel) override;

        ViewMode viewMode() const;
        bool setViewMode(ViewMode mode);

        int projectFilter() const;
        bool setProjectFilter(int projectId);

        int priorityFilter() const;
        bool setPriorityFilter(int priority);

        QString categoryFilter() const;
        bool setCategoryFilter(const QString& category);

        QString searchQuery() const;
        bool setSearchQuery(const QString& query);

        bool clearFilters();
        bool selectStandardView(ViewMode mode);
        bool selectProjectView(int projectId);
        bool selectCustomView(int priorityFilter, const QString& categoryFilter,
                              int projectId, bool overdueOnly);
        bool setCustomTabCriteria(int priorityFilter, const QString& categoryFilter,
                                  int projectId, bool overdueOnly);

    protected:
        bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
        bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;

    private:
        const TaskListModel* m_taskSource{nullptr};
        ViewMode m_viewMode{ViewMode::Today};
        int m_projectFilter{0};
        int m_priorityFilter{-1};
        QString m_categoryFilter;
        QString m_searchQuery;

        int m_customPriorityFilter{-1};
        QString m_customCategoryFilter;
        int m_customProjectId{0};
        bool m_customOverdueOnly{false};
    };

    // Exposes full-featured child tasks belonging to the currently expanded parent task.
    class ChildTaskProxyModel : public QSortFilterProxyModel
    {
        Q_OBJECT
        QML_ANONYMOUS

    public:
        explicit ChildTaskProxyModel(QObject* parent = nullptr);

        void setSourceModel(QAbstractItemModel* sourceModel) override;
        int parentTaskId() const { return m_parentTaskId; }
        bool setParentTaskId(int parentTaskId);

    protected:
        bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
        bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;

    private:
        const TaskListModel* m_taskSource{nullptr};
        int m_parentTaskId{0};
    };
} // namespace Beacon::Tasks

#endif // BEACONMODULES_TASKFILTERPROXYMODEL_H
