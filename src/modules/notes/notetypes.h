#ifndef NOTETYPES_H
#define NOTETYPES_H

#include <QDateTime>
#include <QString>
#include <cstdint>

namespace Beacon::Notes
{
    enum class AttachmentType : std::uint8_t
    {
        Image = 0,
        Pdf = 1,
        Video = 2,
        File = 3
    };

    inline QString attachmentTypeToString(AttachmentType type)
    {
        switch (type)
        {
        case AttachmentType::Image:
            return QStringLiteral("Image");
        case AttachmentType::Pdf:
            return QStringLiteral("Pdf");
        case AttachmentType::Video:
            return QStringLiteral("Video");
        case AttachmentType::File:
        default:
            return QStringLiteral("File");
        }
    }

    inline AttachmentType attachmentTypeFromString(const QString& str)
    {
        const QString lower = str.toLower();
        if (lower == QStringLiteral("image")) return AttachmentType::Image;
        if (lower == QStringLiteral("pdf")) return AttachmentType::Pdf;
        if (lower == QStringLiteral("video")) return AttachmentType::Video;
        return AttachmentType::File;
    }

    struct Note
    {
        int noteId{0};
        QString noteName;
        QDateTime creationDate;
        QDateTime updatedDate;
        QString noteContent;
    };

    struct NoteAttachment
    {
        int attachmentId{0};
        int noteId{0};
        QString fileName;
        QString filePath;
        QDateTime addedDate;
        AttachmentType fileType{AttachmentType::File};
    };
} // namespace Beacon::Notes

#endif // NOTETYPES_H
