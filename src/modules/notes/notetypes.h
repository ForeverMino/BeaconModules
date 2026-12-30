#ifndef NOTETYPES_H
#define NOTETYPES_H

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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
        File = 3,
        Audio = 4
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
        case AttachmentType::Audio:
            return QStringLiteral("Audio");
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
        if (lower == QStringLiteral("audio")) return AttachmentType::Audio;
        return AttachmentType::File;
    }

    // Fast single-pass HTML-to-plaintext stripper (also unpacks BEACON_BLOCKS_V1 matrix notes cleanly)
    inline QString stripHtmlToPlainText(const QString& html)
    {
        if (html.isEmpty()) return {};

        constexpr QLatin1StringView blockPrefix("<!--BEACON_BLOCKS_V1:");
        if (html.startsWith(blockPrefix))
        {
            const qsizetype endIdx = html.lastIndexOf(QLatin1StringView("-->"));
            if (endIdx > blockPrefix.size())
            {
                const QByteArray jsonBytes = html.mid(blockPrefix.size(), endIdx - blockPrefix.size()).toUtf8();
                const QJsonDocument jdoc = QJsonDocument::fromJson(jsonBytes);
                if (jdoc.isObject())
                {
                    QStringList parts;
                    const QJsonArray rows = jdoc.object().value(QStringLiteral("rows")).toArray();
                    for (const QJsonValue& rv : rows)
                    {
                        const QJsonArray cols = rv.toObject().value(QStringLiteral("cols")).toArray();
                        for (const QJsonValue& cv : cols)
                        {
                            const QString cellPlain = stripHtmlToPlainText(cv.toObject().value(QStringLiteral("html")).toString()).trimmed();
                            if (!cellPlain.isEmpty()) parts.append(cellPlain);
                        }
                    }
                    return parts.join(QLatin1Char(' '));
                }
            }
        }

        QString out;
        out.reserve(html.size());

        const qsizetype len = html.size();
        bool inTag = false;
        int skipDepth = 0;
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
                        if (!rawTag.endsWith(QLatin1Char('/'))) ++skipDepth;
                    }
                    else if (rawTag.startsWith(QLatin1StringView("/head"), Qt::CaseInsensitive)
                             || rawTag.startsWith(QLatin1StringView("/style"), Qt::CaseInsensitive)
                             || rawTag.startsWith(QLatin1StringView("/script"), Qt::CaseInsensitive))
                    {
                        skipDepth = std::max(0, skipDepth - 1);
                    }
                    else if (skipDepth == 0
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

            if (skipDepth > 0) continue;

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
                        if (ok && code > 0 && code <= 0x10FFFF && (code < 0xD800 || code > 0xDFFF))
                        {
                            if (code <= 0xFFFF)
                            {
                                out.append(QChar(static_cast<char16_t>(code)));
                            }
                            else
                            {
                                const char32_t cp = code;
                                out.append(QString::fromUcs4(&cp, 1));
                            }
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
