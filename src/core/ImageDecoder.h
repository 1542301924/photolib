#pragma once
#include <QImage>
#include <QString>
#include <QStringList>

class ImageDecoder {
public:
    // Decodes an image. targetSize <= 0 means native resolution (viewer 100%).
    // fullResolution=true forces LibRaw full decode instead of embedded preview.
    static QImage decode(const QString &path, int targetSize, bool fullResolution = false,
                         int *outOrigW = nullptr, int *outOrigH = nullptr,
                         QString *error = nullptr);

    // Extracts embedded thumbnail or decodes small preview for HEIC/RAW, returns dimensions.
    static bool readDimensions(const QString &path, int &w, int &h);

    static bool isSupportedExt(const QString &extLower);
    static bool isHeicExt(const QString &extLower);
    static bool isRawExt(const QString &extLower);
    static QStringList supportedExtensions();
};
