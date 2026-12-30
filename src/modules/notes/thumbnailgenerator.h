#ifndef THUMBNAILGENERATOR_H
#define THUMBNAILGENERATOR_H

#include <QColor>
#include <QImage>
#include <QString>

#include "notetypes.h"

namespace Beacon::Notes
{
    // Generates theme-aware Paper & Ink preview cards for PDF, video, and file attachments.
    class ThumbnailGenerator
    {
    public:
        static QString generateThumbnail(const QString& filePath,
                                         AttachmentType type,
                                         const QString& displayName,
                                         bool isDarkMode = false,
                                         const QColor& accentColor = QColor(0x2E, 0x8B, 0x82),
                                         const QColor& footerColor = QColor(),
                                         bool reuseExistingPreview = false);

    private:
        static QImage renderPdfPreview(const QString& pdfPath, int maxWidth, int maxHeight);
        static QImage renderVideoPreview(const QString& videoPath, int targetWidth, int maxHeight);
        static bool composePreviewCard(const QImage& preview,
                                       AttachmentType type,
                                       const QString& filePath,
                                       const QString& displayName,
                                       const QString& thumbPath,
                                       bool isDarkMode,
                                       const QColor& accentColor,
                                       const QColor& footerColor);
    };
} // namespace Beacon::Notes

#endif // THUMBNAILGENERATOR_H
