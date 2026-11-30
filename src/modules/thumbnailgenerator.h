#ifndef THUMBNAILGENERATOR_H
#define THUMBNAILGENERATOR_H

#include <QString>
#include "notetypes.h"

namespace Beacon::Notes
{

    class ThumbnailGenerator
    {
        public:

            ThumbnailGenerator() = default;

            static QString generateThumbnail(const QString& filePath, AttachmentType type, const QString& displayName);

        private:
            static bool generatePdfThumbnail(const QString& pdfPath,const QString&  thumbPath);
            static bool generateVideoThumbnail(const QString& videoPath, const QString& thumbPath);
            static bool generateFileCardThumbnail(const QString& filePath, const QString& displayName, const QString& thumbPath);

    };

}

#endif // THUMBNAILGENERATOR_H
