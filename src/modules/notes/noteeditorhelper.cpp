#include "noteeditorhelper.h"

#include <QByteArray>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QMetaObject>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QTextBlockFormat>
#include <QTextDocument>
#include <QTextList>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <ranges>

namespace Beacon::Notes
{
    namespace
    {
        // Distinct pixel sizes for H1-H5 headings relative to 15px body text
        constexpr std::array kHeadingPixelSizes = {0, 32, 27, 23, 19, 17};

        QStringList defaultBodyFamilies(const QTextDocument* doc)
        {
            const QFont font = doc->defaultFont();
            return font.families().isEmpty() ? QStringList{font.family()} : font.families();
        }

        // Builds a clean normal-body char format matching the document's default font
        QTextCharFormat defaultBodyCharFormat(const QTextDocument* doc)
        {
            QTextCharFormat fmt;
            fmt.setFontFamilies(defaultBodyFamilies(doc));
            fmt.setFontWeight(QFont::Normal);
            fmt.setFontItalic(false);
            fmt.setFontUnderline(false);
            fmt.setFontStrikeOut(false);
            fmt.setFontFixedPitch(false);
            fmt.setProperty(QTextFormat::FontSizeAdjustment, 0);
            if (const QFont defaultFont = doc->defaultFont(); defaultFont.pixelSize() > 0)
            {
                fmt.setProperty(QTextFormat::FontPixelSize, defaultFont.pixelSize());
            }
            else if (defaultFont.pointSizeF() > 0)
            {
                fmt.setFontPointSize(defaultFont.pointSizeF());
            }
            return fmt;
        }

        struct FormatSegment
        {
            int start{0};
            int end{0};
            QTextCharFormat format;
        };

        // Merges fmt onto cursor's selection while truly removing BackgroundBrush when requested
        // (avoids iterator invalidation by collecting segments before mutating the document)
        void applyCharFormatToRange(QTextCursor& cursor, const QTextCharFormat& fmt, const bool clearBg)
        {
            if (!cursor.hasSelection()) return;
            if (!clearBg)
            {
                cursor.mergeCharFormat(fmt);
                return;
            }

            QTextDocument* doc = cursor.document();
            const int rangeStart = cursor.selectionStart();
            const int rangeEnd = cursor.selectionEnd();

            std::vector<FormatSegment> segments;
            QTextBlock block = doc->findBlock(rangeStart);
            const QTextBlock endBlock = doc->findBlock(rangeEnd);
            while (block.isValid())
            {
                for (auto it = block.begin(); !it.atEnd(); ++it)
                {
                    const QTextFragment frag = it.fragment();
                    if (!frag.isValid()) continue;

                    const int segStart = std::max(rangeStart, frag.position());
                    const int segEnd = std::min(rangeEnd, frag.position() + frag.length());
                    if (segEnd <= segStart) continue;

                    QTextCharFormat updated = frag.charFormat();
                    updated.merge(fmt);
                    updated.clearBackground();
                    segments.push_back({.start = segStart, .end = segEnd, .format = std::move(updated)});
                }

                if (block == endBlock) break;
                block = block.next();
            }

            for (const auto& [segStart, segEnd, updated] : segments)
            {
                QTextCursor fc(doc);
                fc.setPosition(segStart);
                fc.setPosition(segEnd, QTextCursor::KeepAnchor);
                fc.setCharFormat(updated);
            }
        }

        struct RenderedBadge
        {
            QImage image;
            qreal width{0.0};
            qreal height{0.0};
        };

        QString makeBadgeUri(const QColor& fillColor, const QString& label)
        {
            const QString hex = fillColor.name(QColor::HexRgb).mid(1).toUpper();
            return QStringLiteral("beacon-badge://") + hex + QLatin1Char('/')
                + QString::fromUtf8(QUrl::toPercentEncoding(label));
        }

        bool isVideoFilePath(const QString& path)
        {
            const QString ext = QFileInfo(path).suffix().toLower();
            return ext == QLatin1StringView("mp4") || ext == QLatin1StringView("mkv")
                || ext == QLatin1StringView("webm") || ext == QLatin1StringView("mov");
        }

        QString attachmentColorFromHref(const QString& href, const QString& key)
        {
            const QUrlQuery q(QUrl(href).fragment());
            const QString raw = q.queryItemValue(key).trimmed();
            if (raw.isEmpty()) return {};
            const QString withHash = raw.startsWith(QLatin1Char('#')) ? raw : (QLatin1Char('#') + raw);
            const QColor parsed(withHash);
            return parsed.isValid() ? parsed.name(QColor::HexRgb).toUpper() : QString();
        }

        QString updateHrefColors(const QString& href,
                                 const QString& badgeColorHex,
                                 const QString& footerColorHex)
        {
            QUrl url(href);
            QUrlQuery q(url.fragment());
            // Strip legacy drag/alignment fragment keys if present
            q.removeAllQueryItems(QStringLiteral("align"));
            q.removeAllQueryItems(QStringLiteral("x"));
            q.removeAllQueryItems(QStringLiteral("color"));
            if (const QColor parsed(badgeColorHex.trimmed()); parsed.isValid())
            {
                q.addQueryItem(QStringLiteral("color"), parsed.name(QColor::HexRgb).mid(1).toUpper());
            }
            q.removeAllQueryItems(QStringLiteral("bg"));
            if (const QColor parsed(footerColorHex.trimmed()); parsed.isValid())
            {
                q.addQueryItem(QStringLiteral("bg"), parsed.name(QColor::HexRgb).mid(1).toUpper());
            }
            url.setFragment(q.isEmpty() ? QString() : q.toString(QUrl::FullyEncoded));
            return url.toString(QUrl::FullyEncoded);
        }

        bool parseAudioUri(const QString& uri, QString& outLocalPath)
        {
            constexpr QLatin1StringView prefix("beacon-audio://");
            if (!uri.startsWith(prefix)) return false;
            QString rest = uri.mid(prefix.size());
            if (rest.startsWith(QLatin1StringView("local/"))) rest = rest.mid(6);
            outLocalPath = QUrl::fromPercentEncoding(rest.toUtf8());
            return !outLocalPath.isEmpty();
        }

        // Loads an inline photo capped to natural display width with accurate HiDPI devicePixelRatio
        QImage loadNormalizedPhoto(const QString& localPath, const qreal devicePixelRatio)
        {
            QImage loaded(localPath);
            if (loaded.isNull()) return {};

            constexpr qreal kDefaultPhotoLogicalW = 353.0;
            const qreal safeDpr = std::clamp(devicePixelRatio, 1.0, 4.0);
            const qreal logicalW = std::min<qreal>(loaded.width(), kDefaultPhotoLogicalW);
            const int targetPxW = std::max(1, static_cast<int>(std::lround(logicalW * safeDpr)));
            if (loaded.width() > targetPxW)
            {
                loaded = loaded.scaledToWidth(targetPxW, Qt::SmoothTransformation);
            }
            const qreal actualDpr = std::max(1.0, static_cast<qreal>(loaded.width()) / std::max(1.0, logicalW));
            loaded = loaded.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            loaded.setDevicePixelRatio(actualDpr);
            return loaded;
        }

        bool isStandaloneAttachmentImage(const QString& name)
        {
            return name.startsWith(QLatin1StringView("beacon-audio://")) || QUrl(name).isLocalFile();
        }

        bool parseBadgeUri(const QString& uri, QColor& outFill, QString& outLabel)
        {
            constexpr QLatin1StringView prefix("beacon-badge://");
            if (!uri.startsWith(prefix)) return false;

            const QString rest = uri.mid(prefix.size());
            const qsizetype slash = rest.indexOf(QLatin1Char('/'));
            if (slash <= 0) return false;

            const QColor parsed(QLatin1Char('#') + rest.left(slash));
            const QString label = QUrl::fromPercentEncoding(rest.mid(slash + 1).toUtf8());
            if (!parsed.isValid() || label.isEmpty()) return false;

            outFill = parsed;
            outLabel = label;
            return true;
        }

        QColor blendColors(const QColor& a, const QColor& b, const qreal t)
        {
            return QColor::fromRgbF(
                static_cast<float>(a.redF() + (b.redF() - a.redF()) * t),
                static_cast<float>(a.greenF() + (b.greenF() - a.greenF()) * t),
                static_cast<float>(a.blueF() + (b.blueF() - a.blueF()) * t),
                static_cast<float>(a.alphaF() + (b.alphaF() - a.alphaF()) * t));
        }

        // Renders an editorial Paper & Ink tag badge with smooth 0..1 hover interpolation
        RenderedBadge renderNoteBadge(const QString& label, const QColor& baseColor,
                                      const bool isDarkMode, const qreal dpr, const qreal hoverT = 0.0)
        {
            const qreal scale = std::clamp(std::max(dpr, 2.0), 2.0, 4.0);
            const qreal t = std::clamp(hoverT, 0.0, 1.0);
            constexpr qreal logicalH = 22.0;
            constexpr qreal hPad = 7.5;
            constexpr qreal radius = 4.0;
            constexpr qreal borderW = 1.5;

            QFont font(QStringLiteral("Inter"));
            font.setPixelSize(12);
            font.setBold(true);
            font.setStyleStrategy(QFont::PreferAntialias);

            const QFontMetricsF fm(font);
            const qreal logicalW = std::max(28.0, std::ceil(fm.horizontalAdvance(label)) + hPad * 2.0);

            QColor fillColor;
            QColor borderColor;
            QColor textColor;
            if (isDarkMode)
            {
                const QColor lifted = blendColors(baseColor, QColor(0xF2, 0xEF, 0xEA), 0.25 + 0.06 * t);
                fillColor = QColor(lifted.red(), lifted.green(), lifted.blue(),
                                   static_cast<int>(std::lround(118.0 + 44.0 * t)));
                borderColor = QColor(lifted.red(), lifted.green(), lifted.blue(),
                                     static_cast<int>(std::lround(235.0 + 20.0 * t)));
                textColor = blendColors(baseColor, QColor(0xFF, 0xFF, 0xFF), 0.80 + 0.08 * t);
            }
            else
            {
                const QColor deepBorder = baseColor.darker(static_cast<int>(std::lround(112.0 + 16.0 * t)));
                fillColor = QColor(baseColor.red(), baseColor.green(), baseColor.blue(),
                                   static_cast<int>(std::lround(108.0 + 42.0 * t)));
                borderColor = QColor(deepBorder.red(), deepBorder.green(), deepBorder.blue(),
                                     static_cast<int>(std::lround(240.0 + 15.0 * t)));
                textColor = baseColor.lightnessF() > 0.45 ? baseColor.darker(180) : baseColor.darker(155);
            }

            QImage img(static_cast<int>(std::lround(logicalW * scale)),
                       static_cast<int>(std::lround(logicalH * scale)),
                       QImage::Format_ARGB32_Premultiplied);
            img.setDevicePixelRatio(scale);
            img.fill(Qt::transparent);

            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setRenderHint(QPainter::TextAntialiasing, true);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);

            const QRectF badgeRect(borderW * 0.5, borderW * 0.5,
                                   logicalW - borderW, logicalH - borderW);
            QPainterPath path;
            path.addRoundedRect(badgeRect, radius, radius);
            p.fillPath(path, fillColor);
            p.setPen(QPen(borderColor, borderW));
            p.drawPath(path);

            p.setFont(font);
            p.setPen(textColor);
            p.drawText(QRectF(0.0, 0.0, logicalW, logicalH), Qt::AlignCenter, label);
            p.end();

            return {.image = std::move(img), .width = logicalW, .height = logicalH};
        }

        // Renders the Paper & Ink 3D pop-out lift on an inline attachment card or image (constant bitmap size, zero tint/glow)
        QImage renderAttachmentHover(const QImage& baseImg, const bool isCardThumb,
                                     const bool isDarkMode, const qreal hoverT)
        {
            if (baseImg.isNull()) return baseImg;

            const qreal t = std::clamp(hoverT, 0.0, 1.0);
            constexpr int liftPad = 2;
            constexpr int shadowOffset = 3;
            const QColor shadowColor = isDarkMode ? QColor(0x05, 0x06, 0x07) : QColor(0x26, 0x24, 0x22);

            if (isCardThumb && baseImg.width() > shadowOffset + 8 && baseImg.height() > shadowOffset + 8)
            {
                // Matches ThumbnailGenerator geometry (shadowOffset = 3, border = 2, inner radius = 6, outer radius = 7)
                const int cardW = baseImg.width() - shadowOffset;
                const int cardH = baseImg.height() - shadowOffset;
                const qreal faceOffset = static_cast<qreal>(liftPad) * (1.0 - t);

                QImage out(baseImg.width() + liftPad, baseImg.height() + liftPad, QImage::Format_ARGB32_Premultiplied);
                out.fill(Qt::transparent);

                QPainter p(&out);
                p.setRenderHint(QPainter::Antialiasing, true);
                p.setRenderHint(QPainter::SmoothPixmapTransform, true);

                // Anchored 3D drop shadow behind the card face
                p.setPen(Qt::NoPen);
                p.setBrush(shadowColor);
                p.drawRoundedRect(QRectF(static_cast<qreal>(liftPad + shadowOffset),
                                         static_cast<qreal>(liftPad + shadowOffset),
                                         static_cast<qreal>(cardW),
                                         static_cast<qreal>(cardH)),
                                  6.0, 6.0);

                // Card face lifted smoothly up-left without any color wash or border highlight
                QPainterPath faceClip;
                faceClip.addRoundedRect(QRectF(faceOffset, faceOffset,
                                               static_cast<qreal>(cardW), static_cast<qreal>(cardH)),
                                        7.0, 7.0);
                p.setClipPath(faceClip);
                p.drawImage(QPointF(faceOffset, faceOffset), baseImg, QRect(0, 0, cardW, cardH));
                p.end();
                return out;
            }

            // Regular inline photo attachment: smooth pop-out lift with subtle emerging shadow (HiDPI-safe)
            const qreal dpr = std::max(1.0, baseImg.devicePixelRatio());
            const qreal logicalW = static_cast<qreal>(baseImg.width()) / dpr;
            const qreal logicalH = static_cast<qreal>(baseImg.height()) / dpr;
            const qreal pad = static_cast<qreal>(liftPad + shadowOffset);
            const qreal faceOffset = static_cast<qreal>(liftPad) * (1.0 - t);

            const int outPxW = std::max(1, static_cast<int>(std::ceil((logicalW + pad) * dpr)));
            const int outPxH = std::max(1, static_cast<int>(std::ceil((logicalH + pad) * dpr)));
            QImage out(outPxW, outPxH, QImage::Format_ARGB32_Premultiplied);
            out.setDevicePixelRatio(dpr);
            out.fill(Qt::transparent);

            QPainter p(&out);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);

            if (t > 0.001)
            {
                QColor emergingShadow = shadowColor;
                emergingShadow.setAlpha(static_cast<int>(std::lround((isDarkMode ? 210.0 : 140.0) * t)));
                p.setPen(Qt::NoPen);
                p.setBrush(emergingShadow);
                p.drawRoundedRect(QRectF(pad, pad, logicalW, logicalH), 4.0, 4.0);
            }

            p.drawImage(QPointF(faceOffset, faceOffset), baseImg);
            p.end();
            return out;
        }

        // Decodes legacy data:image/...;base64,... URIs on the GUI thread so QSGRenderThread never calls QNAM
        QImage decodeDataUriImage(const QString& uri)
        {
            if (!uri.startsWith(QLatin1StringView("data:image/"))) return {};
            const qsizetype marker = uri.indexOf(QLatin1StringView(";base64,"));
            if (marker < 0) return {};

            const QByteArray raw = QByteArray::fromBase64(uri.mid(marker + 8).toLatin1());
            QImage img;
            img.loadFromData(raw);
            return img.isNull() ? img : img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }

        // Resets a block's heading, list indent, and block character format back to normal body text
        void resetBlockToBody(const QTextBlock& block)
        {
            if (!block.isValid()) return;

            QTextCursor bc(block);
            if (QTextList* list = bc.currentList())
            {
                list->remove(block);
            }

            QTextBlockFormat bf = bc.blockFormat();
            bf.setHeadingLevel(0);
            bf.setIndent(0);
            bc.setBlockFormat(bf);

            QTextCharFormat bcf = bc.blockCharFormat();
            bcf.clearProperty(QTextFormat::FontSizeAdjustment);
            bcf.clearProperty(QTextFormat::FontPointSize);
            bcf.clearProperty(QTextFormat::FontPixelSize);
            bcf.setFontWeight(QFont::Normal);
            bcf.setFontItalic(false);
            bcf.setFontUnderline(false);
            bcf.setFontStrikeOut(false);
            bcf.setFontFixedPitch(false);
            bcf.clearBackground();
            bcf.setFontFamilies(defaultBodyFamilies(block.document()));
            bc.setBlockCharFormat(bcf);
        }
    } // namespace

    NoteEditorHelper::NoteEditorHelper(QObject* parent)
        : QObject(parent)
    {
        if (qGuiApp)
        {
            m_devicePixelRatio = std::clamp(qGuiApp->devicePixelRatio(), 1.0, 4.0);
        }
        m_hoverTimer.setInterval(16);
        connect(&m_hoverTimer, &QTimer::timeout, this, &NoteEditorHelper::stepHoverAnimation);

        m_statsTimer.setSingleShot(true);
        m_statsTimer.setInterval(120);
        connect(&m_statsTimer, &QTimer::timeout, this, &NoteEditorHelper::refreshStats);
    }

    // --- Document & Cursor Plumbing ---

    void NoteEditorHelper::setDocument(QQuickTextDocument* document)
    {
        if (m_document == document) return;

        if (const QTextDocument* oldDoc = textDocument())
        {
            static_cast<void>(oldDoc->disconnect(this));
        }

        clearPendingFormat();
        clearFind();
        ++m_loadGeneration;
        m_noteMentionDismissedPos = -1;
        m_hoverTimer.stop();
        m_linkHoverProgress.clear();
        m_baseAttachmentImages.clear();
        if (!m_hoveredLink.isEmpty())
        {
            m_hoveredLink.clear();
            emit hoveredLinkChanged();
        }
        m_document = document;

        if (const QTextDocument* newDoc = textDocument())
        {
            connect(newDoc, &QTextDocument::contentsChange, this, &NoteEditorHelper::onContentsChange);
            connect(newDoc, &QTextDocument::contentsChanged, this, &NoteEditorHelper::onContentsChanged);
        }

        syncUndoRedoCounters();
        emit documentChanged();

        refreshFormatState();
        refreshStats();
        updateNoteMentionState();
        refreshVoiceNotes();
    }

    void NoteEditorHelper::setCursorPosition(const int position)
    {
        if (m_cursorPosition == position) return;
        m_cursorPosition = position;
        if (m_hasPendingFormat && m_cursorPosition != m_pendingPos)
        {
            clearPendingFormat();
        }
        emit cursorPositionChanged();
        refreshFormatState();
        updateNoteMentionState();
    }

    void NoteEditorHelper::setSelectionStart(const int start)
    {
        if (m_selectionStart == start) return;
        m_selectionStart = start;
        if (m_selectionStart != m_selectionEnd)
        {
            clearPendingFormat();
        }
        emit selectionChanged();
        refreshFormatState();
        updateNoteMentionState();
    }

    void NoteEditorHelper::setSelectionEnd(const int end)
    {
        if (m_selectionEnd == end) return;
        m_selectionEnd = end;
        if (m_selectionStart != m_selectionEnd)
        {
            clearPendingFormat();
        }
        emit selectionChanged();
        refreshFormatState();
        updateNoteMentionState();
    }

    void NoteEditorHelper::setLoading(const bool loading)
    {
        if (m_loading == loading) return;
        m_loading = loading;
        if (m_loading)
        {
            ++m_loadGeneration;
            m_noteMentionDismissedPos = -1;
            m_hoverTimer.stop();
            m_linkHoverProgress.clear();
            m_baseAttachmentImages.clear();
            if (!m_hoveredLink.isEmpty())
            {
                m_hoveredLink.clear();
                emit hoveredLinkChanged();
            }
            if (m_noteMentionActive || !m_noteMentionQuery.isEmpty() || m_noteMentionStartPos != -1)
            {
                m_noteMentionActive = false;
                m_noteMentionQuery.clear();
                m_mentionTrigger.clear();
                m_noteMentionStartPos = -1;
                emit noteMentionChanged();
            }
        }
        clearPendingFormat();
        emit loadingChanged();

        if (!m_loading)
        {
            syncUndoRedoCounters();
            loadDocumentImagesInternal(m_isDarkMode, m_devicePixelRatio, false);
            if (QTextDocument* doc = textDocument())
            {
                doc->clearUndoRedoStacks();
            }
            syncUndoRedoCounters();
            refreshFormatState();
            refreshStats();
            updateNoteMentionState();
        }
    }

    void NoteEditorHelper::setViewportWidth(const qreal width)
    {
        const qreal clamped = std::max(0.0, width);
        if (qFuzzyCompare(m_viewportWidth, clamped)) return;
        m_viewportWidth = clamped;
        emit viewportWidthChanged();

        if (!m_loading && textDocument() && normalizeAttachmentBlocks())
        {
            QTextDocument* doc = textDocument();
            const int len = doc->characterCount();
            m_applyingPending = true;
            doc->markContentsDirty(0, len);
            emit doc->contentsChange(0, len, len);
            m_applyingPending = false;
            refreshVoiceNotes();
        }
    }

    bool NoteEditorHelper::normalizeAttachmentBlocks()
    {
        QTextDocument* doc = textDocument();
        if (!doc) return false;

        struct BlockTarget
        {
            int blockPos{0};
            bool removeFromList{false};
        };
        struct SizeTarget
        {
            int start{0};
            int end{0};
            QTextImageFormat fmt;
        };
        std::vector<BlockTarget> blockTargets;
        std::vector<SizeTarget> sizeTargets;

        const qreal maxAllowedW = m_viewportWidth > 0.0 ? std::max(120.0, m_viewportWidth - 8.0) : 0.0;

        for (QTextBlock block = doc->begin(); block.isValid(); block = block.next())
        {
            bool hasLocalAttachment = false;
            bool hasOtherContent = false;

            for (auto it = block.begin(); !it.atEnd(); ++it)
            {
                const QTextFragment frag = it.fragment();
                if (!frag.isValid()) continue;

                const QTextCharFormat cf = frag.charFormat();
                if (cf.isImageFormat())
                {
                    QTextImageFormat imgFmt = cf.toImageFormat();
                    const QString imgName = imgFmt.name();
                    if (isStandaloneAttachmentImage(imgName))
                    {
                        hasLocalAttachment = true;

                        // Auto-fit wide image/card attachments cleanly within the current section width
                        if (maxAllowedW > 0.0 && !imgName.startsWith(QLatin1StringView("beacon-audio://")))
                        {
                            if (const auto baseIt = m_baseAttachmentImages.constFind(imgName);
                                baseIt != m_baseAttachmentImages.constEnd() && !baseIt->isNull())
                            {
                                const bool isCardThumb = imgName.endsWith(QLatin1StringView(".thumb.png"),
                                                                          Qt::CaseInsensitive);
                                const qreal dprVal = std::max(1.0, baseIt->devicePixelRatio());
                                const qreal padW = isCardThumb ? 2.0 : 5.0;
                                const qreal padH = isCardThumb ? 2.0 : 5.0;
                                const qreal natW = (static_cast<qreal>(baseIt->width()) / dprVal) + padW;
                                const qreal natH = (static_cast<qreal>(baseIt->height()) / dprVal) + padH;
                                if (natW > 0.0 && natH > 0.0)
                                {
                                    const qreal targetW = std::min(natW, maxAllowedW);
                                    const qreal targetH = natH * (targetW / natW);
                                    const bool currentlyExplicit = imgFmt.width() > 0.0;
                                    const qreal curW = currentlyExplicit ? imgFmt.width() : natW;
                                    if (std::abs(curW - targetW) >= 1.5)
                                    {
                                        imgFmt.setWidth(std::floor(targetW));
                                        imgFmt.setHeight(std::floor(targetH));
                                        sizeTargets.push_back({
                                            .start = frag.position(),
                                            .end = frag.position() + frag.length(),
                                            .fmt = imgFmt
                                        });
                                    }
                                }
                            }
                        }
                    }
                    else
                    {
                        hasOtherContent = true;
                    }
                }
                else
                {
                    const QString t = frag.text();
                    for (const QChar ch : t)
                    {
                        if (!ch.isSpace() && ch != QChar::LineSeparator)
                        {
                            hasOtherContent = true;
                            break;
                        }
                    }
                }
            }

            if (!hasLocalAttachment || hasOtherContent) continue;

            const QTextBlockFormat curBf = block.blockFormat();
            const bool inList = block.textList() != nullptr;
            const bool needsUpdate = inList
                || curBf.alignment() != Qt::AlignLeft
                || curBf.leftMargin() > 0.5
                || curBf.indent() != 0
                || !qFuzzyCompare(curBf.topMargin(), 8.0)
                || !qFuzzyCompare(curBf.bottomMargin(), 8.0);

            if (needsUpdate)
            {
                blockTargets.push_back({.blockPos = block.position(), .removeFromList = inList});
            }
        }

        if (blockTargets.empty() && sizeTargets.empty()) return false;

        m_applyingPending = true;
        QTextCursor cursor(doc);
        cursor.beginEditBlock();
        for (const auto& [blockPos, removeFromList] : blockTargets)
        {
            cursor.setPosition(blockPos);
            if (removeFromList)
            {
                if (QTextList* list = cursor.currentList())
                {
                    list->remove(cursor.block());
                }
            }
            QTextBlockFormat bf = cursor.blockFormat();
            bf.setAlignment(Qt::AlignLeft);
            bf.setIndent(0);
            bf.setTextIndent(0.0);
            bf.setLeftMargin(0.0);
            bf.setTopMargin(8.0);
            bf.setBottomMargin(8.0);
            cursor.setBlockFormat(bf);
        }
        for (const auto& [start, end, fmt] : sizeTargets)
        {
            cursor.setPosition(start);
            cursor.setPosition(end, QTextCursor::KeepAnchor);
            cursor.setCharFormat(fmt);
        }
        cursor.endEditBlock();
        m_applyingPending = false;
        syncUndoRedoCounters();
        return true;
    }

    void NoteEditorHelper::setHoveredLink(const QString& link)
    {
        if (m_hoveredLink == link) return;
        const QString prevLink = m_hoveredLink;
        m_hoveredLink = link;
        emit hoveredLinkChanged();

        QTextDocument* doc = textDocument();
        if (!doc || m_loading) return;

        auto hasRenderableImageForLink = [doc](const QString& target) -> bool {
            if (target.isEmpty()) return false;
            for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
            {
                for (auto it = b.begin(); !it.atEnd(); ++it)
                {
                    const QTextCharFormat cf = it.fragment().charFormat();
                    if (cf.isImageFormat() && cf.anchorHref() == target
                        && !cf.toImageFormat().name().startsWith(QLatin1StringView("beacon-audio://")))
                    {
                        return true;
                    }
                }
            }
            return false;
        };

        if (!prevLink.isEmpty() && !m_linkHoverProgress.contains(prevLink) && hasRenderableImageForLink(prevLink))
        {
            m_linkHoverProgress.insert(prevLink, 1.0);
        }
        if (!m_hoveredLink.isEmpty() && !m_linkHoverProgress.contains(m_hoveredLink) && hasRenderableImageForLink(m_hoveredLink))
        {
            m_linkHoverProgress.insert(m_hoveredLink, 0.0);
        }

        if (!m_linkHoverProgress.isEmpty() && !m_hoverTimer.isActive())
        {
            m_hoverElapsed.restart();
            m_hoverTimer.start();
            stepHoverAnimation();
        }
    }

    void NoteEditorHelper::stepHoverAnimation()
    {
        QTextDocument* doc = textDocument();
        if (!doc || m_loading || m_linkHoverProgress.isEmpty())
        {
            m_hoverTimer.stop();
            return;
        }

        constexpr qreal fadeDurationMs = 180.0;
        const qreal dt = std::clamp(static_cast<qreal>(m_hoverElapsed.restart()) / fadeDurationMs, 0.04, 1.0);

        bool anyAnimating = false;
        QStringList toRemove;
        QHash<QString, qreal> easedByLink;

        for (auto it = m_linkHoverProgress.begin(); it != m_linkHoverProgress.end(); ++it)
        {
            const bool isTargetHovered = !m_hoveredLink.isEmpty() && it.key() == m_hoveredLink;
            const qreal target = isTargetHovered ? 1.0 : 0.0;
            qreal raw = it.value();

            if (raw < target)
            {
                raw = std::min(target, raw + dt);
            }
            else if (raw > target)
            {
                raw = std::max(target, raw - dt);
            }
            it.value() = raw;

            const qreal eased = isTargetHovered
                ? (1.0 - std::pow(1.0 - raw, 3.0))
                : std::pow(raw, 3.0);
            easedByLink.insert(it.key(), eased);

            if (!qFuzzyCompare(raw, target))
            {
                anyAnimating = true;
            }
            else if (!isTargetHovered)
            {
                toRemove.append(it.key());
            }
        }

        int dirtyStart = -1;
        int dirtyEnd = -1;

        for (QTextBlock block = doc->begin(); block.isValid(); block = block.next())
        {
            for (auto it = block.begin(); !it.atEnd(); ++it)
            {
                const QTextFragment frag = it.fragment();
                if (!frag.isValid()) continue;

                const QTextCharFormat cf = frag.charFormat();
                if (!cf.isImageFormat()) continue;

                const QString href = cf.anchorHref();
                const auto easedIt = easedByLink.constFind(href);
                if (easedIt == easedByLink.constEnd()) continue;

                const QString name = cf.toImageFormat().name();
                const QUrl url(name);
                QImage img;
                QColor fill;
                QString label;
                if (parseBadgeUri(name, fill, label))
                {
                    img = renderNoteBadge(label, fill, m_isDarkMode, m_devicePixelRatio, easedIt.value()).image;
                }
                else if (url.isLocalFile())
                {
                    const bool isCardThumb = name.endsWith(QLatin1StringView(".thumb.png"), Qt::CaseInsensitive);
                    auto baseIt = m_baseAttachmentImages.find(name);
                    if (baseIt == m_baseAttachmentImages.end())
                    {
                        QImage loaded = isCardThumb
                            ? QImage(url.toLocalFile()).convertToFormat(QImage::Format_ARGB32_Premultiplied)
                            : loadNormalizedPhoto(url.toLocalFile(), m_devicePixelRatio);
                        if (!loaded.isNull())
                        {
                            baseIt = m_baseAttachmentImages.insert(name, loaded);
                        }
                    }
                    if (baseIt != m_baseAttachmentImages.end())
                    {
                        img = renderAttachmentHover(baseIt.value(), isCardThumb, m_isDarkMode, easedIt.value());
                    }
                }

                if (!img.isNull())
                {
                    doc->addResource(QTextDocument::ImageResource, url, img);
                    const int start = frag.position();
                    const int end = start + frag.length();
                    dirtyStart = dirtyStart < 0 ? start : std::min(dirtyStart, start);
                    dirtyEnd = std::max(dirtyEnd, end);
                }
            }
        }

        for (const QString& key : toRemove)
        {
            m_linkHoverProgress.remove(key);
        }
        if (!anyAnimating)
        {
            m_hoverTimer.stop();
        }

        if (dirtyStart >= 0 && dirtyEnd > dirtyStart)
        {
            const int len = dirtyEnd - dirtyStart;
            m_applyingPending = true;
            doc->markContentsDirty(dirtyStart, len);
            emit doc->contentsChange(dirtyStart, len, len);
            m_applyingPending = false;
        }
    }

    QTextDocument* NoteEditorHelper::textDocument() const
    {
        return m_document ? m_document->textDocument() : nullptr;
    }

    QTextCursor NoteEditorHelper::activeCursor() const
    {
        QTextDocument* doc = textDocument();
        if (!doc) return {};

        QTextCursor cursor(doc);
        const int maxPos = std::max(0, doc->characterCount() - 1);

        if (m_selectionStart != m_selectionEnd)
        {
            cursor.setPosition(std::clamp(m_selectionStart, 0, maxPos));
            cursor.setPosition(std::clamp(m_selectionEnd, 0, maxPos), QTextCursor::KeepAnchor);
        }
        else
        {
            cursor.setPosition(std::clamp(m_cursorPosition, 0, maxPos));
        }

        return cursor;
    }

    void NoteEditorHelper::clearPendingFormat()
    {
        m_hasPendingFormat = false;
        m_pendingClearBg = false;
        m_pendingPos = -1;
        m_pendingFormat = QTextCharFormat();
    }

    void NoteEditorHelper::syncUndoRedoCounters()
    {
        if (const QTextDocument* doc = textDocument())
        {
            m_lastUndoSteps = doc->availableUndoSteps();
            m_lastRedoSteps = doc->availableRedoSteps();
        }
        else
        {
            m_lastUndoSteps = 0;
            m_lastRedoSteps = 0;
        }
    }

    // --- GUI-Thread Image & Badge Preloading (Prevents QSGRenderThread QNAM Parenting) ---

    void NoteEditorHelper::prepareHtmlImages(const QString& html, const bool isDarkMode, const qreal dpr)
    {
        QTextDocument* doc = textDocument();
        if (!doc || html.isEmpty()) return;

        m_isDarkMode = isDarkMode;
        if (dpr > 0.0) m_devicePixelRatio = std::clamp(dpr, 1.0, 4.0);

        // Pre-register custom beacon-badge:// and beacon-audio:// resources BEFORE TextArea parses HTML
        // so QQuickTextEdit never falls back to QNetworkAccessManager ("Protocol beacon-badge is unknown")
        auto preRegisterScheme = [&](const QLatin1StringView scheme) {
            qsizetype pos = 0;
            while ((pos = html.indexOf(scheme, pos, Qt::CaseSensitive)) >= 0)
            {
                qsizetype end = pos + scheme.size();
                while (end < html.size())
                {
                    const QChar ch = html[end];
                    if (ch == QLatin1Char('"') || ch == QLatin1Char('\'') || ch.isSpace() || ch == QLatin1Char('>'))
                    {
                        break;
                    }
                    ++end;
                }
                const QString uri = html.mid(pos, end - pos);
                pos = end;
                if (uri.isEmpty()) continue;

                const QUrl url(uri);
                QColor fill;
                QString label;
                QString audioPath;
                if (parseBadgeUri(uri, fill, label))
                {
                    const QImage img = renderNoteBadge(label, fill, m_isDarkMode, m_devicePixelRatio, 0.0).image;
                    if (!img.isNull()) doc->addResource(QTextDocument::ImageResource, url, img);
                }
                else if (parseAudioUri(uri, audioPath))
                {
                    QImage placeholder(356, 74, QImage::Format_ARGB32_Premultiplied);
                    placeholder.fill(Qt::transparent);
                    doc->addResource(QTextDocument::ImageResource, url, placeholder);
                }
            }
        };

        preRegisterScheme(QLatin1StringView("beacon-badge://"));
        preRegisterScheme(QLatin1StringView("beacon-audio://"));
    }

    void NoteEditorHelper::preloadDocumentImages(const bool isDarkMode, const qreal dpr)
    {
        loadDocumentImagesInternal(isDarkMode, dpr, false);
    }

    void NoteEditorHelper::reloadDocumentImages(const bool isDarkMode, const qreal dpr)
    {
        loadDocumentImagesInternal(isDarkMode, dpr, true);
    }

    void NoteEditorHelper::loadDocumentImagesInternal(const bool isDarkMode, const qreal dpr, const bool forceReload)
    {
        const qreal clampedDpr = dpr > 0.0 ? std::clamp(dpr, 1.0, 4.0) : m_devicePixelRatio;
        const bool effectiveForceReload = forceReload
            || (m_isDarkMode != isDarkMode)
            || !qFuzzyCompare(m_devicePixelRatio, clampedDpr);
        m_isDarkMode = isDarkMode;
        m_devicePixelRatio = clampedDpr;

        QTextDocument* doc = textDocument();
        if (!doc) return;

        bool anyLoaded = false;
        bool anyLayoutUpdated = false;

        // Split legacy <br> (\u2028) line separators around standalone local file:// attachments on initial load
        if (!forceReload)
        {
            std::vector<int> splitPositions;
            for (QTextBlock block = doc->begin(); block.isValid(); block = block.next())
            {
                const QString text = block.text();
                if (!text.contains(QChar::LineSeparator)) continue;

                for (auto it = block.begin(); !it.atEnd(); ++it)
                {
                    const QTextFragment frag = it.fragment();
                    if (!frag.isValid()) continue;

                    const QTextCharFormat cf = frag.charFormat();
                    if (!cf.isImageFormat()) continue;
                    if (!QUrl(cf.toImageFormat().name()).isLocalFile()) continue;

                    const int offset = frag.position() - block.position();
                    if (offset > 0 && text[offset - 1] == QChar::LineSeparator)
                    {
                        splitPositions.push_back(frag.position() - 1);
                    }
                    const int afterOffset = offset + frag.length();
                    if (afterOffset < text.size() && text[afterOffset] == QChar::LineSeparator)
                    {
                        splitPositions.push_back(block.position() + afterOffset);
                    }
                }
            }

            if (!splitPositions.empty())
            {
                std::ranges::sort(splitPositions);
                splitPositions.erase(std::ranges::unique(splitPositions).begin(), splitPositions.end());

                m_applyingPending = true;
                QTextCursor splitCursor(doc);
                splitCursor.beginEditBlock();
                for (const int pos : splitPositions | std::views::reverse)
                {
                    splitCursor.setPosition(pos);
                    splitCursor.setPosition(pos + 1, QTextCursor::KeepAnchor);
                    splitCursor.insertBlock();
                }
                splitCursor.endEditBlock();
                m_applyingPending = false;
                anyLayoutUpdated = true;
            }
        }

        for (QTextBlock block = doc->begin(); block.isValid(); block = block.next())
        {
            for (auto it = block.begin(); !it.atEnd(); ++it)
            {
                const QTextFragment frag = it.fragment();
                if (!frag.isValid()) continue;

                const QTextCharFormat cf = frag.charFormat();
                if (!cf.isImageFormat()) continue;

                const QString name = cf.toImageFormat().name();
                if (name.isEmpty()) continue;

                const QUrl url(name);
                if (!effectiveForceReload && !doc->resource(QTextDocument::ImageResource, url).isNull())
                {
                    continue;
                }

                QImage img;
                QColor fill;
                QString label;
                QString audioPath;
                if (parseBadgeUri(name, fill, label))
                {
                    const qreal hoverT = m_linkHoverProgress.value(cf.anchorHref(),
                        (!m_hoveredLink.isEmpty() && cf.anchorHref() == m_hoveredLink) ? 1.0 : 0.0);
                    img = renderNoteBadge(label, fill, m_isDarkMode, m_devicePixelRatio, hoverT).image;
                }
                else if (parseAudioUri(name, audioPath))
                {
                    // Transparent placeholder sized exactly to the live QML VoiceNotePlayerCard overlay
                    const int pw = std::max(120, static_cast<int>(std::lround(cf.toImageFormat().width() > 0.0 ? cf.toImageFormat().width() : 356.0)));
                    const int ph = std::max(48, static_cast<int>(std::lround(cf.toImageFormat().height() > 0.0 ? cf.toImageFormat().height() : 74.0)));
                    img = QImage(pw, ph, QImage::Format_ARGB32_Premultiplied);
                    img.fill(Qt::transparent);
                }
                else if (name.startsWith(QLatin1StringView("data:image/")))
                {
                    img = decodeDataUriImage(name);
                }
                else if (url.isLocalFile())
                {
                    const bool isCardThumb = name.endsWith(QLatin1StringView(".thumb.png"), Qt::CaseInsensitive);
                    QImage loaded = isCardThumb
                        ? QImage(url.toLocalFile()).convertToFormat(QImage::Format_ARGB32_Premultiplied)
                        : loadNormalizedPhoto(url.toLocalFile(), m_devicePixelRatio);
                    if (!loaded.isNull())
                    {
                        m_baseAttachmentImages.insert(name, loaded);
                        const qreal hoverT = m_linkHoverProgress.value(cf.anchorHref(),
                            (!m_hoveredLink.isEmpty() && cf.anchorHref() == m_hoveredLink) ? 1.0 : 0.0);
                        img = renderAttachmentHover(loaded, isCardThumb, m_isDarkMode, hoverT);
                    }
                }

                if (!img.isNull())
                {
                    doc->addResource(QTextDocument::ImageResource, url, img);
                    anyLoaded = true;
                }
            }
        }

        // Normalize attachment blocks (clean flush-left layout, auto-fitted to current section width)
        if (normalizeAttachmentBlocks())
        {
            anyLayoutUpdated = true;
        }

        if (anyLoaded || anyLayoutUpdated)
        {
            const int len = doc->characterCount();
            m_applyingPending = true;
            doc->markContentsDirty(0, len);
            emit doc->contentsChange(0, len, len);
            m_applyingPending = false;
        }
        refreshVoiceNotes();
    }

    void NoteEditorHelper::refreshVoiceNotes()
    {
        QVariantList nextList;
        if (const QTextDocument* doc = textDocument())
        {
            for (QTextBlock block = doc->begin(); block.isValid(); block = block.next())
            {
                for (auto it = block.begin(); !it.atEnd(); ++it)
                {
                    const QTextFragment frag = it.fragment();
                    if (!frag.isValid()) continue;

                    const QTextCharFormat cf = frag.charFormat();
                    if (!cf.isImageFormat()) continue;

                    QString audioPath;
                    const QTextImageFormat imgFmt = cf.toImageFormat();
                    if (!parseAudioUri(imgFmt.name(), audioPath)) continue;

                    QString displayName = QFileInfo(audioPath).fileName();
                    if (const qsizetype under = displayName.indexOf(QLatin1Char('_')); under == 36)
                    {
                        displayName = displayName.mid(under + 1);
                    }

                    const QString href = cf.anchorHref();
                    QVariantMap entry;
                    entry.insert(QStringLiteral("pos"), frag.position());
                    entry.insert(QStringLiteral("endPos"), frag.position() + frag.length());
                    entry.insert(QStringLiteral("blockPos"), block.position());
                    entry.insert(QStringLiteral("filePath"), audioPath);
                    entry.insert(QStringLiteral("fileName"), displayName);
                    entry.insert(QStringLiteral("href"), href);
                    entry.insert(QStringLiteral("badgeColor"), attachmentColorFromHref(href, QStringLiteral("color")));
                    entry.insert(QStringLiteral("footerColor"), attachmentColorFromHref(href, QStringLiteral("bg")));
                    entry.insert(QStringLiteral("width"), imgFmt.width() > 0.0 ? imgFmt.width() : 356.0);
                    entry.insert(QStringLiteral("height"), imgFmt.height() > 0.0 ? imgFmt.height() : 74.0);
                    nextList.append(entry);
                }
            }
        }

        if (m_voiceNotes != nextList)
        {
            m_voiceNotes = std::move(nextList);
            emit voiceNotesChanged();
        }
    }

    void NoteEditorHelper::onContentsChange(const int position, const int charsRemoved, const int charsAdded)
    {
        if (m_applyingPending || m_loading)
        {
            if (m_loading) clearPendingFormat();
            syncUndoRedoCounters();
            return;
        }

        const QTextDocument* doc = textDocument();
        if (!doc) return;

        // Detect Undo / Redo so we never mutate the document and wipe the Redo stack
        const int undoSteps = doc->availableUndoSteps();
        const int redoSteps = doc->availableRedoSteps();
        const bool isUndoOrRedo = redoSteps > m_lastRedoSteps
            || (redoSteps < m_lastRedoSteps && undoSteps > m_lastUndoSteps);
        m_lastUndoSteps = undoSteps;
        m_lastRedoSteps = redoSteps;
        if (isUndoOrRedo)
        {
            clearPendingFormat();
            return;
        }

        // Clearing the entire document resets ghost heading/inline formatting on block 0
        if (charsRemoved > 0 && doc->characterCount() <= 1)
        {
            clearPendingFormat();
            QPointer docPtr = textDocument();
            const quint64 gen = m_loadGeneration;
            QMetaObject::invokeMethod(
                this,
                [this, docPtr, gen]
                {
                    if (m_loading || gen != m_loadGeneration || !docPtr || docPtr != textDocument()
                        || docPtr->characterCount() > 1)
                    {
                        return;
                    }
                    const QTextBlock first = docPtr->firstBlock();
                    if (!first.isValid()) return;

                    m_applyingPending = true;
                    QTextCursor cursor(first);
                    cursor.joinPreviousEditBlock();
                    resetBlockToBody(first);
                    cursor.endEditBlock();
                    m_applyingPending = false;
                    syncUndoRedoCounters();

                    m_pendingFormat = defaultBodyCharFormat(docPtr);
                    m_pendingClearBg = true;
                    m_hasPendingFormat = true;
                    m_pendingPos = 0;

                    refreshFormatState();
                    emit contentEdited();
                },
                Qt::QueuedConnection);
            return;
        }

        // Pressing Enter at the end of a heading starts the new empty line as normal body text
        if (charsRemoved == 0 && charsAdded == 1 && doc->characterAt(position) == QChar::ParagraphSeparator)
        {
            const QTextBlock prevBlock = doc->findBlock(position);
            if (const QTextBlock nextBlock = doc->findBlock(position + 1);
                prevBlock.isValid() && nextBlock.isValid()
                && prevBlock.blockFormat().headingLevel() > 0
                && nextBlock.blockFormat().headingLevel() > 0
                && nextBlock.length() <= 1)
            {
                clearPendingFormat();
                QPointer docPtr = textDocument();
                const quint64 gen = m_loadGeneration;
                const int nextBlockPos = position + 1;
                QMetaObject::invokeMethod(
                    this,
                    [this, docPtr, gen, nextBlockPos]
                    {
                        if (m_loading || gen != m_loadGeneration || !docPtr || docPtr != textDocument()) return;
                        const QTextBlock block = docPtr->findBlock(nextBlockPos);
                        if (!block.isValid() || block.length() > 1) return;

                        m_applyingPending = true;
                        QTextCursor cursor(block);
                        cursor.joinPreviousEditBlock();
                        resetBlockToBody(block);
                        cursor.endEditBlock();
                        m_applyingPending = false;
                        syncUndoRedoCounters();

                        m_pendingFormat = defaultBodyCharFormat(docPtr);
                        m_pendingClearBg = true;
                        m_hasPendingFormat = true;
                        m_pendingPos = nextBlockPos;

                        refreshFormatState();
                        emit contentEdited();
                    },
                    Qt::QueuedConnection);
                return;
            }
        }

        if (m_hasPendingFormat && charsAdded > 0 && position == m_pendingPos)
        {
            const QTextCharFormat pending = m_pendingFormat;
            const bool pendingClearBg = m_pendingClearBg;
            clearPendingFormat();

            QPointer docPtr = textDocument();
            const quint64 gen = m_loadGeneration;
            QMetaObject::invokeMethod(
                this,
                [this, docPtr, gen, position, charsAdded, pending, pendingClearBg]
                {
                    if (m_loading || gen != m_loadGeneration || !docPtr || docPtr != textDocument()) return;
                    const int maxPos = std::max(0, docPtr->characterCount() - 1);
                    const int start = std::clamp(position, 0, maxPos);
                    const int end = std::clamp(position + charsAdded, 0, maxPos);
                    if (end <= start) return;

                    m_applyingPending = true;
                    QTextCursor cursor(docPtr);
                    cursor.setPosition(start);
                    cursor.setPosition(end, QTextCursor::KeepAnchor);
                    cursor.joinPreviousEditBlock();
                    applyCharFormatToRange(cursor, pending, pendingClearBg);
                    cursor.endEditBlock();
                    m_applyingPending = false;
                    syncUndoRedoCounters();

                    refreshFormatState();
                    emit contentEdited();
                },
                Qt::QueuedConnection);
        }
        else if (charsRemoved > 0 || charsAdded > 0)
        {
            clearPendingFormat();
        }
    }

    void NoteEditorHelper::onContentsChanged()
    {
        if (m_applyingPending || m_loading) return;

        syncUndoRedoCounters();
        refreshFormatState();
        m_statsTimer.start();
        updateNoteMentionState();
        refreshVoiceNotes();

        if (!m_findQuery.isEmpty())
        {
            rebuildFindMatches();
            if (m_findMatches.empty())
            {
                m_findCurrentIndex = 0;
            }
            else if (m_findCurrentIndex <= 0 || m_findCurrentIndex > static_cast<int>(m_findMatches.size()))
            {
                m_findCurrentIndex = std::clamp(m_findCurrentIndex, 1, static_cast<int>(m_findMatches.size()));
            }
            emit findStateChanged();
        }
    }

    void NoteEditorHelper::refreshFormatState()
    {
        bool newBold = false;
        bool newItalic = false;
        bool newUnderline = false;
        bool newStrikeout = false;
        bool newInlineCode = false;
        bool newHighlighted = false;
        int newHeadingLevel = 0;
        int newListStyle = 0;

        if (const QTextCursor cursor = activeCursor(); !cursor.isNull())
        {
            QTextCharFormat cf = cursor.charFormat();
            if (m_hasPendingFormat && !cursor.hasSelection() && m_cursorPosition == m_pendingPos)
            {
                cf.merge(m_pendingFormat);
                if (m_pendingClearBg)
                {
                    cf.clearBackground();
                }
            }

            newBold = cf.fontWeight() >= QFont::Bold;
            newItalic = cf.fontItalic();
            newUnderline = cf.fontUnderline();
            newStrikeout = cf.fontStrikeOut();
            newInlineCode = cf.fontFixedPitch();
            newHighlighted = !newInlineCode
                && cf.background().style() != Qt::NoBrush
                && cf.background().color().alpha() > 0;
            const QTextBlock fmtBlock = cursor.document()->findBlock(cursor.selectionStart());
            newHeadingLevel = fmtBlock.isValid()
                ? fmtBlock.blockFormat().headingLevel()
                : cursor.blockFormat().headingLevel();

            const QTextList* list = cursor.currentList();
            if (!list && fmtBlock.isValid())
            {
                list = fmtBlock.textList();
            }
            if (list)
            {
                if (const auto style = list->format().style(); style == QTextListFormat::ListDisc)
                {
                    newListStyle = 1;
                }
                else if (style == QTextListFormat::ListDecimal)
                {
                    newListStyle = 2;
                }
            }
        }

        if (m_bold != newBold || m_italic != newItalic || m_underline != newUnderline
            || m_strikeout != newStrikeout || m_inlineCode != newInlineCode
            || m_highlighted != newHighlighted || m_headingLevel != newHeadingLevel
            || m_listStyle != newListStyle)
        {
            m_bold = newBold;
            m_italic = newItalic;
            m_underline = newUnderline;
            m_strikeout = newStrikeout;
            m_inlineCode = newInlineCode;
            m_highlighted = newHighlighted;
            m_headingLevel = newHeadingLevel;
            m_listStyle = newListStyle;
            emit formatStateChanged();
        }
    }

    // --- Inline Character Formatting ---

    void NoteEditorHelper::applyInlineFormat(const QTextCharFormat& fmt, const bool clearBackground)
    {
        QTextCursor cursor = activeCursor();
        if (cursor.isNull()) return;

        // If no selection, format the surrounding word only when the caret sits strictly inside it
        if (!cursor.hasSelection())
        {
            QTextCursor wordCursor = cursor;
            wordCursor.select(QTextCursor::WordUnderCursor);
            if (!wordCursor.selectedText().trimmed().isEmpty()
                && cursor.position() > wordCursor.selectionStart()
                && cursor.position() < wordCursor.selectionEnd())
            {
                cursor = wordCursor;
            }
        }

        bool modifiedDocument = false;
        if (cursor.hasSelection())
        {
            clearPendingFormat();
            m_applyingPending = true;
            cursor.beginEditBlock();
            applyCharFormatToRange(cursor, fmt, clearBackground);
            cursor.endEditBlock();
            m_applyingPending = false;
            syncUndoRedoCounters();
            modifiedDocument = true;
        }
        else
        {
            if (cursor.block().length() <= 1)
            {
                m_applyingPending = true;
                if (clearBackground)
                {
                    QTextCharFormat bcf = cursor.blockCharFormat();
                    bcf.merge(fmt);
                    bcf.clearBackground();
                    cursor.setBlockCharFormat(bcf);
                }
                else
                {
                    cursor.mergeBlockCharFormat(fmt);
                }
                m_applyingPending = false;
                syncUndoRedoCounters();
            }

            if (!m_hasPendingFormat || m_pendingPos != m_cursorPosition)
            {
                m_pendingFormat = fmt;
                m_pendingClearBg = clearBackground;
            }
            else
            {
                m_pendingFormat.merge(fmt);
                if (clearBackground)
                {
                    m_pendingFormat.clearBackground();
                    m_pendingClearBg = true;
                }
                else if (fmt.hasProperty(QTextFormat::BackgroundBrush))
                {
                    m_pendingClearBg = false;
                }
            }
            m_hasPendingFormat = true;
            m_pendingPos = m_cursorPosition;
        }

        refreshFormatState();
        if (modifiedDocument)
        {
            emit contentEdited();
        }
        emit focusEditorRequested();
    }

    void NoteEditorHelper::toggleBold()
    {
        QTextCharFormat fmt;
        fmt.setFontWeight(m_bold ? QFont::Normal : QFont::Bold);
        applyInlineFormat(fmt);
    }

    void NoteEditorHelper::toggleItalic()
    {
        QTextCharFormat fmt;
        fmt.setFontItalic(!m_italic);
        applyInlineFormat(fmt);
    }

    void NoteEditorHelper::toggleUnderline()
    {
        QTextCharFormat fmt;
        fmt.setFontUnderline(!m_underline);
        applyInlineFormat(fmt);
    }

    void NoteEditorHelper::toggleStrikeout()
    {
        QTextCharFormat fmt;
        fmt.setFontStrikeOut(!m_strikeout);
        applyInlineFormat(fmt);
    }

    void NoteEditorHelper::toggleInlineCode(const QColor& bgColor)
    {
        const QTextDocument* doc = textDocument();
        if (!doc) return;

        QTextCharFormat fmt;
        bool clearBg = false;
        if (!m_inlineCode)
        {
            fmt.setFontFamilies({QStringLiteral("JetBrains Mono")});
            fmt.setFontFixedPitch(true);
            fmt.setBackground(bgColor);
        }
        else
        {
            fmt.setFontFamilies(defaultBodyFamilies(doc));
            fmt.setFontFixedPitch(false);
            clearBg = true;
        }

        applyInlineFormat(fmt, clearBg);
    }

    void NoteEditorHelper::toggleHighlight(const QColor& highlightColor)
    {
        const QTextDocument* doc = textDocument();
        if (!doc) return;

        QTextCharFormat fmt;
        bool clearBg = false;
        if (!m_highlighted)
        {
            if (m_inlineCode)
            {
                fmt.setFontFamilies(defaultBodyFamilies(doc));
                fmt.setFontFixedPitch(false);
            }
            fmt.setBackground(highlightColor);
        }
        else
        {
            clearBg = true;
        }

        applyInlineFormat(fmt, clearBg);
    }

    // --- Block Formatting (Headings & Lists) ---

    void NoteEditorHelper::setHeadingLevel(const int level)
    {
        QTextDocument* doc = textDocument();
        if (!doc) return;

        const int targetLevel = std::clamp(level, 0, 5);
        const QTextCursor cursor = activeCursor();
        if (cursor.isNull()) return;

        const int selStart = cursor.selectionStart();
        const int selEnd = cursor.selectionEnd();
        const bool hadSelection = cursor.hasSelection();

        const QTextBlock firstBlock = doc->findBlock(selStart);
        QTextBlock lastBlock = doc->findBlock(selEnd);
        if (hadSelection && selEnd > selStart && lastBlock.isValid()
            && selEnd == lastBlock.position() && lastBlock.previous().isValid())
        {
            lastBlock = lastBlock.previous();
        }
        if (!firstBlock.isValid() || !lastBlock.isValid()) return;

        const QFont defaultFont = doc->defaultFont();
        const int bodyPx = defaultFont.pixelSize() > 0 ? defaultFont.pixelSize() : 15;
        const int targetPx = targetLevel > 0 ? kHeadingPixelSizes[static_cast<size_t>(targetLevel)] : bodyPx;
        const int targetWeight = targetLevel > 0 ? QFont::Bold : QFont::Normal;

        // Collect every fragment across the target block(s) so stale FontPointSize / FontSizeAdjustment are fully cleared
        std::vector<FormatSegment> segments;
        for (QTextBlock b = firstBlock; b.isValid(); b = b.next())
        {
            for (auto it = b.begin(); !it.atEnd(); ++it)
            {
                const QTextFragment frag = it.fragment();
                if (!frag.isValid()) continue;

                QTextCharFormat updated = frag.charFormat();
                if (updated.isImageFormat()) continue;

                updated.clearProperty(QTextFormat::FontSizeAdjustment);
                updated.clearProperty(QTextFormat::FontPointSize);
                updated.clearProperty(QTextFormat::FontPixelSize);
                if (targetLevel > 0)
                {
                    updated.setProperty(QTextFormat::FontPixelSize, targetPx);
                }
                updated.setFontWeight(targetWeight);
                segments.push_back({.start = frag.position(),
                                    .end = frag.position() + frag.length(),
                                    .format = std::move(updated)});
            }
            if (b == lastBlock) break;
        }

        const int dirtyStart = firstBlock.position();
        const int dirtyEnd = lastBlock.position() + lastBlock.length();

        m_applyingPending = true;
        QTextCursor editCursor(doc);
        editCursor.beginEditBlock();

        for (QTextBlock b = firstBlock; b.isValid(); b = b.next())
        {
            editCursor.setPosition(b.position());
            QTextBlockFormat bf = editCursor.blockFormat();
            bf.setHeadingLevel(targetLevel);
            editCursor.setBlockFormat(bf);

            QTextCharFormat bcf = editCursor.blockCharFormat();
            bcf.clearProperty(QTextFormat::FontSizeAdjustment);
            bcf.clearProperty(QTextFormat::FontPointSize);
            bcf.clearProperty(QTextFormat::FontPixelSize);
            if (targetLevel > 0)
            {
                bcf.setProperty(QTextFormat::FontPixelSize, targetPx);
            }
            bcf.setFontWeight(targetWeight);
            editCursor.setBlockCharFormat(bcf);

            if (b == lastBlock) break;
        }

        for (const auto& [segStart, segEnd, fmt] : segments)
        {
            editCursor.setPosition(segStart);
            editCursor.setPosition(segEnd, QTextCursor::KeepAnchor);
            editCursor.setCharFormat(fmt);
        }

        editCursor.endEditBlock();

        // Force QQuickTextEdit to repaint text size and empty-block caret height immediately
        const int dirtyLen = std::max(1, dirtyEnd - dirtyStart);
        doc->markContentsDirty(dirtyStart, dirtyLen);
        emit doc->contentsChange(dirtyStart, dirtyLen, dirtyLen);

        m_applyingPending = false;
        syncUndoRedoCounters();

        // Keep pending typing format synced on empty blocks
        if (!hadSelection && firstBlock.length() <= 1)
        {
            QTextCharFormat pendingFmt = (m_hasPendingFormat && m_pendingPos == m_cursorPosition)
                ? m_pendingFormat
                : QTextCharFormat();
            pendingFmt.clearProperty(QTextFormat::FontSizeAdjustment);
            pendingFmt.clearProperty(QTextFormat::FontPointSize);
            pendingFmt.clearProperty(QTextFormat::FontPixelSize);
            pendingFmt.setProperty(QTextFormat::FontPixelSize, targetPx);
            pendingFmt.setFontWeight(targetWeight);
            m_pendingFormat = std::move(pendingFmt);
            m_hasPendingFormat = true;
            m_pendingPos = m_cursorPosition;
        }
        else
        {
            clearPendingFormat();
        }

        refreshFormatState();
        emit contentEdited();
        emit focusEditorRequested();
    }

    void NoteEditorHelper::toggleList(const int style)
    {
        const QTextDocument* doc = textDocument();
        if (!doc) return;

        QTextCursor cursor = activeCursor();
        if (cursor.isNull()) return;

        const auto desiredStyle = style == 2 ? QTextListFormat::ListDecimal : QTextListFormat::ListDisc;

        const int selStart = cursor.selectionStart();
        const int selEnd = cursor.selectionEnd();
        const QTextBlock firstBlock = doc->findBlock(selStart);
        QTextBlock lastBlock = doc->findBlock(selEnd);
        if (cursor.hasSelection() && selEnd > selStart && lastBlock.isValid()
            && selEnd == lastBlock.position() && lastBlock.previous().isValid())
        {
            lastBlock = lastBlock.previous();
            cursor.setPosition(selStart);
            cursor.setPosition(lastBlock.position() + std::max(0, lastBlock.length() - 1), QTextCursor::KeepAnchor);
        }

        // Inspect all selected blocks so a list on an earlier block isn't missed
        QTextList* existingList = cursor.currentList();
        if (!existingList && cursor.hasSelection())
        {
            QTextBlock b = firstBlock;
            while (b.isValid())
            {
                if (QTextList* bl = b.textList())
                {
                    existingList = bl;
                    break;
                }
                if (b == lastBlock) break;
                b = b.next();
            }
        }

        clearPendingFormat();
        m_applyingPending = true;
        cursor.beginEditBlock();

        if (existingList)
        {
            if (style == 0 || existingList->format().style() == desiredStyle)
            {
                QTextBlock block = firstBlock;
                while (block.isValid())
                {
                    if (QTextList* blockList = block.textList())
                    {
                        blockList->remove(block);
                    }
                    QTextCursor bc(block);
                    QTextBlockFormat bf;
                    bf.setIndent(0);
                    bc.mergeBlockFormat(bf);
                    if (block == lastBlock) break;
                    block = block.next();
                }
            }
            else
            {
                QTextListFormat lf = existingList->format();
                lf.setStyle(desiredStyle);
                existingList->setFormat(lf);
            }
        }
        else if (style == 1 || style == 2)
        {
            QTextListFormat lf;
            lf.setStyle(desiredStyle);
            cursor.createList(lf);
        }

        cursor.endEditBlock();
        m_applyingPending = false;
        syncUndoRedoCounters();
        refreshFormatState();
        emit contentEdited();
        emit focusEditorRequested();
    }

    void NoteEditorHelper::indentSelection(const bool outdent)
    {
        QTextDocument* doc = textDocument();
        if (!doc) return;

        const QTextCursor cursor = activeCursor();
        if (cursor.isNull()) return;

        const int selStart = cursor.selectionStart();
        const int selEnd = cursor.selectionEnd();
        const bool hadSelection = cursor.hasSelection();

        const QTextBlock firstBlock = doc->findBlock(selStart);
        QTextBlock lastBlock = doc->findBlock(selEnd);
        if (hadSelection && selEnd > selStart && lastBlock.isValid()
            && selEnd == lastBlock.position() && lastBlock.previous().isValid())
        {
            lastBlock = lastBlock.previous();
        }
        if (!firstBlock.isValid() || !lastBlock.isValid()) return;

        // If no selection on a non-list line and cursor is mid-line on Tab, insert a clean 4-space tab stop
        if (!hadSelection && !outdent && !firstBlock.textList() && selStart > firstBlock.position())
        {
            clearPendingFormat();
            m_applyingPending = true;
            QTextCursor ins(doc);
            ins.setPosition(selStart);
            ins.beginEditBlock();
            ins.insertText(QStringLiteral("    "));
            ins.endEditBlock();
            const int afterPos = ins.position();
            m_applyingPending = false;
            syncUndoRedoCounters();
            emit selectRangeRequested(afterPos, afterPos);
            refreshFormatState();
            refreshStats();
            emit contentEdited();
            return;
        }

        clearPendingFormat();
        m_applyingPending = true;

        bool changed = false;
        int adjustedStart = selStart;
        int adjustedEnd = selEnd;
        QTextCursor editCursor(doc);
        editCursor.beginEditBlock();

        for (QTextBlock b = firstBlock; b.isValid(); b = b.next())
        {
            const bool isLast = (b == lastBlock);
            const int bPos = b.position();
            editCursor.setPosition(bPos);
            QTextBlockFormat bf = editCursor.blockFormat();
            const int curIndent = bf.indent();
            const int nextIndent = outdent ? std::max(0, curIndent - 1) : std::min(8, curIndent + 1);
            if (nextIndent != curIndent)
            {
                bf.setIndent(nextIndent);
                editCursor.setBlockFormat(bf);
                changed = true;
            }
            else if (outdent && curIndent == 0)
            {
                // Strip leading tab or up to 4 spaces when outdenting a 0-indent line
                const QString lineText = b.text();
                int removeChars = 0;
                if (lineText.startsWith(QLatin1Char('\t')))
                {
                    removeChars = 1;
                }
                else
                {
                    while (removeChars < 4 && removeChars < lineText.size()
                           && lineText.at(removeChars) == QLatin1Char(' '))
                    {
                        ++removeChars;
                    }
                }
                if (removeChars > 0)
                {
                    editCursor.setPosition(bPos);
                    editCursor.setPosition(bPos + removeChars, QTextCursor::KeepAnchor);
                    editCursor.removeSelectedText();
                    if (adjustedStart > bPos)
                    {
                        adjustedStart = std::max(bPos, adjustedStart - removeChars);
                    }
                    if (adjustedEnd > bPos)
                    {
                        adjustedEnd = std::max(bPos, adjustedEnd - removeChars);
                    }
                    changed = true;
                }
            }

            if (isLast) break;
        }

        editCursor.endEditBlock();
        m_applyingPending = false;
        syncUndoRedoCounters();

        if (changed)
        {
            const int maxPos = std::max(0, doc->characterCount() - 1);
            const int restoredStart = std::clamp(adjustedStart, 0, maxPos);
            const int restoredEnd = std::clamp(adjustedEnd, 0, maxPos);
            emit selectRangeRequested(restoredStart, restoredEnd);
            refreshFormatState();
            refreshStats();
            emit contentEdited();
        }
    }

    // --- Live Document Stats ---

    void NoteEditorHelper::refreshStats()
    {
        int newChars = 0;
        int newWords = 0;
        int newMins = 0;

        if (const QTextDocument* doc = textDocument())
        {
            const QString plain = doc->toPlainText();
            bool inWord = false;
            for (const QChar ch : plain)
            {
                if (ch == QChar::ObjectReplacementCharacter)
                {
                    inWord = false;
                    continue;
                }
                ++newChars;
                if (ch.isSpace())
                {
                    inWord = false;
                }
                else if (!inWord)
                {
                    inWord = true;
                    ++newWords;
                }
            }

            if (newWords > 0)
            {
                newMins = std::max(1, (newWords + 199) / 200);
            }
        }

        if (m_wordCount != newWords || m_characterCount != newChars || m_readingMinutes != newMins)
        {
            m_wordCount = newWords;
            m_characterCount = newChars;
            m_readingMinutes = newMins;
            emit statsChanged();
        }
    }

    // --- Find-in-Note ---

    void NoteEditorHelper::setFindQuery(const QString& query)
    {
        m_findQuery = query;
        rebuildFindMatches();
        if (!m_findMatches.empty())
        {
            m_findCurrentIndex = 1;
            emit selectRangeRequested(m_findMatches[0].start, m_findMatches[0].end);
        }
        else
        {
            m_findCurrentIndex = 0;
        }

        emit findStateChanged();
    }

    void NoteEditorHelper::findNext()
    {
        if (m_findMatches.empty())
        {
            if (m_findCurrentIndex != 0)
            {
                m_findCurrentIndex = 0;
                emit findStateChanged();
            }
            return;
        }

        m_findCurrentIndex = m_findCurrentIndex % static_cast<int>(m_findMatches.size()) + 1;
        const auto [start, end] = m_findMatches[static_cast<size_t>(m_findCurrentIndex - 1)];
        emit findStateChanged();
        emit selectRangeRequested(start, end);
    }

    void NoteEditorHelper::findPrevious()
    {
        if (m_findMatches.empty())
        {
            if (m_findCurrentIndex != 0)
            {
                m_findCurrentIndex = 0;
                emit findStateChanged();
            }
            return;
        }

        m_findCurrentIndex = m_findCurrentIndex <= 1 ? static_cast<int>(m_findMatches.size()) : m_findCurrentIndex - 1;
        const auto [start, end] = m_findMatches[static_cast<size_t>(m_findCurrentIndex - 1)];
        emit findStateChanged();
        emit selectRangeRequested(start, end);
    }

    void NoteEditorHelper::clearFind()
    {
        if (m_findQuery.isEmpty() && m_findMatches.empty() && m_findCurrentIndex == 0) return;

        m_findQuery.clear();
        m_findMatches.clear();
        m_findCurrentIndex = 0;
        emit findStateChanged();
    }

    void NoteEditorHelper::rebuildFindMatches()
    {
        m_findMatches.clear();
        const QTextDocument* doc = textDocument();
        if (!doc || m_findQuery.isEmpty()) return;

        QTextCursor match = doc->find(m_findQuery, 0);
        while (!match.isNull())
        {
            m_findMatches.push_back({.start = match.selectionStart(), .end = match.selectionEnd()});
            match = doc->find(m_findQuery, match.selectionEnd());
        }
    }

    // --- Inline #NoteLink & @TaskLink Mentions ---

    void NoteEditorHelper::updateNoteMentionState()
    {
        bool newActive = false;
        QString newQuery;
        QString newTrigger;
        int newStartPos = -1;
        int detectedTriggerPos = -1;

        if (!m_loading && m_selectionStart == m_selectionEnd)
        {
            if (const QTextCursor cursor = activeCursor();
                !cursor.isNull() && !cursor.charFormat().fontFixedPitch() && cursor.charFormat().anchorHref().isEmpty())
            {
                const QTextBlock block = cursor.block();
                const QString text = block.text();
                const int posInBlock = cursor.positionInBlock();
                int triggerOffset = -1;

                for (int i = posInBlock - 1; i >= std::max(0, posInBlock - 40); --i)
                {
                    if (text[i] == QLatin1Char('#') || text[i] == QLatin1Char('@'))
                    {
                        triggerOffset = i;
                        break;
                    }
                    if (text[i].isSpace() || text[i] == QChar::ObjectReplacementCharacter)
                    {
                        break;
                    }
                }

                if (triggerOffset >= 0)
                {
                    const bool validBoundary = triggerOffset == 0
                        || text[triggerOffset - 1].isSpace()
                        || QStringLiteral("([\"'/-").contains(text[triggerOffset - 1]);

                    if (validBoundary)
                    {
                        detectedTriggerPos = block.position() + triggerOffset;
                        if (detectedTriggerPos != m_noteMentionDismissedPos)
                        {
                            newActive = true;
                            newStartPos = detectedTriggerPos;
                            newTrigger = QString(text[triggerOffset]);
                            newQuery = text.mid(triggerOffset + 1, posInBlock - triggerOffset - 1);
                        }
                    }
                }
            }
        }

        if (detectedTriggerPos != m_noteMentionDismissedPos)
        {
            m_noteMentionDismissedPos = -1;
        }

        if (m_noteMentionActive != newActive || m_noteMentionQuery != newQuery
            || m_noteMentionStartPos != newStartPos || m_mentionTrigger != newTrigger)
        {
            m_noteMentionActive = newActive;
            m_noteMentionQuery = newQuery;
            m_noteMentionStartPos = newStartPos;
            m_mentionTrigger = newTrigger;
            emit noteMentionChanged();
        }
    }

    void NoteEditorHelper::insertInlineBadge(const QString& prefix, const QString& displayTitle,
                                             const QString& href, const QColor& linkColor,
                                             const bool isDarkMode, const qreal dpr)
    {
        QTextDocument* doc = textDocument();
        if (!doc || m_noteMentionStartPos < 0 || displayTitle.isEmpty()) return;

        m_isDarkMode = isDarkMode;
        if (dpr > 0.0) m_devicePixelRatio = std::clamp(dpr, 1.0, 4.0);

        const int maxPos = std::max(0, doc->characterCount() - 1);
        const int start = std::clamp(m_noteMentionStartPos, 0, maxPos);
        const int end = std::clamp(std::max(start, m_cursorPosition), 0, maxPos);

        const QString badgeLabel = prefix + displayTitle;
        const QString badgeUri = makeBadgeUri(linkColor, badgeLabel);
        const auto [image, width, height] = renderNoteBadge(badgeLabel, linkColor, m_isDarkMode, m_devicePixelRatio);
        doc->addResource(QTextDocument::ImageResource, QUrl(badgeUri), image);

        QTextCursor cursor(doc);
        cursor.setPosition(start);

        QTextCharFormat afterFmt = cursor.charFormat();
        afterFmt.setAnchor(false);
        afterFmt.setAnchorHref(QString());
        afterFmt.clearForeground();

        QTextImageFormat badgeFmt;
        badgeFmt.setName(badgeUri);
        badgeFmt.setWidth(width);
        badgeFmt.setHeight(height);
        badgeFmt.setVerticalAlignment(QTextCharFormat::AlignMiddle);
        badgeFmt.setAnchor(true);
        badgeFmt.setAnchorHref(href);

        clearPendingFormat();
        m_applyingPending = true;
        cursor.beginEditBlock();
        cursor.setPosition(end, QTextCursor::KeepAnchor);
        cursor.insertImage(badgeFmt);
        cursor.insertText(QStringLiteral(" "), afterFmt);
        cursor.endEditBlock();
        const int afterPos = cursor.position();
        m_applyingPending = false;
        syncUndoRedoCounters();

        m_noteMentionActive = false;
        m_noteMentionQuery.clear();
        m_mentionTrigger.clear();
        m_noteMentionStartPos = -1;
        m_noteMentionDismissedPos = -1;
        emit noteMentionChanged();

        if (!m_findQuery.isEmpty())
        {
            rebuildFindMatches();
            m_findCurrentIndex = m_findMatches.empty()
                ? 0
                : std::clamp(m_findCurrentIndex, 1, static_cast<int>(m_findMatches.size()));
            emit findStateChanged();
        }

        emit selectRangeRequested(afterPos, afterPos);
        refreshFormatState();
        refreshStats();
        emit contentEdited();
        emit focusEditorRequested();
    }

    void NoteEditorHelper::insertNoteLink(const int noteId, const QString& noteTitle,
                                          const QColor& linkColor, const bool isDarkMode, const qreal dpr)
    {
        const QString displayTitle = noteTitle.trimmed();
        if (displayTitle.isEmpty()) return;

        const QString href = noteId > 0
            ? QStringLiteral("note://%1").arg(noteId)
            : QStringLiteral("note-new://") + QString::fromUtf8(QUrl::toPercentEncoding(displayTitle));

        insertInlineBadge(QStringLiteral("#"), displayTitle, href, linkColor, isDarkMode, dpr);
    }

    void NoteEditorHelper::insertTaskLink(const int taskId, const QString& taskTitle,
                                          const QColor& linkColor, const bool isDarkMode, const qreal dpr)
    {
        const QString displayTitle = taskTitle.trimmed();
        if (displayTitle.isEmpty()) return;

        const QString href = taskId > 0
            ? QStringLiteral("task://%1").arg(taskId)
            : QStringLiteral("task-new://") + QString::fromUtf8(QUrl::toPercentEncoding(displayTitle));

        insertInlineBadge(QStringLiteral("@"), displayTitle, href, linkColor, isDarkMode, dpr);
    }

    void NoteEditorHelper::dismissNoteMention()
    {
        if (!m_noteMentionActive) return;
        m_noteMentionDismissedPos = m_noteMentionStartPos;
        m_noteMentionActive = false;
        m_noteMentionQuery.clear();
        m_mentionTrigger.clear();
        m_noteMentionStartPos = -1;
        emit noteMentionChanged();
    }

    // --- Centered Attachment Insertion & Clean Document Removal ---

    void NoteEditorHelper::insertCenteredAttachmentHtml(const QString& html)
    {
        QTextDocument* doc = textDocument();
        if (!doc || html.trimmed().isEmpty()) return;

        clearPendingFormat();
        m_applyingPending = true;

        QTextCursor cursor = activeCursor();
        if (cursor.isNull())
        {
            cursor = QTextCursor(doc);
            cursor.movePosition(QTextCursor::End);
        }

        QTextBlockFormat attachBlockFmt;
        attachBlockFmt.setAlignment(Qt::AlignLeft);
        attachBlockFmt.setTopMargin(8.0);
        attachBlockFmt.setBottomMargin(8.0);

        QTextBlockFormat normalBlockFmt;
        normalBlockFmt.setAlignment(Qt::AlignLeft);

        const QTextCharFormat bodyCharFmt = defaultBodyCharFormat(doc);

        cursor.beginEditBlock();
        if (cursor.hasSelection())
        {
            cursor.removeSelectedText();
        }
        // Start a fresh standalone block (detached from any list) if the current block already has content
        if (!cursor.block().text().trimmed().isEmpty())
        {
            cursor.insertBlock(attachBlockFmt, bodyCharFmt);
        }
        else
        {
            cursor.setBlockFormat(attachBlockFmt);
        }
        if (QTextList* list = cursor.currentList())
        {
            list->remove(cursor.block());
        }

        cursor.insertHtml(html);

        // Drop cursor into a clean left-aligned body paragraph directly below the attachment
        cursor.insertBlock(normalBlockFmt, bodyCharFmt);
        cursor.setCharFormat(bodyCharFmt);
        cursor.endEditBlock();

        const int afterPos = cursor.position();
        m_applyingPending = false;
        syncUndoRedoCounters();

        loadDocumentImagesInternal(m_isDarkMode, m_devicePixelRatio, false);
        emit selectRangeRequested(afterPos, afterPos);
        refreshFormatState();
        refreshStats();
        if (!m_findQuery.isEmpty())
        {
            rebuildFindMatches();
            emit findStateChanged();
        }
        emit contentEdited();
        emit focusEditorRequested();
    }

    void NoteEditorHelper::removeAttachmentFromDocument(const QString& filePath)
    {
        QTextDocument* doc = textDocument();
        if (!doc || filePath.trimmed().isEmpty()) return;

        const QString thumbPath = filePath + QStringLiteral(".thumb.png");

        struct RemoveSpan
        {
            int start{0};
            int end{0};
        };
        std::vector<RemoveSpan> spans;

        for (QTextBlock block = doc->begin(); block.isValid(); block = block.next())
        {
            for (auto it = block.begin(); !it.atEnd(); ++it)
            {
                const QTextFragment frag = it.fragment();
                if (!frag.isValid()) continue;

                const QTextCharFormat cf = frag.charFormat();
                const QUrl hrefUrl(cf.anchorHref());
                const bool matchesHref = hrefUrl.isLocalFile() && hrefUrl.toLocalFile() == filePath;
                bool matchesImage = false;
                if (cf.isImageFormat())
                {
                    const QString imgName = cf.toImageFormat().name();
                    QString audioPath;
                    if (parseAudioUri(imgName, audioPath))
                    {
                        matchesImage = (audioPath == filePath);
                    }
                    else if (const QUrl imgUrl(imgName); imgUrl.isLocalFile())
                    {
                        const QString localImg = imgUrl.toLocalFile();
                        matchesImage = (localImg == filePath || localImg == thumbPath);
                    }
                }

                if (matchesHref || matchesImage)
                {
                    spans.push_back({frag.position(), frag.position() + frag.length()});
                }
            }
        }

        if (spans.empty()) return;

        clearPendingFormat();
        m_applyingPending = true;

        QTextCursor cursor(doc);
        cursor.beginEditBlock();
        for (const auto& span : spans | std::views::reverse)
        {
            cursor.setPosition(span.start);
            cursor.setPosition(span.end, QTextCursor::KeepAnchor);
            cursor.removeSelectedText();

            // If removing the attachment left an empty block, remove it without stripping the next block's formatting
            const QTextBlock block = cursor.block();
            if (block.isValid() && block.text().trimmed().isEmpty() && doc->blockCount() > 1)
            {
                if (block.previous().isValid())
                {
                    cursor.setPosition(block.previous().position() + block.previous().length() - 1);
                    cursor.setPosition(block.position() + block.length() - 1, QTextCursor::KeepAnchor);
                    cursor.removeSelectedText();
                }
                else if (block.next().isValid())
                {
                    const QTextBlock nextBlk = block.next();
                    const QTextBlockFormat preservedBf = nextBlk.blockFormat();
                    QTextList* preservedList = nextBlk.textList();
                    cursor.setPosition(block.position());
                    cursor.setPosition(nextBlk.position(), QTextCursor::KeepAnchor);
                    cursor.removeSelectedText();
                    cursor.setBlockFormat(preservedBf);
                    if (preservedList)
                    {
                        preservedList->add(cursor.block());
                    }
                }
            }
        }
        cursor.endEditBlock();

        m_applyingPending = false;
        syncUndoRedoCounters();

        // Purge cached base images for the removed file so stale frames can't linger
        for (auto it = m_baseAttachmentImages.begin(); it != m_baseAttachmentImages.end();)
        {
            const QUrl u(it.key());
            const QString local = u.toLocalFile();
            if (local == filePath || local == thumbPath)
            {
                it = m_baseAttachmentImages.erase(it);
            }
            else
            {
                ++it;
            }
        }

        refreshFormatState();
        refreshStats();
        refreshVoiceNotes();
        if (!m_findQuery.isEmpty())
        {
            rebuildFindMatches();
            emit findStateChanged();
        }
        emit contentEdited();
    }

    // --- Right-Click Context Inspection ---

    QVariantMap NoteEditorHelper::inspectContextAt(const int charPosition, const QString& linkAtCursor) const
    {
        QVariantMap info;
        info[QStringLiteral("kind")] = QStringLiteral("text");

        const QTextDocument* doc = textDocument();
        if (!doc) return info;

        const int maxPos = std::max(0, doc->characterCount() - 1);
        const int clampedPos = std::clamp(charPosition, 0, maxPos);

        const QTextBlock block = doc->findBlock(clampedPos);
        auto inspectFragment = [&](const QTextFragment& frag, const QTextBlock& ownerBlock) -> bool {
            const QTextCharFormat cf = frag.charFormat();
            const QString href = cf.anchorHref();

            if (cf.isImageFormat())
            {
                const QString name = cf.toImageFormat().name();
                const QUrl imgUrl(name);

                QColor fill;
                QString badgeLabel;
                if (parseBadgeUri(name, fill, badgeLabel) || href.startsWith(QLatin1StringView("note://"))
                    || href.startsWith(QLatin1StringView("note-new://"))
                    || href.startsWith(QLatin1StringView("task://"))
                    || href.startsWith(QLatin1StringView("task-new://")))
                {
                    const bool isTask = href.startsWith(QLatin1StringView("task"));
                    info[QStringLiteral("kind")] = isTask ? QStringLiteral("taskLink") : QStringLiteral("noteLink");
                    info[QStringLiteral("href")] = href;
                    info[QStringLiteral("label")] = badgeLabel.isEmpty()
                        ? (isTask ? QStringLiteral("Task Link") : QStringLiteral("Note Link"))
                        : badgeLabel;
                    info[QStringLiteral("fragStart")] = frag.position();
                    info[QStringLiteral("fragEnd")] = frag.position() + frag.length();
                    return true;
                }

                QString audioPath;
                if (parseAudioUri(name, audioPath))
                {
                    QString displayName = QFileInfo(audioPath).fileName();
                    if (const qsizetype under = displayName.indexOf(QLatin1Char('_')); under == 36)
                    {
                        displayName = displayName.mid(under + 1);
                    }

                    const QTextImageFormat imgFmt = cf.toImageFormat();
                    info[QStringLiteral("kind")] = QStringLiteral("attachment");
                    info[QStringLiteral("href")] = href.isEmpty() ? QUrl::fromLocalFile(audioPath).toString(QUrl::FullyEncoded) : href;
                    info[QStringLiteral("filePath")] = audioPath;
                    info[QStringLiteral("imgSrc")] = name;
                    info[QStringLiteral("label")] = displayName;
                    info[QStringLiteral("width")] = imgFmt.width() > 0.0 ? imgFmt.width() : 356.0;
                    info[QStringLiteral("height")] = imgFmt.height() > 0.0 ? imgFmt.height() : 74.0;
                    info[QStringLiteral("badgeColor")] = attachmentColorFromHref(href, QStringLiteral("color"));
                    info[QStringLiteral("footerColor")] = attachmentColorFromHref(href, QStringLiteral("bg"));
                    info[QStringLiteral("isCardThumb")] = true;
                    info[QStringLiteral("isAudio")] = true;
                    info[QStringLiteral("isVideo")] = false;
                    info[QStringLiteral("blockPos")] = ownerBlock.position();
                    info[QStringLiteral("fragStart")] = frag.position();
                    info[QStringLiteral("fragEnd")] = frag.position() + frag.length();
                    return true;
                }

                if (imgUrl.isLocalFile())
                {
                    QUrl targetUrl(href.isEmpty() ? name : href);
                    targetUrl.setFragment({});
                    const QString localPath = targetUrl.isLocalFile() ? targetUrl.toLocalFile() : imgUrl.toLocalFile();
                    QString displayName = QFileInfo(localPath).fileName();
                    if (const qsizetype under = displayName.indexOf(QLatin1Char('_')); under == 36)
                    {
                        displayName = displayName.mid(under + 1);
                    }

                    const QTextImageFormat imgFmt = cf.toImageFormat();
                    const bool isCardThumb = name.endsWith(QLatin1StringView(".thumb.png"), Qt::CaseInsensitive);
                    qreal itemW = imgFmt.width();
                    qreal itemH = imgFmt.height();
                    if (const auto baseIt = m_baseAttachmentImages.constFind(name);
                        baseIt != m_baseAttachmentImages.constEnd() && !baseIt->isNull())
                    {
                        const qreal dprVal = std::max(1.0, baseIt->devicePixelRatio());
                        const qreal natW = static_cast<qreal>(baseIt->width()) / dprVal;
                        const qreal natH = static_cast<qreal>(baseIt->height()) / dprVal;
                        if (itemW <= 0.0) itemW = natW;
                        if (itemH <= 0.0) itemH = (natW > 0.0) ? (natH * (itemW / natW)) : natH;
                    }
                    if (itemW <= 0.0) itemW = 320.0;
                    if (itemH <= 0.0) itemH = 180.0;

                    info[QStringLiteral("kind")] = QStringLiteral("attachment");
                    info[QStringLiteral("href")] = href.isEmpty() ? name : href;
                    info[QStringLiteral("filePath")] = localPath;
                    info[QStringLiteral("imgSrc")] = name;
                    info[QStringLiteral("label")] = displayName;
                    info[QStringLiteral("width")] = itemW;
                    info[QStringLiteral("height")] = itemH;
                    info[QStringLiteral("badgeColor")] = attachmentColorFromHref(href, QStringLiteral("color"));
                    info[QStringLiteral("footerColor")] = attachmentColorFromHref(href, QStringLiteral("bg"));
                    info[QStringLiteral("isCardThumb")] = isCardThumb;
                    info[QStringLiteral("isAudio")] = false;
                    info[QStringLiteral("isVideo")] = isVideoFilePath(localPath);
                    info[QStringLiteral("blockPos")] = ownerBlock.position();
                    info[QStringLiteral("fragStart")] = frag.position();
                    info[QStringLiteral("fragEnd")] = frag.position() + frag.length();
                    return true;
                }
            }
            return false;
        };

        // 1. Prefer exact link match closest to clampedPos inside the clicked block (handles duplicate #/@ tags accurately)
        if (!linkAtCursor.isEmpty() && block.isValid())
        {
            QTextFragment bestFrag;
            QTextBlock bestBlock;
            int bestDist = std::numeric_limits<int>::max();

            auto considerBlock = [&](const QTextBlock& b) {
                for (auto it = b.begin(); !it.atEnd(); ++it)
                {
                    const QTextFragment frag = it.fragment();
                    if (!frag.isValid() || frag.charFormat().anchorHref() != linkAtCursor) continue;
                    const int fStart = frag.position();
                    const int fEnd = fStart + frag.length();
                    int dist = 0;
                    if (clampedPos < fStart) dist = fStart - clampedPos;
                    else if (clampedPos >= fEnd) dist = clampedPos - fEnd + 1;
                    if (dist < bestDist)
                    {
                        bestDist = dist;
                        bestFrag = frag;
                        bestBlock = b;
                    }
                }
            };

            considerBlock(block);
            if (!bestFrag.isValid())
            {
                for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
                {
                    considerBlock(b);
                }
            }
            if (bestFrag.isValid() && inspectFragment(bestFrag, bestBlock))
            {
                return info;
            }
        }

        // 2. Fallback: inspect fragment directly at clampedPos
        if (block.isValid())
        {
            for (auto it = block.begin(); !it.atEnd(); ++it)
            {
                const QTextFragment frag = it.fragment();
                if (!frag.isValid()) continue;
                const int fStart = frag.position();
                const int fEnd = fStart + frag.length();
                if (clampedPos >= fStart && clampedPos < fEnd)
                {
                    if (inspectFragment(frag, block)) return info;
                }
            }
        }

        return info;
    }

    void NoteEditorHelper::setAttachmentColors(const int blockPosition,
                                               const QString& filePath,
                                               const QString& badgeColorHex,
                                               const QString& footerColorHex)
    {
        QTextDocument* doc = textDocument();
        if (!doc || blockPosition < 0 || filePath.trimmed().isEmpty()) return;

        const QString thumbPath = filePath + QStringLiteral(".thumb.png");
        QImage reloadedThumb;
        if (QImage loaded(thumbPath); !loaded.isNull())
        {
            reloadedThumb = loaded.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }

        const QTextBlock block = doc->findBlock(std::clamp(blockPosition, 0, std::max(0, doc->characterCount() - 1)));
        if (!block.isValid()) return;

        struct LinkUpdate
        {
            int start{0};
            int end{0};
            QTextCharFormat fmt;
        };
        std::vector<LinkUpdate> updates;

        int dirtyStart = -1;
        int dirtyEnd = -1;

        for (auto it = block.begin(); !it.atEnd(); ++it)
        {
            const QTextFragment frag = it.fragment();
            if (!frag.isValid()) continue;

            QTextCharFormat cf = frag.charFormat();
            if (!cf.isImageFormat()) continue;

            const QString name = cf.toImageFormat().name();
            const QUrl imgUrl(name);
            QString audioPath;
            const bool isAudio = parseAudioUri(name, audioPath);
            if (!isAudio && !imgUrl.isLocalFile()) continue;

            const QString localPath = isAudio ? audioPath : imgUrl.toLocalFile();
            if (localPath != filePath && localPath != thumbPath) continue;

            const QString oldHref = cf.anchorHref().isEmpty()
                ? (isAudio ? QUrl::fromLocalFile(audioPath).toString(QUrl::FullyEncoded) : name)
                : cf.anchorHref();
            const QString newHref = updateHrefColors(oldHref, badgeColorHex, footerColorHex);

            qreal hoverT = 0.0;
            if (!isAudio)
            {
                if (const auto hoverIt = m_linkHoverProgress.find(oldHref); hoverIt != m_linkHoverProgress.end())
                {
                    hoverT = hoverIt.value();
                    if (oldHref != newHref)
                    {
                        m_linkHoverProgress.erase(hoverIt);
                        m_linkHoverProgress.insert(newHref, hoverT);
                    }
                }
                if (m_hoveredLink == oldHref && oldHref != newHref)
                {
                    m_hoveredLink = newHref;
                }

                if (!reloadedThumb.isNull())
                {
                    m_baseAttachmentImages.insert(name, reloadedThumb);
                    const bool isCardThumb = name.endsWith(QLatin1StringView(".thumb.png"), Qt::CaseInsensitive);
                    const QImage rendered = renderAttachmentHover(reloadedThumb, isCardThumb, m_isDarkMode, hoverT);
                    doc->addResource(QTextDocument::ImageResource, imgUrl, rendered);
                }
            }

            const int s = frag.position();
            const int e = s + frag.length();
            dirtyStart = dirtyStart < 0 ? s : std::min(dirtyStart, s);
            dirtyEnd = std::max(dirtyEnd, e);

            if (oldHref != newHref || !cf.isAnchor())
            {
                cf.setAnchor(true);
                cf.setAnchorHref(newHref);
                updates.push_back({.start = s, .end = e, .fmt = cf});
            }
        }

        if (dirtyStart < 0 || dirtyEnd <= dirtyStart) return;

        clearPendingFormat();
        m_applyingPending = true;

        if (!updates.empty())
        {
            QTextCursor cursor(doc);
            cursor.beginEditBlock();
            for (const auto& [start, end, fmt] : updates)
            {
                cursor.setPosition(start);
                cursor.setPosition(end, QTextCursor::KeepAnchor);
                cursor.setCharFormat(fmt);
            }
            cursor.endEditBlock();
        }
        else
        {
            const int len = dirtyEnd - dirtyStart;
            doc->markContentsDirty(dirtyStart, len);
            emit doc->contentsChange(dirtyStart, len, len);
        }

        m_applyingPending = false;
        syncUndoRedoCounters();
        refreshVoiceNotes();

        if (!updates.empty())
        {
            emit contentEdited();
        }
    }

    void NoteEditorHelper::removeFragmentAt(const int startPos, const int endPos)
    {
        QTextDocument* doc = textDocument();
        if (!doc || startPos < 0 || endPos <= startPos) return;

        const int maxPos = std::max(0, doc->characterCount() - 1);
        const int s = std::clamp(startPos, 0, maxPos);
        const int e = std::clamp(endPos, s, maxPos);
        if (e <= s) return;

        clearPendingFormat();
        m_applyingPending = true;

        QTextCursor cursor(doc);
        cursor.beginEditBlock();
        cursor.setPosition(s);
        cursor.setPosition(e, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        cursor.endEditBlock();

        m_applyingPending = false;
        syncUndoRedoCounters();
        refreshFormatState();
        refreshStats();
        refreshVoiceNotes();
        if (!m_findQuery.isEmpty())
        {
            rebuildFindMatches();
            emit findStateChanged();
        }
        emit contentEdited();
    }
} // namespace Beacon::Notes
