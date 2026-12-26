#ifndef BEACONMODULES_NOTEFILTERPROXYMODEL_H
#define BEACONMODULES_NOTEFILTERPROXYMODEL_H

#include <QSortFilterProxyModel>
#include <QString>
#include <QtTypes>
#include <qqmlintegration.h>

namespace Beacon::Notes
{
    class NoteListModel;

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

        void setSourceModel(QAbstractItemModel* sourceModel) override;

        ViewMode viewMode() const { return m_viewMode; }
        bool setViewMode(ViewMode mode);

        int notebookFilter() const { return m_notebookFilter; }
        bool setNotebookFilter(int notebookId);
        bool setViewAndNotebook(ViewMode mode, int notebookId);

        QString tagFilter() const { return m_tagFilter; }
        bool setTagFilter(const QString& tag);

        QString searchQuery() const { return m_searchQuery; }
        bool setSearchQuery(const QString& query);

        SortMode sortMode() const { return m_sortMode; }
        bool setSortMode(SortMode mode);

        bool clearFilters();

    protected:
        bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
        bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;

    private:
        const NoteListModel* m_noteModel{nullptr};
        ViewMode m_viewMode{ViewMode::All};
        SortMode m_sortMode{SortMode::UpdatedDesc};
        int m_notebookFilter{0};
        QString m_tagFilter;
        QString m_searchQuery;
    };
} // namespace Beacon::Notes

#endif // BEACONMODULES_NOTEFILTERPROXYMODEL_H
