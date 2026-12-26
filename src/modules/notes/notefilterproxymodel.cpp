#include "notefilterproxymodel.h"
#include "notelistmodel.h"
#include <algorithm>
#include <utility>

namespace Beacon::Notes
{
    NoteFilterProxyModel::NoteFilterProxyModel(QObject* parent)
        : QSortFilterProxyModel(parent)
    {
        setDynamicSortFilter(true);
        QSortFilterProxyModel::sort(0);
    }

    void NoteFilterProxyModel::setSourceModel(QAbstractItemModel* sourceModel)
    {
        m_noteModel = qobject_cast<const NoteListModel*>(sourceModel);
        QSortFilterProxyModel::setSourceModel(sourceModel);
    }

    bool NoteFilterProxyModel::setViewMode(ViewMode mode)
    {
        if (m_viewMode == mode) return false;
        beginFilterChange();
        m_viewMode = mode;
        endFilterChange(Direction::Rows);
        return true;
    }

    bool NoteFilterProxyModel::setNotebookFilter(int notebookId)
    {
        const int normalized = notebookId > 0 ? notebookId : 0;
        if (m_notebookFilter == normalized) return false;

        beginFilterChange();
        m_notebookFilter = normalized;
        endFilterChange(Direction::Rows);
        return true;
    }

    bool NoteFilterProxyModel::setViewAndNotebook(ViewMode mode, int notebookId)
    {
        const int normalized = (mode == ViewMode::Notebook && notebookId > 0) ? notebookId : 0;
        if (m_viewMode == mode && m_notebookFilter == normalized) return false;

        beginFilterChange();
        m_viewMode = mode;
        m_notebookFilter = normalized;
        endFilterChange(Direction::Rows);
        return true;
    }

    bool NoteFilterProxyModel::setTagFilter(const QString& tag)
    {
        QString normalized = tag.trimmed();
        if (normalized.compare(QStringLiteral("All"), Qt::CaseInsensitive) == 0)
        {
            normalized.clear();
        }

        if (m_tagFilter == normalized) return false;

        beginFilterChange();
        m_tagFilter = std::move(normalized);
        endFilterChange(Direction::Rows);
        return true;
    }

    bool NoteFilterProxyModel::setSearchQuery(const QString& query)
    {
        QString normalized = query.trimmed();
        if (m_searchQuery == normalized) return false;

        beginFilterChange();
        m_searchQuery = std::move(normalized);
        endFilterChange(Direction::Rows);
        return true;
    }

    bool NoteFilterProxyModel::setSortMode(SortMode mode)
    {
        if (m_sortMode == mode) return false;
        m_sortMode = mode;
        invalidate();
        return true;
    }

    bool NoteFilterProxyModel::clearFilters()
    {
        if (m_tagFilter.isEmpty() && m_searchQuery.isEmpty()) return false;

        beginFilterChange();
        m_tagFilter.clear();
        m_searchQuery.clear();
        endFilterChange(Direction::Rows);
        return true;
    }

    bool NoteFilterProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
    {
        Q_UNUSED(sourceParent)

        if (!m_noteModel) return false;
        const Note* note = m_noteModel->noteAt(sourceRow);
        if (!note) return false;

        switch (m_viewMode)
        {
        case ViewMode::All:
            break;
        case ViewMode::Pinned:
            if (!note->isPinned) return false;
            break;
        case ViewMode::Notebook:
            if (m_notebookFilter <= 0 || note->notebookId != m_notebookFilter) return false;
            break;
        }

        if (!m_tagFilter.isEmpty())
        {
            const bool hasTag = std::ranges::any_of(note->tags, [this](const QString& tag) {
                return tag.compare(m_tagFilter, Qt::CaseInsensitive) == 0;
            });
            if (!hasTag) return false;
        }

        if (!m_searchQuery.isEmpty())
        {
            const bool matchesTitleOrBody = note->noteName.contains(m_searchQuery, Qt::CaseInsensitive)
                || note->plainText.contains(m_searchQuery, Qt::CaseInsensitive);
            const bool matchesTag = !matchesTitleOrBody
                && std::ranges::any_of(note->tags, [this](const QString& tag) {
                    return tag.contains(m_searchQuery, Qt::CaseInsensitive);
                });
            if (!matchesTitleOrBody && !matchesTag) return false;
        }

        return true;
    }

    bool NoteFilterProxyModel::lessThan(const QModelIndex& left, const QModelIndex& right) const
    {
        if (!m_noteModel) return QSortFilterProxyModel::lessThan(left, right);

        const Note* leftNote = m_noteModel->noteAt(left.row());
        const Note* rightNote = m_noteModel->noteAt(right.row());
        if (!leftNote || !rightNote) return QSortFilterProxyModel::lessThan(left, right);
        if (leftNote->isPinned != rightNote->isPinned) return leftNote->isPinned;

        switch (m_sortMode)
        {
        case SortMode::UpdatedDesc:
            if (leftNote->updatedDate != rightNote->updatedDate)
                return leftNote->updatedDate > rightNote->updatedDate;
            break;
        case SortMode::CreatedDesc:
            if (leftNote->creationDate != rightNote->creationDate)
                return leftNote->creationDate > rightNote->creationDate;
            break;
        case SortMode::TitleAsc:
            if (const int cmp = leftNote->noteName.compare(rightNote->noteName, Qt::CaseInsensitive); cmp != 0)
                return cmp < 0;
            break;
        }

        return leftNote->noteId > rightNote->noteId;
    }
} // namespace Beacon::Notes
