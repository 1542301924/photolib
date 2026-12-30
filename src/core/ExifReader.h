#pragma once
#include <QByteArray>
#include <QString>
class QImage;

struct ExifInfo {
    qint64 dateTimeMs = 0;
    bool hasDate = false;
    int orientation = 1;
    int width = 0;
    int height = 0;
    QString make;
    QString model;
    QString lens;
    double focal = 0;
    double aperture = 0;
    QString shutter;
    int iso = 0;
    double gpsLat = 0;
    double gpsLon = 0;
    bool hasGps = false;
};

class ExifReader {
public:
    static ExifInfo readFromFile(const QString &path);
    static ExifInfo parseJpegBytes(const QByteArray &data);
    // Handles raw TIFF header, Exif\0\0 prefixed TIFF, or HEIF 4-byte offset prefix
    static ExifInfo parseExifBlob(const QByteArray &blob);
    static ExifInfo parseTiff(const uchar *data, qsizetype size);
    static QImage applyOrientation(const QImage &img, int orientation);
};
