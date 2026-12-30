#include "thumbnailgenerator.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QPointF>
#include <QFont>
#include <QFontMetrics>
#include <QFileInfo>
#include <QPen>
#include <QLocale>
#include <QMediaPlayer>
#include <QVideoSink>
#include <QVideoFrame>
#include <QTimer>
#include <QUrl>
#include <utility>

#ifdef BEACON_HAS_QTPDF
#include <QPdfDocument>
#endif

namespace Beacon::Notes
{
    namespace
    {
        // Uniform attachment card geometry (matches VoiceNotePlayerCard: 353px face + 3px shadow = 356px)
        constexpr int kCardBorder = 2;
        constexpr int kCardShadow = 3;
        constexpr int kCardFooterH = 62;
        constexpr int kUniformCardWidth = 353;
        constexpr int kUniformPreviewWidth = kUniformCardWidth - (kCardBorder * 2); // 349px
    }

    QString ThumbnailGenerator::generateThumbnail(const QString &filePath,
                                                  AttachmentType type,
                                                  const QString &displayName,
                                                  bool isDarkMode,
                                                  const QColor &accentColor,
                                                  const QColor &footerColor,
                                                  bool reuseExistingPreview)
    {
        const QString thumbPath = filePath + ".thumb.png";
        QImage preview;

        // Fast path for recoloring/theme-switching: crop existing preview out of .thumb.png instead of re-decoding PDF/video
        if (reuseExistingPreview && (type == AttachmentType::Pdf || type == AttachmentType::Video))
        {
            if (QImage existing(thumbPath); !existing.isNull())
            {
                const int cardW = existing.width() - kCardShadow;
                const int cardH = existing.height() - kCardShadow;
                const int previewW = cardW - (kCardBorder * 2);
                const int previewH = cardH - (kCardBorder * 2) - kCardFooterH;
                if (previewW == kUniformPreviewWidth && previewH > 40)
                {
                    preview = existing.copy(kCardBorder, kCardBorder, previewW, previewH);
                }
            }
        }

        if (preview.isNull())
        {
            if (type == AttachmentType::Pdf)
            {
                preview = renderPdfPreview(filePath, kUniformPreviewWidth, 460);
            }
            else if (type == AttachmentType::Video)
            {
                preview = renderVideoPreview(filePath, kUniformPreviewWidth, 196);
            }
        }

        const bool ok = composePreviewCard(preview,
                                           type,
                                           filePath,
                                           displayName,
                                           thumbPath,
                                           isDarkMode,
                                           accentColor,
                                           footerColor);

        return ok ? thumbPath : QString();
    }


    QImage ThumbnailGenerator::renderPdfPreview(const QString &pdfPath, int maxWidth, int maxHeight)
    {
        #ifdef BEACON_HAS_QTPDF
            QPdfDocument doc;
            if (doc.load(pdfPath) != QPdfDocument::Error::None || doc.pageCount() <= 0)
                return {};

            // Keep a small clean white paper margin so corner text is never clipped by the card's rounded border
            constexpr int pageInset = 6;
            const QSizeF pageSize = doc.pagePointSize(0);
            const QSize targetSize = pageSize.scaled(maxWidth - (pageInset * 2),
                                                     maxHeight - (pageInset * 2),
                                                     Qt::KeepAspectRatio).toSize();
            if (targetSize.isEmpty())
                return {};

            const QImage pageImg = doc.render(0, targetSize);
            if (pageImg.isNull())
                return {};

            // Always span the full uniform preview width (centering narrower/portrait pages cleanly on white paper)
            const int canvasW = std::max(maxWidth, pageImg.width() + (pageInset * 2));
            const int canvasH = pageImg.height() + (pageInset * 2);
            QImage canvas(canvasW, canvasH, QImage::Format_ARGB32);
            canvas.fill(Qt::white);

            QPainter painter(&canvas);
            const int drawX = (canvasW - pageImg.width()) / 2;
            painter.drawImage(drawX, pageInset, pageImg);
            painter.end();
            return canvas;
        #else
            Q_UNUSED(pdfPath)
            Q_UNUSED(maxWidth)
            Q_UNUSED(maxHeight)
            return {};
        #endif
    }


    QImage ThumbnailGenerator::renderVideoPreview(const QString &videoPath, int targetWidth, int maxHeight)
    {
        QVideoSink sink;
        QMediaPlayer player;
        QEventLoop loop;
        QImage captured;
        bool finished = false;

        auto finishLoop = [&]() {
            finished = true;
            if (loop.isRunning()) loop.quit();
        };

        player.setVideoSink(&sink);

        QObject::connect(&sink, &QVideoSink::videoFrameChanged, &loop,
                         [&](const QVideoFrame &frame) {
                             if (!captured.isNull() || !frame.isValid())
                                 return;

                             QImage frameImg = frame.toImage();
                             if (!frameImg.isNull())
                             {
                                 captured = std::move(frameImg);
                                 player.stop();
                                 finishLoop();
                             }
                         });

        QObject::connect(&player, &QMediaPlayer::errorOccurred, &loop, [&](QMediaPlayer::Error, const QString&) {
            finishLoop();
        });
        QObject::connect(&player, &QMediaPlayer::mediaStatusChanged, &loop,
                         [&](QMediaPlayer::MediaStatus status) {
                             if (status == QMediaPlayer::EndOfMedia
                                 || status == QMediaPlayer::InvalidMedia
                                 || status == QMediaPlayer::NoMedia)
                             {
                                 finishLoop();
                             }
                         });
        if (qApp)
        {
            QObject::connect(qApp, &QCoreApplication::aboutToQuit, &loop, finishLoop);
        }
        QTimer::singleShot(5000, &loop, finishLoop);

        player.setSource(QUrl::fromLocalFile(videoPath));
        player.play();
        if (!finished)
        {
            loop.exec(QEventLoop::ExcludeUserInputEvents);
        }

        player.stop();
        player.setVideoSink(nullptr);

        if (captured.isNull())
            return {};

        // Always output a clean landscape 16:9 video frame (targetWidth x maxHeight)
        QImage canvas(targetWidth, maxHeight, QImage::Format_ARGB32);
        canvas.fill(QColor(0x14, 0x15, 0x17));

        QPainter painter(&canvas);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);

        if (captured.width() >= captured.height())
        {
            // Landscape video: fill the 16:9 frame edge-to-edge (center-cropped if ultrawide/4:3)
            const QImage expanded = captured.scaled(targetWidth,
                                                    maxHeight,
                                                    Qt::KeepAspectRatioByExpanding,
                                                    Qt::SmoothTransformation);
            const int sx = (expanded.width() - targetWidth) / 2;
            const int sy = (expanded.height() - maxHeight) / 2;
            painter.drawImage(0, 0, expanded, sx, sy, targetWidth, maxHeight);
        }
        else
        {
            // Portrait video: keep landscape card shape with dark cinema pillarboxes (never crops faces)
            const QImage fitted = captured.scaled(targetWidth,
                                                  maxHeight,
                                                  Qt::KeepAspectRatio,
                                                  Qt::SmoothTransformation);
            const int dx = (targetWidth - fitted.width()) / 2;
            const int dy = (maxHeight - fitted.height()) / 2;
            painter.drawImage(dx, dy, fitted);
        }

        // Draw crisp play button badge centered over the video frame
        const qreal cx = targetWidth / 2.0;
        const qreal cy = maxHeight / 2.0;
        constexpr qreal badgeRadius = 24.0;

        painter.setBrush(QColor(0, 0, 0, 165));
        painter.setPen(QPen(QColor(255, 255, 255, 235), 2.0));
        painter.drawEllipse(QPointF(cx, cy), badgeRadius, badgeRadius);

        QPolygonF playTriangle;
        playTriangle << QPointF(cx - 5.5, cy - 9.0)
                     << QPointF(cx + 10.5, cy)
                     << QPointF(cx - 5.5, cy + 9.0);
        painter.setBrush(Qt::white);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(playTriangle);

        painter.end();
        return canvas;
    }


    bool ThumbnailGenerator::composePreviewCard(const QImage &preview,
                                                AttachmentType type,
                                                const QString &filePath,
                                                const QString &displayName,
                                                const QString &thumbPath,
                                                bool isDarkMode,
                                                const QColor &accentColor,
                                                const QColor &footerColor)
    {
        Q_UNUSED(type)

        // Beacon Theme palette (matches src/core/Theme.cpp)
        // Use surfaceAlt by default so footers & file cards contrast cleanly against both the editor & white PDFs
        const bool hasCustomFooter = footerColor.isValid();
        const QColor footerSurface = hasCustomFooter
            ? footerColor
            : (isDarkMode ? QColor(0x2B, 0x2E, 0x33) : QColor(0xEA, 0xE3, 0xD5));
        const QColor borderColor = isDarkMode ? QColor(0x0A, 0x0B, 0x0D) : QColor(0x26, 0x24, 0x22);
        const QColor dividerColor = isDarkMode ? QColor(0x0A, 0x0B, 0x0D) : QColor(0x26, 0x24, 0x22);
        const QColor shadowColor = isDarkMode ? QColor(0x05, 0x06, 0x07) : QColor(0x26, 0x24, 0x22);
        const qreal footerLum = 0.299 * footerSurface.redF()
                              + 0.587 * footerSurface.greenF()
                              + 0.114 * footerSurface.blueF();
        const bool lightFooterText = hasCustomFooter ? (footerLum <= 0.62) : isDarkMode;
        const QColor textPrimaryColor = hasCustomFooter
            ? (lightFooterText ? QColor(0xFF, 0xFF, 0xFF) : QColor(0x26, 0x24, 0x22))
            : (isDarkMode ? QColor(0xF2, 0xEF, 0xEA) : QColor(0x26, 0x24, 0x22));
        const QColor textSecondaryColor = hasCustomFooter
            ? (lightFooterText ? QColor(0xFF, 0xFF, 0xFF, 212) : QColor(0x26, 0x24, 0x22, 185))
            : (isDarkMode ? QColor(0x9D, 0xA2, 0xA6) : QColor(0x63, 0x5E, 0x57));
        const QColor badgeFill = accentColor.isValid() ? accentColor : QColor(0x2E, 0x8B, 0x82);
        const qreal badgeLum = 0.299 * badgeFill.redF()
                             + 0.587 * badgeFill.greenF()
                             + 0.114 * badgeFill.blueF();
        const QColor badgeTextColor = badgeLum > 0.62 ? QColor(0x26, 0x24, 0x22) : QColor(0xFF, 0xFF, 0xFF);

        constexpr int borderThickness = kCardBorder;
        constexpr int shadowOffset = kCardShadow;
        constexpr int footerHeight = kCardFooterH;
        constexpr qreal radius = 6.0;

        const bool hasPreview = !preview.isNull();

        // Uniform width across all attachment cards (File, PDF, Video, Voice Note)
        const int cardWidth = kUniformCardWidth;
        const int previewHeight = hasPreview ? preview.height() : 0;
        const int cardHeight = hasPreview ? (borderThickness + previewHeight + footerHeight + borderThickness) : 66;

        QImage img(cardWidth + shadowOffset, cardHeight + shadowOffset, QImage::Format_ARGB32);
        img.fill(Qt::transparent);

        QPainter painter(&img);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);

        // 1. Beacon 3D hard drop shadow (matches BButton / BIconButton / BTextInput)
        const QRectF shadowRect(shadowOffset, shadowOffset, cardWidth, cardHeight);
        painter.setBrush(shadowColor);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(shadowRect, radius, radius);

        // 2. Clipped card interior
        const QRectF cardRect(1.0, 1.0, cardWidth - 2.0, cardHeight - 2.0);
        QPainterPath clipPath;
        clipPath.addRoundedRect(cardRect, radius, radius);

        painter.save();
        painter.setClipPath(clipPath);

        painter.fillRect(cardRect, footerSurface);

        if (hasPreview)
        {
            // Draw preview flush inside the 2px border
            painter.drawImage(borderThickness, borderThickness, preview);

            // Crisp 2px Beacon divider separating preview from the footer bar
            const int dividerY = borderThickness + previewHeight;
            painter.setPen(QPen(dividerColor, 2.0));
            painter.drawLine(0, dividerY, cardWidth, dividerY);

            if (hasCustomFooter)
            {
                painter.setPen(QPen(QColor(0xFF, 0xFF, 0xFF, lightFooterText ? 48 : 34), 1.0));
                painter.drawLine(QPointF(borderThickness + 1.0, dividerY + 1.5),
                                 QPointF(cardWidth - borderThickness - 1.0, dividerY + 1.5));
            }
        }

        // 3. Footer metadata bar (or full body for generic files)
        const int footerY = hasPreview ? (borderThickness + previewHeight) : 0;
        const int actualFooterH = cardHeight - footerY;

        QString extension = QFileInfo(displayName).suffix().toUpper();
        if (extension.isEmpty())
            extension = QStringLiteral("FILE");
        else
            extension = extension.left(4);

        constexpr int badgeSize = 36;
        const int badgeY = footerY + ((actualFooterH - badgeSize) / 2);
        const QRectF badgeRect(12.0, badgeY, badgeSize, badgeSize);

        painter.setBrush(badgeFill);
        painter.setPen(QPen(borderColor, 1.5));
        painter.drawRoundedRect(badgeRect, 5.0, 5.0);

        if (isDarkMode || hasCustomFooter)
        {
            painter.setPen(QPen(QColor(0xF2, 0xEF, 0xEA, 62), 1.0));
            painter.drawLine(QPointF(badgeRect.left() + 3.0, badgeRect.top() + 1.5),
                             QPointF(badgeRect.right() - 3.0, badgeRect.top() + 1.5));
        }

        painter.setFont(QFont("Sans Serif", 9, QFont::Bold));
        painter.setPen(badgeTextColor);
        painter.drawText(badgeRect, Qt::AlignCenter, extension);

        constexpr int textX = 58;
        const int textWidth = cardWidth - textX - 34;
        const int textTopY = footerY + ((actualFooterH - 34) / 2);

        QFont nameFont("Sans Serif", 10, QFont::Bold);
        painter.setFont(nameFont);
        painter.setPen(textPrimaryColor);

        const QString elidedName = QFontMetrics(nameFont).elidedText(displayName, Qt::ElideMiddle, textWidth);
        painter.drawText(QRect(textX, textTopY, textWidth, 18), Qt::AlignVCenter | Qt::AlignLeft, elidedName);

        const QString sizeText = QLocale().formattedDataSize(QFileInfo(filePath).size()) + QStringLiteral("  ·  ") + extension;
        QFont sizeFont("Sans Serif", 8, QFont::Medium);
        painter.setFont(sizeFont);
        painter.setPen(textSecondaryColor);
        painter.drawText(QRect(textX, textTopY + 18, textWidth, 16), Qt::AlignVCenter | Qt::AlignLeft, sizeText);

        // Subtle open-external arrow (↗) on the right side
        const qreal ax = cardWidth - 20.0;
        const qreal ay = footerY + (actualFooterH / 2.0);
        QPen arrowPen(textSecondaryColor, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(arrowPen);
        painter.drawLine(QPointF(ax - 4.0, ay + 4.0), QPointF(ax + 4.0, ay - 4.0));
        painter.drawLine(QPointF(ax - 1.5, ay - 4.0), QPointF(ax + 4.0, ay - 4.0));
        painter.drawLine(QPointF(ax + 4.0, ay - 4.0), QPointF(ax + 4.0, ay + 1.5));

        // Subtle Top-Left Catch-Light Rim inside card (matches BCard / BButton lighting)
        if (isDarkMode || (hasCustomFooter && !hasPreview))
        {
            painter.setPen(QPen(QColor(0xF2, 0xEF, 0xEA, 46), 1.0));
            painter.drawLine(QPointF(borderThickness + 2.0, borderThickness + 0.5),
                             QPointF(cardWidth - borderThickness - 2.0, borderThickness + 0.5));
            painter.setPen(QPen(QColor(0xF2, 0xEF, 0xEA, 28), 1.0));
            painter.drawLine(QPointF(borderThickness + 0.5, borderThickness + 2.0),
                             QPointF(borderThickness + 0.5, cardHeight - borderThickness - 2.0));
        }

        painter.restore();

        // 4. Crisp 2px Beacon outer border
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(borderColor, 2.0));
        painter.drawRoundedRect(cardRect, radius, radius);

        painter.end();
        return img.save(thumbPath, "PNG");
    }

}