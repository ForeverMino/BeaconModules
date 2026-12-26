#include "noteeditorhelper.h"

#include <QByteArray>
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
#include <algorithm>
#include <array>
#include <cmath>

namespace Beacon::Notes
{
    namespace
    {
        // Pixel sizes for H1-H5 headings relative to 15px body text
        constexpr std::array kHeadingPixelSizes = {0, 28, 24, 21, 18, 16};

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

            // Regular inline photo attachment: smooth pop-out lift with subtle emerging shadow
            const qreal faceOffset = static_cast<qreal>(liftPad) * (1.0 - t);
            QImage out(baseImg.width() + liftPad + shadowOffset,
                       baseImg.height() + liftPad + shadowOffset,
                       QImage::Format_ARGB32_Premultiplied);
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
                p.drawRoundedRect(QRectF(static_cast<qreal>(liftPad + shadowOffset),
                                         static_cast<qreal>(liftPad + shadowOffset),
                                         static_cast<qreal>(baseImg.width()),
                                         static_cast<qreal>(baseImg.height())),
                                  4.0, 4.0);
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
            refreshFormatState();
            refreshStats();
            updateNoteMentionState();
        }
    }

    void NoteEditorHelper::setHoveredLink(const QString& link)
    {
        if (m_hoveredLink == link) return;
        const QString prevLink = m_hoveredLink;
        m_hoveredLink = link;
        emit hoveredLinkChanged();

        if (!textDocument() || m_loading) return;

        if (!prevLink.isEmpty() && !m_linkHoverProgress.contains(prevLink))
        {
            m_linkHoverProgress.insert(prevLink, 1.0);
        }
        if (!m_hoveredLink.isEmpty() && !m_linkHoverProgress.contains(m_hoveredLink))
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
                    auto baseIt = m_baseAttachmentImages.find(name);
                    if (baseIt == m_baseAttachmentImages.end())
                    {
                        QImage loaded(url.toLocalFile());
                        if (!loaded.isNull())
                        {
                            baseIt = m_baseAttachmentImages.insert(
                                name, loaded.convertToFormat(QImage::Format_ARGB32_Premultiplied));
                        }
                    }
                    if (baseIt != m_baseAttachmentImages.end())
                    {
                        const bool isCardThumb = name.endsWith(QLatin1StringView(".thumb.png"), Qt::CaseInsensitive);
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
                if (parseBadgeUri(name, fill, label))
                {
                    const qreal hoverT = m_linkHoverProgress.value(cf.anchorHref(),
                        (!m_hoveredLink.isEmpty() && cf.anchorHref() == m_hoveredLink) ? 1.0 : 0.0);
                    img = renderNoteBadge(label, fill, m_isDarkMode, m_devicePixelRatio, hoverT).image;
                }
                else if (name.startsWith(QLatin1StringView("data:image/")))
                {
                    img = decodeDataUriImage(name);
                }
                else if (url.isLocalFile())
                {
                    QImage loaded(url.toLocalFile());
                    if (!loaded.isNull())
                    {
                        loaded = loaded.convertToFormat(QImage::Format_ARGB32_Premultiplied);
                        m_baseAttachmentImages.insert(name, loaded);
                        const qreal hoverT = m_linkHoverProgress.value(cf.anchorHref(),
                            (!m_hoveredLink.isEmpty() && cf.anchorHref() == m_hoveredLink) ? 1.0 : 0.0);
                        const bool isCardThumb = name.endsWith(QLatin1StringView(".thumb.png"), Qt::CaseInsensitive);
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

        if (anyLoaded)
        {
            const int len = doc->characterCount();
            m_applyingPending = true;
            doc->markContentsDirty(0, len);
            emit doc->contentsChange(0, len, len);
            m_applyingPending = false;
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
        refreshStats();
        updateNoteMentionState();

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
            newHeadingLevel = cursor.blockFormat().headingLevel();

            if (const QTextList* list = cursor.currentList())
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

        // Span full blocks covered by cursor/selection without touching preceding blocks
        const int selStart = cursor.selectionStart();
        const int selEnd = cursor.selectionEnd();
        const bool hadSelection = cursor.hasSelection();

        QTextCursor blockCursor(doc);
        blockCursor.setPosition(selStart);
        blockCursor.movePosition(QTextCursor::StartOfBlock);
        blockCursor.setPosition(selEnd, QTextCursor::KeepAnchor);
        blockCursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);

        QTextBlockFormat blockFmt;
        blockFmt.setHeadingLevel(targetLevel);

        QTextCharFormat charFmt;
        charFmt.setFontWeight(targetLevel > 0 ? QFont::Bold : QFont::Normal);
        charFmt.setProperty(QTextFormat::FontSizeAdjustment, 0);
        if (targetLevel > 0)
        {
            charFmt.setProperty(QTextFormat::FontPixelSize, kHeadingPixelSizes[static_cast<size_t>(targetLevel)]);
        }
        else if (const QFont defaultFont = doc->defaultFont(); defaultFont.pixelSize() > 0)
        {
            charFmt.setProperty(QTextFormat::FontPixelSize, defaultFont.pixelSize());
        }
        else if (defaultFont.pointSizeF() > 0)
        {
            charFmt.setFontPointSize(defaultFont.pointSizeF());
        }

        m_applyingPending = true;
        blockCursor.beginEditBlock();
        blockCursor.mergeBlockFormat(blockFmt);

        if (targetLevel == 0)
        {
            QTextBlock block = doc->findBlock(blockCursor.selectionStart());
            const QTextBlock endBlock = doc->findBlock(blockCursor.selectionEnd());
            while (block.isValid())
            {
                QTextCursor bc(block);
                QTextCharFormat bcf = bc.blockCharFormat();
                bcf.clearProperty(QTextFormat::FontSizeAdjustment);
                bcf.clearProperty(QTextFormat::FontPointSize);
                bcf.clearProperty(QTextFormat::FontPixelSize);
                bcf.setFontWeight(QFont::Normal);
                bc.setBlockCharFormat(bcf);
                if (block == endBlock) break;
                block = block.next();
            }
        }
        else
        {
            blockCursor.mergeBlockCharFormat(charFmt);
        }

        if (blockCursor.hasSelection())
        {
            blockCursor.mergeCharFormat(charFmt);
        }

        blockCursor.endEditBlock();
        m_applyingPending = false;
        syncUndoRedoCounters();

        // Keep pending typing format aligned on empty blocks
        if (!hadSelection && cursor.block().length() <= 1)
        {
            if (!m_hasPendingFormat || m_pendingPos != m_cursorPosition)
            {
                m_pendingFormat = charFmt;
            }
            else
            {
                m_pendingFormat.merge(charFmt);
            }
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

        // Inspect all selected blocks so a list on an earlier block isn't missed
        QTextList* existingList = cursor.currentList();
        if (!existingList && cursor.hasSelection())
        {
            QTextBlock b = doc->findBlock(cursor.selectionStart());
            const QTextBlock endB = doc->findBlock(cursor.selectionEnd());
            while (b.isValid())
            {
                if (QTextList* bl = b.textList())
                {
                    existingList = bl;
                    break;
                }
                if (b == endB) break;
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
                QTextBlock block = doc->findBlock(cursor.selectionStart());
                const QTextBlock endBlock = doc->findBlock(cursor.selectionEnd());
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
                    if (block == endBlock) break;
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
} // namespace Beacon::Notes
