#ifndef THUMBNAILGENERATOR_H
#define THUMBNAILGENERATOR_H

#include <QColor>
#include <QImage>
#include <QString>
#include "notetypes.h"

namespace Beacon::Notes
{

    class ThumbnailGenerator
    {
        public:

            ThumbnailGenerator() = default;

            static QString generateThumbnail(const QString& filePath,
                                             AttachmentType type,
                                             const QString& displayName,
                                             const QColor& borderColor = QColor(0x26, 0x24, 0x22),
                                             const QColor& accentColor = QColor(0x2E, 0x8B, 0x82));

        private:
            static QImage renderPdfPreview(const QString& pdfPath, int maxWidth, int maxHeight);
            static QImage renderVideoPreview(const QString& videoPath, int targetWidth, int maxHeight);
            static bool composePreviewCard(const QImage& preview,
                                           const QString& filePath,
                                           const QString& displayName,
                                           const QString& thumbPath,
                                           const QColor& borderColor,
                                           const QColor& accentColor,
                                           const QColor& previewBackground);

    };

}

#endif // THUMBNAILGENERATOR_H
