#include "thumbnailgenerator.h"
#include <QImage>
#include <QPainter>
#include <QFont>
#include <QFontMetrics>
#include <QFileInfo>
#include <QColor>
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

    QString ThumbnailGenerator::generateThumbnail(const QString &filePath, AttachmentType type, const QString &displayName)
    {
        const QString thumbPath = filePath + ".thumb.png";
        bool ok = false;

        if(type == AttachmentType::Pdf)
        {
            ok = generatePdfThumbnail(filePath, thumbPath);
        }
        else if(type == AttachmentType::Video)
        {
            ok = generateVideoThumbnail(filePath, thumbPath);
        }

        if(!ok)
        {
            ok = generateFileCardThumbnail(filePath, displayName, thumbPath);
        }

        return ok ? thumbPath : QString();
    }


    bool ThumbnailGenerator::generatePdfThumbnail(const QString &pdfPath, const QString &thumbPath)
    {

        #ifdef BEACON_HAS_QTPDF
            QPdfDocument doc;
            if (doc.load(pdfPath) != QPdfDocument::Error::None || doc.pageCount() <= 0) return false;
            QSizeF pageSize = doc.pagePointSize(0);
            QSize targetSize = pageSize.scaled(320, 450, Qt::KeepAspectRatio).toSize();

            if(targetSize.isEmpty()) return false;

            QImage pageImg = doc.render(0, targetSize);
            if(pageImg.isNull()) return false;

            QImage canvas(pageImg.size(), QImage::Format_ARGB32);
            canvas.fill(Qt::white);

            QPainter painter(&canvas);

            painter.drawImage(0, 0, pageImg);

            painter.end();
            return canvas.save(thumbPath, "PNG");
        #else
            Q_UNUSED(pdfPath)
            Q_UNUSED(thumbPath)
            return false;
        #endif
    }


    bool ThumbnailGenerator::generateVideoThumbnail(const QString &videoPath, const QString &thumbPath)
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

                             QImage img = frame.toImage();
                             if (!img.isNull()) {
                                 captured = img;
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
            return false;

        QImage scaled = captured.scaledToWidth(320, Qt::SmoothTransformation);
        return scaled.save(thumbPath, "PNG");
    }


    bool ThumbnailGenerator::generateFileCardThumbnail(const QString &filePath, const QString &displayName, const QString &thumbPath)
    {
        QImage img(320, 68, QImage::Format_ARGB32);
        img.fill(Qt::transparent);

        QPainter painter(&img);
        painter.setRenderHint(QPainter::Antialiasing);

        painter.setBrush(QColor(0x26, 0x26, 0x26));
        painter.setPen(QPen(QColor(0x3D, 0x3D, 0x3D), 1));
        painter.drawRoundedRect(1, 1, img.width() - 2, img.height() - 2, 8, 8);

        QString extension = QFileInfo(displayName).suffix().toUpper();

        if(extension.isEmpty())
        {
            extension = "FILE";
        }
        else
        {
            extension = extension.left(4);
        }

        QRect badgeRect(12, 12, 44, 44);
        painter.setBrush(QColor(0xE6, 0x7E, 0x22));
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(badgeRect, 8, 8);

        painter.setFont(QFont("Sans Serif", 9, QFont::Bold));
        painter.setPen(Qt::white);
        painter.drawText(badgeRect, Qt::AlignCenter, extension);

        QFont nameFont("Sans Serif", 10, QFont::DemiBold);
        painter.setFont(nameFont);
        painter.setPen(QColor(0xF3, 0xF4, 0xF6));

        QString elidedName = QFontMetrics(nameFont).elidedText(displayName, Qt::ElideMiddle, 236);
        painter.drawText(QRect(68, 14, 236, 22), Qt::AlignVCenter | Qt::AlignLeft, elidedName);

        QString sizeText = QLocale().formattedDataSize(QFileInfo(filePath).size());
        QFont sizeFont("Sans Serif", 9, QFont::DemiBold);
        painter.setFont(sizeFont);
        painter.setPen(QColor(0x9C, 0xA3, 0xAF));
        painter.drawText(QRect(68, 36, 236, 18), Qt::AlignVCenter | Qt::AlignLeft, sizeText);

        painter.end();
        return img.save(thumbPath, "PNG");

    }


}