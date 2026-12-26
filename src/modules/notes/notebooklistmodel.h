#ifndef BEACONMODULES_NOTEBOOKLISTMODEL_H
#define BEACONMODULES_NOTEBOOKLISTMODEL_H

#include <QAbstractListModel>
#include <qqmlintegration.h>
#include <cstdint>
#include <optional>
#include <vector>
#include "notetypes.h"

namespace Beacon::Notes
{

    // Exposes notebooks and their note counts to QML.
    class NotebookListModel : public QAbstractListModel
    {
        Q_OBJECT
        QML_ANONYMOUS

    public:

        explicit NotebookListModel(QObject* parent = nullptr);

        enum NotebookRoles : std::uint16_t
        {
            notebookIdRole = Qt::UserRole + 1,
            nameRole,
            colorHexRole,
            sortOrderRole,
            noteCountRole
        };

        QHash<int, QByteArray> roleNames() const override;
        int rowCount(const QModelIndex& parent = QModelIndex()) const override;
        QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

        void setNotebooks(std::vector<Notebook> notebooks);
        bool addNotebook(const Notebook& notebook);
        bool updateNotebook(int notebookId, const QString& name, const QString& colorHex);
        bool removeNotebook(int notebookId);
        void updateNoteCount(int notebookId, int count);
        void updateAllNoteCounts(const QHash<int, int>& countsByNotebook);
        std::optional<Notebook> getNotebookById(int notebookId) const;

        const std::vector<Notebook>& notebooks() const { return m_notebooks; }

    private:
        std::vector<Notebook> m_notebooks;
    };
}



#endif //BEACONMODULES_NOTEBOOKLISTMODEL_H
