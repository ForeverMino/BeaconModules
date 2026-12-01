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
                                                  const QColor &borderColor,
                                                  const QColor &accentColor)
    {
        const QString thumbPath = filePath + ".thumb.png";
        QImage preview;
        QColor previewBackground(0x18, 0x19, 0x1A);

        if (type == AttachmentType::Pdf)
        {
            preview = renderPdfPreview(filePath, 316, 280);
            previewBackground = Qt::white;
        }
        else if (type == AttachmentType::Video)
        {
            preview = renderVideoPreview(filePath, 316, 240);
        }

        const bool ok = composePreviewCard(preview,
                                           filePath,
                                           displayName,
                                           thumbPath,
                                           borderColor,
                                           accentColor,
                                           previewBackground);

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

        // Draw subtle play badge centered over the video frame
        QPainter painter(&scaled);
        painter.setRenderHint(QPainter::Antialiasing);

        const qreal cx = scaled.width() / 2.0;
        const qreal cy = scaled.height() / 2.0;
        const qreal badgeRadius = 22.0;

        painter.setBrush(QColor(0, 0, 0, 155));
        painter.setPen(QPen(QColor(255, 255, 255, 220), 1.8));
        painter.drawEllipse(QPointF(cx, cy), badgeRadius, badgeRadius);

        QPolygonF playTriangle;
        playTriangle << QPointF(cx - 5.5, cy - 8.5)
                     << QPointF(cx + 9.5, cy)
                     << QPointF(cx - 5.5, cy + 8.5);
        painter.setBrush(Qt::white);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(playTriangle);

        painter.end();
        return scaled;
    }


    bool ThumbnailGenerator::composePreviewCard(const QImage &preview,
                                                const QString &filePath,
                                                const QString &displayName,
                                                const QString &thumbPath,
                                                const QColor &borderColor,
                                                const QColor &accentColor,
                                                const QColor &previewBackground)
    {
        constexpr int cardWidth = 320;
        constexpr int footerHeight = 64;
        constexpr int borderInset = 1;
        constexpr qreal radius = 8.0;

        const bool hasPreview = !preview.isNull();
        const int previewAreaHeight = hasPreview ? preview.height() : 0;
        const int cardHeight = hasPreview ? (previewAreaHeight + footerHeight) : 68;

        QImage img(cardWidth, cardHeight, QImage::Format_ARGB32);
        img.fill(Qt::transparent);

        QPainter painter(&img);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);

        const QRectF cardRect(borderInset,
                              borderInset,
                              cardWidth - borderInset * 2,
                              cardHeight - borderInset * 2);

        QPainterPath clipPath;
        clipPath.addRoundedRect(cardRect, radius, radius);

        painter.save();
        painter.setClipPath(clipPath);

        // Card base fill (matches Beacon dark surface for crisp contrast in both Light & Dark themes)
        painter.fillRect(cardRect, QColor(0x23, 0x25, 0x28));

        if (hasPreview)
        {
            painter.fillRect(QRect(0, 0, cardWidth, previewAreaHeight), previewBackground);

            const int previewX = (cardWidth - preview.width()) / 2;
            painter.drawImage(previewX, 0, preview);

            // Subtle divider separating preview image from bottom metadata bar
            painter.setPen(QPen(QColor(0x3F, 0x43, 0x4A), 1));
            painter.drawLine(0, previewAreaHeight, cardWidth, previewAreaHeight);
        }

        // Bottom metadata bar (or full card body for generic files)
        const int footerY = hasPreview ? previewAreaHeight : 0;
        const int actualFooterH = cardHeight - footerY;

        QString extension = QFileInfo(displayName).suffix().toUpper();
        if (extension.isEmpty())
            extension = QStringLiteral("FILE");
        else
            extension = extension.left(4);

        const int badgeSize = 40;
        const int badgeY = footerY + (actualFooterH - badgeSize) / 2;
        const QRect badgeRect(12, badgeY, badgeSize, badgeSize);

        const QColor badgeFill = accentColor.isValid() ? accentColor : QColor(0x2E, 0x8B, 0x82);
        painter.setBrush(badgeFill);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(badgeRect, 7, 7);

        painter.setFont(QFont("Sans Serif", 9, QFont::Bold));
        painter.setPen(Qt::white);
        painter.drawText(badgeRect, Qt::AlignCenter, extension);

        const int textX = 64;
        const int textWidth = cardWidth - textX - 14;
        const int textTopY = footerY + (actualFooterH - 38) / 2;

        QFont nameFont("Sans Serif", 10, QFont::DemiBold);
        painter.setFont(nameFont);
        painter.setPen(QColor(0xF2, 0xEF, 0xEA));

        const QString elidedName = QFontMetrics(nameFont).elidedText(displayName, Qt::ElideMiddle, textWidth);
        painter.drawText(QRect(textX, textTopY, textWidth, 20), Qt::AlignVCenter | Qt::AlignLeft, elidedName);

        const QString sizeText = QLocale().formattedDataSize(QFileInfo(filePath).size());
        QFont sizeFont("Sans Serif", 9, QFont::Medium);
        painter.setFont(sizeFont);
        painter.setPen(QColor(0x9D, 0xA2, 0xA6));
        painter.drawText(QRect(textX, textTopY + 20, textWidth, 18), Qt::AlignVCenter | Qt::AlignLeft, sizeText);

        painter.restore();

        // Crisp theme-matched outer border so cards stand out on both Light and Dark themes
        const QColor strokeColor = borderColor.isValid() ? borderColor : QColor(0x26, 0x24, 0x22);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(strokeColor, 2.0));
        painter.drawRoundedRect(cardRect, radius, radius);

        painter.end();
        return img.save(thumbPath, "PNG");
    }

}