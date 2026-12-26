#ifndef NOTETYPES_H
#define NOTETYPES_H

#include <QDateTime>
#include <QStringList>
#include <QStringView>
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

    // Fast single-pass HTML-to-plaintext stripper (avoids per-keystroke QTextDocument allocation)
    inline QString stripHtmlToPlainText(const QString& html)
    {
        if (html.isEmpty()) return {};

        QString out;
        out.reserve(html.size());

        const qsizetype len = html.size();
        bool inTag = false;
        bool skipContent = false;
        qsizetype tagStart = 0;

        for (qsizetype i = 0; i < len; ++i)
        {
            const QChar ch = html[i];
            if (inTag)
            {
                if (ch == QLatin1Char('>'))
                {
                    inTag = false;
                    const QStringView rawTag = QStringView(html).mid(tagStart, i - tagStart).trimmed();
                    if (rawTag.startsWith(QLatin1StringView("head"), Qt::CaseInsensitive)
                        || rawTag.startsWith(QLatin1StringView("style"), Qt::CaseInsensitive)
                        || rawTag.startsWith(QLatin1StringView("script"), Qt::CaseInsensitive))
                    {
                        if (!rawTag.endsWith(QLatin1Char('/'))) skipContent = true;
                    }
                    else if (rawTag.startsWith(QLatin1StringView("/head"), Qt::CaseInsensitive)
                             || rawTag.startsWith(QLatin1StringView("/style"), Qt::CaseInsensitive)
                             || rawTag.startsWith(QLatin1StringView("/script"), Qt::CaseInsensitive))
                    {
                        skipContent = false;
                    }
                    else if (!skipContent
                             && (rawTag.startsWith(QLatin1StringView("br"), Qt::CaseInsensitive)
                                 || rawTag.startsWith(QLatin1StringView("/p"), Qt::CaseInsensitive)
                                 || rawTag.startsWith(QLatin1StringView("/div"), Qt::CaseInsensitive)
                                 || rawTag.startsWith(QLatin1StringView("/li"), Qt::CaseInsensitive)
                                 || rawTag.startsWith(QLatin1StringView("/h"), Qt::CaseInsensitive)))
                    {
                        if (!out.isEmpty() && !out.back().isSpace()) out.append(QLatin1Char(' '));
                    }
                }
                continue;
            }

            if (ch == QLatin1Char('<'))
            {
                inTag = true;
                tagStart = i + 1;
                continue;
            }

            if (skipContent) continue;

            if (ch == QLatin1Char('&'))
            {
                const qsizetype semi = html.indexOf(QLatin1Char(';'), i + 1);
                if (semi > i + 1 && semi - i <= 10)
                {
                    const QStringView ent = QStringView(html).mid(i + 1, semi - i - 1);
                    if (ent == QLatin1StringView("amp")) { out.append(QLatin1Char('&')); i = semi; continue; }
                    if (ent == QLatin1StringView("lt")) { out.append(QLatin1Char('<')); i = semi; continue; }
                    if (ent == QLatin1StringView("gt")) { out.append(QLatin1Char('>')); i = semi; continue; }
                    if (ent == QLatin1StringView("quot")) { out.append(QLatin1Char('"')); i = semi; continue; }
                    if (ent == QLatin1StringView("apos") || ent == QLatin1StringView("#39")) { out.append(QLatin1Char('\'')); i = semi; continue; }
                    if (ent == QLatin1StringView("nbsp")) { out.append(QLatin1Char(' ')); i = semi; continue; }
                    if (ent.startsWith(QLatin1Char('#')))
                    {
                        bool ok = false;
                        const uint code = ent.size() > 1 && (ent[1] == QLatin1Char('x') || ent[1] == QLatin1Char('X'))
                            ? ent.mid(2).toUInt(&ok, 16)
                            : ent.mid(1).toUInt(&ok, 10);
                        if (ok && code > 0 && code <= 0xFFFF)
                        {
                            out.append(QChar(static_cast<char16_t>(code)));
                            i = semi;
                            continue;
                        }
                    }
                }
            }

            out.append(ch);
        }

        return out;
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
