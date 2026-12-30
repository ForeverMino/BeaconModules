#include "taskfilterproxymodel.h"
#include "tasklistmodel.h"
#include <utility>

namespace Beacon::Tasks
{
    TaskFilterProxyModel::TaskFilterProxyModel(QObject* parent) : QSortFilterProxyModel(parent)
    {
        setDynamicSortFilter(true);
        QSortFilterProxyModel::sort(0);
    }

    void TaskFilterProxyModel::setSourceModel(QAbstractItemModel* sourceModel)
    {
        m_taskSource = qobject_cast<const TaskListModel*>(sourceModel);
        QSortFilterProxyModel::setSourceModel(sourceModel);
    }

    TaskFilterProxyModel::ViewMode TaskFilterProxyModel::viewMode() const
    {
        return m_viewMode;
    }

    bool TaskFilterProxyModel::setViewMode(ViewMode mode)
    {
        if (m_viewMode == mode) return false;
        if ((m_viewMode == ViewMode::Logbook) != (mode == ViewMode::Logbook))
        {
            m_viewMode = mode;
            invalidate();
        }
        else
        {
            beginFilterChange();
            m_viewMode = mode;
            endFilterChange(Direction::Rows);
        }
        return true;
    }

    int TaskFilterProxyModel::projectFilter() const
    {
        return m_projectFilter;
    }

    bool TaskFilterProxyModel::setProjectFilter(int projectId)
    {
        const int normalized = projectId > 0 ? projectId : 0;
        if (m_projectFilter == normalized) return false;

        beginFilterChange();
        m_projectFilter = normalized;
        endFilterChange(Direction::Rows);
        return true;
    }

    int TaskFilterProxyModel::priorityFilter() const
    {
        return m_priorityFilter;
    }

    bool TaskFilterProxyModel::setPriorityFilter(int priority)
    {
        const int normalized = (priority >= 0 && priority <= 2) ? priority : -1;
        if (m_priorityFilter == normalized) return false;

        beginFilterChange();
        m_priorityFilter = normalized;
        endFilterChange(Direction::Rows);
        return true;
    }

    QString TaskFilterProxyModel::categoryFilter() const
    {
        return m_categoryFilter;
    }

    bool TaskFilterProxyModel::setCategoryFilter(const QString& category)
    {
        QString normalized = category.trimmed();
        if (normalized.compare(QStringLiteral("All"), Qt::CaseInsensitive) == 0)
        {
            normalized.clear();
        }
        if (m_categoryFilter == normalized) return false;

        beginFilterChange();
        m_categoryFilter = std::move(normalized);
        endFilterChange(Direction::Rows);
        return true;
    }

    QString TaskFilterProxyModel::searchQuery() const
    {
        return m_searchQuery;
    }

    bool TaskFilterProxyModel::setSearchQuery(const QString& query)
    {
        const QString normalized = query.trimmed();
        if (m_searchQuery == normalized) return false;

        beginFilterChange();
        m_searchQuery = normalized;
        endFilterChange(Direction::Rows);
        return true;
    }

    bool TaskFilterProxyModel::clearFilters()
    {
        if (m_priorityFilter == -1 && m_categoryFilter.isEmpty() && m_searchQuery.isEmpty()) return false;

        beginFilterChange();
        m_priorityFilter = -1;
        m_categoryFilter.clear();
        m_searchQuery.clear();
        endFilterChange(Direction::Rows);
        return true;
    }

    bool TaskFilterProxyModel::selectStandardView(ViewMode mode)
    {
        const int targetProject = mode == ViewMode::Project ? m_projectFilter : 0;
        if (m_viewMode == mode && m_projectFilter == targetProject) return false;

        if ((m_viewMode == ViewMode::Logbook) != (mode == ViewMode::Logbook))
        {
            m_viewMode = mode;
            m_projectFilter = targetProject;
            invalidate();
        }
        else
        {
            beginFilterChange();
            m_viewMode = mode;
            m_projectFilter = targetProject;
            endFilterChange(Direction::Rows);
        }
        return true;
    }

    bool TaskFilterProxyModel::selectProjectView(int projectId)
    {
        const int normalized = projectId > 0 ? projectId : 0;
        if (m_viewMode == ViewMode::Project && m_projectFilter == normalized) return false;

        if (m_viewMode == ViewMode::Logbook)
        {
            m_viewMode = ViewMode::Project;
            m_projectFilter = normalized;
            invalidate();
        }
        else
        {
            beginFilterChange();
            m_viewMode = ViewMode::Project;
            m_projectFilter = normalized;
            endFilterChange(Direction::Rows);
        }
        return true;
    }

    bool TaskFilterProxyModel::selectCustomView(int priorityFilter, const QString& categoryFilter,
                                                int projectId, bool overdueOnly)
    {
        const int normPri = (priorityFilter >= 0 && priorityFilter <= 2) ? priorityFilter : -1;
        QString normCat = categoryFilter.trimmed();
        if (normCat.compare(QStringLiteral("All"), Qt::CaseInsensitive) == 0)
        {
            normCat.clear();
        }
        const int normProj = projectId > 0 ? projectId : 0;

        if (m_viewMode == ViewMode::Custom && m_projectFilter == 0
            && m_customPriorityFilter == normPri && m_customCategoryFilter == normCat
            && m_customProjectId == normProj && m_customOverdueOnly == overdueOnly)
        {
            return false;
        }

        if (m_viewMode == ViewMode::Logbook)
        {
            m_viewMode = ViewMode::Custom;
            m_projectFilter = 0;
            m_customPriorityFilter = normPri;
            m_customCategoryFilter = std::move(normCat);
            m_customProjectId = normProj;
            m_customOverdueOnly = overdueOnly;
            invalidate();
        }
        else
        {
            beginFilterChange();
            m_viewMode = ViewMode::Custom;
            m_projectFilter = 0;
            m_customPriorityFilter = normPri;
            m_customCategoryFilter = std::move(normCat);
            m_customProjectId = normProj;
            m_customOverdueOnly = overdueOnly;
            endFilterChange(Direction::Rows);
        }
        return true;
    }

    bool TaskFilterProxyModel::setCustomTabCriteria(int priorityFilter, const QString& categoryFilter,
                                                    int projectId, bool overdueOnly)
    {
        const int normPri = (priorityFilter >= 0 && priorityFilter <= 2) ? priorityFilter : -1;
        QString normCat = categoryFilter.trimmed();
        if (normCat.compare(QStringLiteral("All"), Qt::CaseInsensitive) == 0)
        {
            normCat.clear();
        }
        const int normProj = projectId > 0 ? projectId : 0;

        if (m_customPriorityFilter == normPri && m_customCategoryFilter == normCat
            && m_customProjectId == normProj && m_customOverdueOnly == overdueOnly)
        {
            return false;
        }

        beginFilterChange();
        m_customPriorityFilter = normPri;
        m_customCategoryFilter = std::move(normCat);
        m_customProjectId = normProj;
        m_customOverdueOnly = overdueOnly;
        endFilterChange(Direction::Rows);
        return true;
    }

    bool TaskFilterProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
    {
        Q_UNUSED(sourceParent)

        if (!m_taskSource) return false;
        const Task* task = m_taskSource->taskAt(sourceRow);
        if (!task || task->parentTaskId > 0) return false;

        const QDate today = QDate::currentDate();
        switch (m_viewMode)
        {
            case ViewMode::Inbox:
                if (!task->isInbox()) return false;
                break;
            case ViewMode::Today:
                if (!task->isToday(today)) return false;
                break;
            case ViewMode::Upcoming:
                if (!task->isUpcoming(today)) return false;
                break;
            case ViewMode::Project:
                if (task->isCompleted || m_projectFilter <= 0 || task->projectId != m_projectFilter)
                    return false;
                break;
            case ViewMode::Logbook:
                if (!task->isCompleted)
                    return false;
                break;
            case ViewMode::Custom:
                if (task->isCompleted) return false;
                if (m_customPriorityFilter >= 0 && static_cast<int>(task->priority) != m_customPriorityFilter)
                    return false;
                if (!m_customCategoryFilter.isEmpty()
                    && task->categoryTag.compare(m_customCategoryFilter, Qt::CaseInsensitive) != 0)
                    return false;
                if (m_customProjectId > 0 && task->projectId != m_customProjectId)
                    return false;
                if (m_customOverdueOnly && !task->isOverdue(today))
                    return false;
                break;
        }

        if (m_priorityFilter >= 0 && static_cast<int>(task->priority) != m_priorityFilter)
            return false;

        if (!m_categoryFilter.isEmpty() && task->categoryTag.compare(m_categoryFilter, Qt::CaseInsensitive) != 0)
            return false;

        if (!m_searchQuery.isEmpty()
            && !task->title.contains(m_searchQuery, Qt::CaseInsensitive)
            && !task->description.contains(m_searchQuery, Qt::CaseInsensitive)
            && !task->categoryTag.contains(m_searchQuery, Qt::CaseInsensitive))
        {
            return false;
        }

        return true;
    }

    bool TaskFilterProxyModel::lessThan(const QModelIndex& left, const QModelIndex& right) const
    {
        if (!m_taskSource) return QSortFilterProxyModel::lessThan(left, right);

        const Task* leftTask = m_taskSource->taskAt(left.row());
        const Task* rightTask = m_taskSource->taskAt(right.row());
        if (!leftTask || !rightTask) return QSortFilterProxyModel::lessThan(left, right);

        if (m_viewMode == ViewMode::Logbook)
        {
            if (leftTask->completedAt != rightTask->completedAt) return leftTask->completedAt > rightTask->completedAt;
            return leftTask->taskId > rightTask->taskId;
        }

        if (leftTask->sortOrder != rightTask->sortOrder) return leftTask->sortOrder < rightTask->sortOrder;

        return leftTask->taskId < rightTask->taskId;
    }

    // --- ChildTaskProxyModel ---

    ChildTaskProxyModel::ChildTaskProxyModel(QObject* parent) : QSortFilterProxyModel(parent)
    {
        setDynamicSortFilter(true);
        QSortFilterProxyModel::sort(0);
    }

    void ChildTaskProxyModel::setSourceModel(QAbstractItemModel* sourceModel)
    {
        m_taskSource = qobject_cast<const TaskListModel*>(sourceModel);
        QSortFilterProxyModel::setSourceModel(sourceModel);
    }

    bool ChildTaskProxyModel::setParentTaskId(const int parentTaskId)
    {
        const int normalized = parentTaskId > 0 ? parentTaskId : 0;
        if (m_parentTaskId == normalized) return false;

        beginFilterChange();
        m_parentTaskId = normalized;
        endFilterChange(Direction::Rows);
        return true;
    }

    bool ChildTaskProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
    {
        Q_UNUSED(sourceParent)
        if (!m_taskSource || m_parentTaskId <= 0) return false;
        const Task* task = m_taskSource->taskAt(sourceRow);
        return task && task->parentTaskId == m_parentTaskId;
    }

    bool ChildTaskProxyModel::lessThan(const QModelIndex& left, const QModelIndex& right) const
    {
        if (!m_taskSource) return QSortFilterProxyModel::lessThan(left, right);
        const Task* leftTask = m_taskSource->taskAt(left.row());
        const Task* rightTask = m_taskSource->taskAt(right.row());
        if (!leftTask || !rightTask) return QSortFilterProxyModel::lessThan(left, right);

        if (leftTask->isCompleted != rightTask->isCompleted) return !leftTask->isCompleted;
        if (leftTask->sortOrder != rightTask->sortOrder) return leftTask->sortOrder < rightTask->sortOrder;
        return leftTask->taskId < rightTask->taskId;
    }
} // namespace Beacon::Tasks
