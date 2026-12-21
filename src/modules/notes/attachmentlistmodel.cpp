#include "attachmentlistmodel.h"

#include <utility>

namespace Beacon::Notes
{
    AttachmentListModel::AttachmentListModel(QObject* parent)
        : QAbstractListModel(parent)
    {
    }

    QHash<int, QByteArray> AttachmentListModel::roleNames() const
    {
        QHash<int, QByteArray> roles;
        roles[attachmentIdRole] = "attachmentId";
        roles[noteIdRole] = "noteId";
        roles[fileNameRole] = "fileName";
        roles[filePathRole] = "filePath";
        roles[addedDateRole] = "addedDate";
        roles[fileTypeRole] = "fileType";
        return roles;
    }

    int AttachmentListModel::rowCount(const QModelIndex& parent) const
    {
        if (parent.isValid()) return 0;
        return static_cast<int>(m_savedAttachments.size());
    }

    QVariant AttachmentListModel::data(const QModelIndex& index, int role) const
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(m_savedAttachments.size()))
        {
            return {};
        }

        const NoteAttachment& attachment = m_savedAttachments.at(static_cast<size_t>(index.row()));
        switch (role)
        {
        case attachmentIdRole:
            return attachment.attachmentId;
        case noteIdRole:
            return attachment.noteId;
        case fileNameRole:
            return attachment.fileName;
        case filePathRole:
            return attachment.filePath;
        case addedDateRole:
            return attachment.addedDate;
        case fileTypeRole:
            return attachmentTypeToString(attachment.fileType);
        default:
            return {};
        }
    }

    void AttachmentListModel::setAttachments(std::vector<NoteAttachment> attachments)
    {
        beginResetModel();
        m_savedAttachments = std::move(attachments);
        endResetModel();
    }

    bool AttachmentListModel::addAttachment(const NoteAttachment& newAttachment)
    {
        const int newRow = static_cast<int>(m_savedAttachments.size());
        beginInsertRows(QModelIndex(), newRow, newRow);
        m_savedAttachments.push_back(newAttachment);
        endInsertRows();
        return true;
    }

    bool AttachmentListModel::removeAttachment(int attachmentId)
    {
        for (size_t i = 0; i < m_savedAttachments.size(); ++i)
        {
            if (m_savedAttachments.at(i).attachmentId == attachmentId)
            {
                const int row = static_cast<int>(i);
                beginRemoveRows(QModelIndex(), row, row);
                m_savedAttachments.erase(m_savedAttachments.begin() + row);
                endRemoveRows();
                return true;
            }
        }
        return false;
    }

    std::optional<NoteAttachment> AttachmentListModel::getAttachmentById(int attachmentId) const
    {
        if (attachmentId <= 0) return std::nullopt;

        for (const auto& attachment : m_savedAttachments)
        {
            if (attachment.attachmentId == attachmentId)
            {
                return attachment;
            }
        }
        return std::nullopt;
    }
} // namespace Beacon::Notes
