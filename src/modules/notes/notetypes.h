#ifndef NOTETYPES_H
#define NOTETYPES_H

#include <QDateTime>
#include <QStringList>
#include <QTextDocument>
#include <cstdint>

namespace Beacon::Notes
{
    // --- Enums & Helpers ---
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

    inline QString stripHtmlToPlainText(const QString& html)
    {
        if (html.isEmpty()) return {};

        QTextDocument doc;
        doc.setHtml(html);

        return doc.toPlainText();
    }

    // --- Domain Structs ---
    struct Note
    {
        int noteId{0};
        QString noteName;
        QDateTime creationDate;
        QDateTime updatedDate;
        QString noteContent;
        int notebookId{0};
        bool isPinned{false};
        QStringList tags;
        QString colorHex;
        QString plainText;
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

    struct Notebook
    {
        int notebookId{0};
        QString name;
        QString colorHex{QStringLiteral("#2E8B82")};
        int sortOrder{0};
        QDateTime createdAt;
        int noteCount{0};
    };
} // namespace Beacon::Notes

#endif // NOTETYPES_H
