#include "taskfilterproxymodel.h"
#include "tasklistmodel.h"

namespace Beacon::Tasks
{
    TaskFilterProxyModel::TaskFilterProxyModel(QObject* parent) : QSortFilterProxyModel(parent)
    {
        setDynamicSortFilter(true);
        QSortFilterProxyModel::sort(0);
    }

    TaskFilterProxyModel::ViewMode TaskFilterProxyModel::viewMode() const
    {
        return m_viewMode;
    }

    void TaskFilterProxyModel::setViewMode(ViewMode mode)
    {
        if (m_viewMode == mode) return;
        m_viewMode = mode;
        invalidate();
    }

    int TaskFilterProxyModel::projectFilter() const
    {
        return m_projectFilter;
    }

    void TaskFilterProxyModel::setProjectFilter(int projectId)
    {
        const int normalized = (projectId > 0) ? projectId : 0;
        if (m_projectFilter == normalized) return;

        #if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
                beginFilterChange();
        #endif
                m_projectFilter = normalized;
        #if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
                endFilterChange(QSortFilterProxyModel::Direction::Rows);
        #else
                invalidateFilter();
        #endif
    }

    int TaskFilterProxyModel::priorityFilter() const
    {
        return m_priorityFilter;
    }

    void TaskFilterProxyModel::setPriorityFilter(int priority)
    {
        const int normalized = (priority >= 0 && priority <= 2) ? priority : -1;
        if (m_priorityFilter == normalized) return;

        #if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
                beginFilterChange();
        #endif
                m_priorityFilter = normalized;
        #if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
                endFilterChange(QSortFilterProxyModel::Direction::Rows);
        #else
                invalidateFilter();
        #endif
    }

    QString TaskFilterProxyModel::categoryFilter() const
    {
        return m_categoryFilter;
    }

    void TaskFilterProxyModel::setCategoryFilter(const QString &category)
    {
        QString normalized = category.trimmed();
        if (normalized.compare(QStringLiteral("All"), Qt::CaseInsensitive) == 0)
        {
            normalized.clear();
        }
        if (m_categoryFilter == normalized) return;

        #if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
                beginFilterChange();
        #endif
                m_categoryFilter = normalized;
        #if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
                endFilterChange(QSortFilterProxyModel::Direction::Rows);
        #else
                invalidateFilter();
        #endif
    }

    QString TaskFilterProxyModel::searchQuery() const
    {
        return m_searchQuery;
    }

    void TaskFilterProxyModel::setSearchQuery(const QString &query)
    {
        const QString normalized = query.trimmed();
        if (m_searchQuery == normalized) return;

        #if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
                beginFilterChange();
        #endif
                m_searchQuery = normalized;
        #if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
                endFilterChange(QSortFilterProxyModel::Direction::Rows);
        #else
                invalidateFilter();
        #endif
    }

    void TaskFilterProxyModel::clearFilters()
    {
        if (m_priorityFilter == -1 && m_categoryFilter.isEmpty() && m_searchQuery.isEmpty()) return;

        #if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
                beginFilterChange();
        #endif
                m_priorityFilter = -1;
                m_categoryFilter.clear();
                m_searchQuery.clear();
        #if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
                endFilterChange(QSortFilterProxyModel::Direction::Rows);
        #else
                invalidateFilter();
        #endif
    }

    bool TaskFilterProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
    {
        Q_UNUSED(sourceParent);

        const TaskListModel* model = qobject_cast<const TaskListModel*>(sourceModel());
        if (!model) return false;

        const Task* task = model->taskAt(sourceRow);
        if (!task) return false;

        switch (m_viewMode)
        {
            case ViewMode::Inbox:
                if (!task->isInbox()) return false;
                break;
            case ViewMode::Today:
                if (!task->isToday()) return false;
                break;
            case ViewMode::Upcoming:
                if (!task->isUpcoming()) return false;
                break;
            case ViewMode::Project:
                if (task->isCompleted || m_projectFilter <= 0 || task->projectId != m_projectFilter)
                    return false;
                break;
            case ViewMode::Logbook:
                if (!task->isCompleted)
                    return false;
                break;
        }

        if (m_priorityFilter >= 0 && static_cast<int>(task->priority) != m_priorityFilter)
            return false;

        if (!m_categoryFilter.isEmpty() && task->categoryTag.compare(m_categoryFilter, Qt::CaseInsensitive) != 0)
            return false;

        if (!m_searchQuery.isEmpty())
        {
            if (!(task->title.contains(m_searchQuery, Qt::CaseInsensitive) ||
                task->description.contains(m_searchQuery, Qt::CaseInsensitive) ||
                task->categoryTag.contains(m_searchQuery, Qt::CaseInsensitive)))
                return false;
        }

        return true;
    }

    bool TaskFilterProxyModel::lessThan(const QModelIndex &left, const QModelIndex &right) const
    {
        const TaskListModel* model = qobject_cast<const TaskListModel*>(sourceModel());
        if (!model) return QSortFilterProxyModel::lessThan(left, right);

        const Task* leftTask = model->taskAt(left.row());
        const Task* rightTask = model->taskAt(right.row());
        if (!leftTask || !rightTask) return QSortFilterProxyModel::lessThan(left, right);

        if (m_viewMode == ViewMode::Logbook)
        {
            if (leftTask->completedAt != rightTask->completedAt) return leftTask->completedAt > rightTask->completedAt;
            else return leftTask->taskId > rightTask->taskId;
        }

        const bool leftOverdue = leftTask->isOverdue();
        const bool rightOverdue = rightTask->isOverdue();
        if (leftOverdue != rightOverdue) return leftOverdue;

        if (leftTask->priority != rightTask->priority) return leftTask->priority > rightTask->priority;

        const QDate leftDate = leftTask->dueDate.isValid() ? leftTask->dueDate : leftTask->scheduledDate;
        const QDate rightDate = rightTask->dueDate.isValid() ? rightTask->dueDate : rightTask->scheduledDate;
        if (leftDate.isValid() != rightDate.isValid()) return leftDate.isValid();
        if (leftDate.isValid() && leftDate != rightDate) return leftDate < rightDate;

        if (leftTask->sortOrder != rightTask->sortOrder) return leftTask->sortOrder < rightTask->sortOrder;

        return leftTask->taskId < rightTask->taskId;
    }
}

