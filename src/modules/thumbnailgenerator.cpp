#include "thumbnailgenerator.h"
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
#include <QEventLoop>
#include <QTimer>
#include <QUrl>

#ifdef BEACON_HAS_QTPDF
#include <QPdfDocument>
#endif

namespace Beacon::Notes
{

    QString ThumbnailGenerator::generateThumbnail(const QString &filePath,
                                                  AttachmentType type,
                                                  const QString &displayName,
                                                  bool isDarkMode,
                                                  const QColor &accentColor)
    {
        const QString thumbPath = filePath + ".thumb.png";
        QImage preview;

        if (type == AttachmentType::Pdf)
        {
            preview = renderPdfPreview(filePath, 236, 300);
        }
        else if (type == AttachmentType::Video)
        {
            preview = renderVideoPreview(filePath, 284, 190);
        }

        const bool ok = composePreviewCard(preview,
                                           type,
                                           filePath,
                                           displayName,
                                           thumbPath,
                                           isDarkMode,
                                           accentColor);

        return ok ? thumbPath : QString();
    }


    QImage ThumbnailGenerator::renderPdfPreview(const QString &pdfPath, int maxWidth, int maxHeight)
    {
        #ifdef BEACON_HAS_QTPDF
            QPdfDocument doc;
            if (doc.load(pdfPath) != QPdfDocument::Error::None || doc.pageCount() <= 0)
                return {};

            const QSizeF pageSize = doc.pagePointSize(0);
            const QSize targetSize = pageSize.scaled(maxWidth, maxHeight, Qt::KeepAspectRatio).toSize();
            if (targetSize.isEmpty())
                return {};

            const QImage pageImg = doc.render(0, targetSize);
            if (pageImg.isNull())
                return {};

            QImage canvas(pageImg.size(), QImage::Format_ARGB32);
            canvas.fill(Qt::white);

            QPainter painter(&canvas);
            painter.drawImage(0, 0, pageImg);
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

        player.setVideoSink(&sink);

        QObject::connect(&sink, &QVideoSink::videoFrameChanged, &loop,
                         [&](const QVideoFrame &frame) {
                             if (!captured.isNull() || !frame.isValid())
                                 return;

                             QImage frameImg = frame.toImage();
                             if (!frameImg.isNull()) {
                                 captured = frameImg;
                                 player.stop();
                                 loop.quit();
                             }
                         });

        QObject::connect(&player, &QMediaPlayer::errorOccurred, &loop, &QEventLoop::quit);
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);

        player.setSource(QUrl::fromLocalFile(videoPath));
        player.play();
        loop.exec();

        player.stop();
        player.setVideoSink(nullptr);

        if (captured.isNull())
            return {};

        QImage scaled = captured.scaled(targetWidth, maxHeight, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                                .convertToFormat(QImage::Format_ARGB32);

        // Draw crisp play button badge centered over the video frame
        QPainter painter(&scaled);
        painter.setRenderHint(QPainter::Antialiasing);

        const qreal cx = scaled.width() / 2.0;
        const qreal cy = scaled.height() / 2.0;
        const qreal badgeRadius = 21.0;

        painter.setBrush(QColor(0, 0, 0, 165));
        painter.setPen(QPen(QColor(255, 255, 255, 230), 2.0));
        painter.drawEllipse(QPointF(cx, cy), badgeRadius, badgeRadius);

        QPolygonF playTriangle;
        playTriangle << QPointF(cx - 5.0, cy - 8.0)
                     << QPointF(cx + 9.0, cy)
                     << QPointF(cx - 5.0, cy + 8.0);
        painter.setBrush(Qt::white);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(playTriangle);

        painter.end();
        return scaled;
    }


    bool ThumbnailGenerator::composePreviewCard(const QImage &preview,
                                                AttachmentType type,
                                                const QString &filePath,
                                                const QString &displayName,
                                                const QString &thumbPath,
                                                bool isDarkMode,
                                                const QColor &accentColor)
    {
        // Beacon Theme palette (matches src/core/Theme.cpp)
        const QColor surfaceColor = isDarkMode ? QColor(0x23, 0x25, 0x28) : QColor(0xFD, 0xFB, 0xF7);
        const QColor stageColor = isDarkMode ? QColor(0x18, 0x19, 0x1A) : QColor(0xEA, 0xE3, 0xD5);
        const QColor borderColor = isDarkMode ? QColor(0x3F, 0x43, 0x4A) : QColor(0x26, 0x24, 0x22);
        const QColor shadowColor = isDarkMode ? QColor(0x08, 0x09, 0x0A) : QColor(0x26, 0x24, 0x22);
        const QColor textPrimaryColor = isDarkMode ? QColor(0xF2, 0xEF, 0xEA) : QColor(0x26, 0x24, 0x22);
        const QColor textSecondaryColor = isDarkMode ? QColor(0x9D, 0xA2, 0xA6) : QColor(0x73, 0x6E, 0x67);
        const QColor badgeFill = accentColor.isValid() ? accentColor : QColor(0x2E, 0x8B, 0x82);

        constexpr int cardWidth = 320;
        constexpr int shadowOffset = 3;
        constexpr int stagePadY = 14;
        constexpr int footerHeight = 64;
        constexpr qreal radius = 6.0;

        const bool hasPreview = !preview.isNull();
        const int stageHeight = hasPreview ? (preview.height() + stagePadY * 2) : 0;
        const int cardHeight = hasPreview ? (stageHeight + footerHeight) : 68;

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

        painter.fillRect(cardRect, surfaceColor);

        if (hasPreview)
        {
            // Matte preview tray with generous padding so the entire page/frame is 100% unclipped
            painter.fillRect(QRect(0, 0, cardWidth, stageHeight), stageColor);

            const int previewX = (cardWidth - preview.width()) / 2;
            const int previewY = stagePadY;
            const QRect previewRect(previewX, previewY, preview.width(), preview.height());

            if (type == AttachmentType::Pdf)
            {
                // Soft paper elevation shadow behind the full PDF sheet
                painter.setBrush(QColor(0, 0, 0, isDarkMode ? 100 : 38));
                painter.setPen(Qt::NoPen);
                painter.drawRoundedRect(previewRect.translated(2, 3), 2, 2);

                painter.drawImage(previewRect.topLeft(), preview);

                // Crisp 1px paper edge outline
                painter.setBrush(Qt::NoBrush);
                painter.setPen(QPen(isDarkMode ? QColor(255, 255, 255, 45) : QColor(0x26, 0x24, 0x22, 65), 1.0));
                painter.drawRect(previewRect);
            }
            else
            {
                // Rounded inset video frame
                QPainterPath videoClip;
                videoClip.addRoundedRect(QRectF(previewRect), 4.0, 4.0);
                painter.save();
                painter.setClipPath(videoClip);
                painter.drawImage(previewRect.topLeft(), preview);
                painter.restore();

                painter.setBrush(Qt::NoBrush);
                painter.setPen(QPen(borderColor, 1.5));
                painter.drawRoundedRect(QRectF(previewRect), 4.0, 4.0);
            }

            // Crisp Beacon divider between matte stage and footer bar
            painter.setPen(QPen(borderColor, 2.0));
            painter.drawLine(0, stageHeight, cardWidth, stageHeight);
        }

        // 3. Footer metadata bar (or full body for generic files)
        const int footerY = hasPreview ? stageHeight : 0;
        const int actualFooterH = cardHeight - footerY;

        QString extension = QFileInfo(displayName).suffix().toUpper();
        if (extension.isEmpty())
            extension = QStringLiteral("FILE");
        else
            extension = extension.left(4);

        const int badgeSize = 38;
        const int badgeY = footerY + (actualFooterH - badgeSize) / 2;
        const QRectF badgeRect(13.0, badgeY, badgeSize, badgeSize);

        painter.setBrush(badgeFill);
        painter.setPen(QPen(borderColor, 1.5));
        painter.drawRoundedRect(badgeRect, 5.0, 5.0);

        painter.setFont(QFont("Sans Serif", 9, QFont::Bold));
        painter.setPen(Qt::white);
        painter.drawText(badgeRect, Qt::AlignCenter, extension);

        const int textX = 63;
        const int textWidth = cardWidth - textX - 38;
        const int textTopY = footerY + (actualFooterH - 36) / 2;

        QFont nameFont("Sans Serif", 10, QFont::Bold);
        painter.setFont(nameFont);
        painter.setPen(textPrimaryColor);

        const QString elidedName = QFontMetrics(nameFont).elidedText(displayName, Qt::ElideMiddle, textWidth);
        painter.drawText(QRect(textX, textTopY, textWidth, 19), Qt::AlignVCenter | Qt::AlignLeft, elidedName);

        const QString sizeText = QLocale().formattedDataSize(QFileInfo(filePath).size()) + QStringLiteral("  ·  ") + extension;
        QFont sizeFont("Sans Serif", 8, QFont::Medium);
        painter.setFont(sizeFont);
        painter.setPen(textSecondaryColor);
        painter.drawText(QRect(textX, textTopY + 19, textWidth, 17), Qt::AlignVCenter | Qt::AlignLeft, sizeText);

        // Subtle open-external arrow (↗) on the right side of the footer
        const qreal ax = cardWidth - 22.0;
        const qreal ay = footerY + actualFooterH / 2.0;
        QPen arrowPen(textSecondaryColor, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(arrowPen);
        painter.drawLine(QPointF(ax - 4.0, ay + 4.0), QPointF(ax + 4.0, ay - 4.0));
        painter.drawLine(QPointF(ax - 1.5, ay - 4.0), QPointF(ax + 4.0, ay - 4.0));
        painter.drawLine(QPointF(ax + 4.0, ay - 4.0), QPointF(ax + 4.0, ay + 1.5));

        painter.restore();

        // 4. Crisp 2px Beacon outer border
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(borderColor, 2.0));
        painter.drawRoundedRect(cardRect, radius, radius);

        painter.end();
        return img.save(thumbPath, "PNG");
    }

}