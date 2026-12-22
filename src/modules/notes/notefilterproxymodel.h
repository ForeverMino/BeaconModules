#ifndef BEACONMODULES_NOTEFILTERPROXYMODEL_H
#define BEACONMODULES_NOTEFILTERPROXYMODEL_H
#include <QSortFilterProxyModel>
#include <QString>
#include <QtTypes>
#include <qqmlintegration.h>

namespace Beacon::Notes
{
    // Filters and sorts NoteListModel by view (All/Pinned/Notebook), tag, search query, and sort order.
    class NoteFilterProxyModel : public QSortFilterProxyModel
    {
        Q_OBJECT
        QML_ANONYMOUS

    public:
        explicit NoteFilterProxyModel(QObject* parent = nullptr);

        enum class ViewMode : quint8 { All = 0, Pinned = 1, Notebook = 2 };
        Q_ENUM(ViewMode)

        enum class SortMode : quint8 { UpdatedDesc = 0, CreatedDesc = 1, TitleAsc = 2 };
        Q_ENUM(SortMode)

        ViewMode viewMode() const { return m_viewMode; }
        void setViewMode(ViewMode mode);

        int notebookFilter() const { return m_notebookFilter; }
        void setNotebookFilter(int notebookId);

        QString tagFilter() const { return m_tagFilter; }
        void setTagFilter(const QString& tag);

        QString searchQuery() const { return m_searchQuery; }
        void setSearchQuery(const QString& query);

        SortMode sortMode() const { return m_sortMode; }
        void setSortMode(SortMode mode);

        void clearFilters();

    protected:
        bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
        bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;

    private:
        ViewMode m_viewMode{ViewMode::All};
        SortMode m_sortMode{SortMode::UpdatedDesc};
        int m_notebookFilter{0};
        QString m_tagFilter;
        QString m_searchQuery;

    };
} // Beacon

#endif //BEACONMODULES_NOTEFILTERPROXYMODEL_H
