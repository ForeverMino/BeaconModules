#ifndef BEACONMODULES_TASKFILTERPROXYMODEL_H
#define BEACONMODULES_TASKFILTERPROXYMODEL_H

#include <QSortFilterProxyModel>
#include <QString>
#include <QtTypes>
#include <qqmlintegration.h>

namespace Beacon::Tasks
{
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

        ViewMode viewMode() const;
        void setViewMode(ViewMode mode);

        int projectFilter() const;
        void setProjectFilter(int projectId);

        int priorityFilter() const;
        void setPriorityFilter(int priority);

        QString categoryFilter() const;
        void setCategoryFilter(const QString& category);

        QString searchQuery() const;
        void setSearchQuery(const QString& query);

        void clearFilters();
        void setCustomTabCriteria(int priorityFilter, const QString& categoryFilter,
                                  int projectId, bool overdueOnly);

    protected:
        bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
        bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;

    private:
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
} // namespace Beacon::Tasks

#endif //BEACONMODULES_TASKFILTERPROXYMODEL_H
