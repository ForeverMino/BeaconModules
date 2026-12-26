#ifndef ATTACHMENTLISTMODEL_H
#define ATTACHMENTLISTMODEL_H

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QQmlEngine>
#include <QVariant>
#include <cstdint>
#include <optional>
#include <vector>

#include "notetypes.h"

namespace Beacon::Notes
{
    // Exposes attachments belonging to the currently selected note.
    class AttachmentListModel : public QAbstractListModel
    {
        Q_OBJECT
        QML_ANONYMOUS

    public:
        enum AttachmentRoles : std::uint16_t
        {
            attachmentIdRole = Qt::UserRole + 1,
            noteIdRole,
            fileNameRole,
            filePathRole,
            addedDateRole,
            fileTypeRole
        };

        explicit AttachmentListModel(QObject* parent = nullptr);

        QHash<int, QByteArray> roleNames() const override;
        int rowCount(const QModelIndex& parent = QModelIndex()) const override;
        QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

        void setAttachments(std::vector<NoteAttachment> attachments);
        bool addAttachment(const NoteAttachment& newAttachment);
        bool removeAttachment(int attachmentId);
        std::optional<NoteAttachment> getAttachmentById(int attachmentId) const;
        const std::vector<NoteAttachment>& attachments() const { return m_savedAttachments; }

    private:
        std::vector<NoteAttachment> m_savedAttachments;
    };
} // namespace Beacon::Notes

#endif // ATTACHMENTLISTMODEL_H
