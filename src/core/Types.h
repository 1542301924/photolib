#pragma once
#include <QString>
#include <QVariantMap>
#include <QDateTime>
#include <QUrl>

namespace FilterKind {
enum Type {
    Timeline = 0,   // normal time stream
    Album = 1,
    Tag = 2,
    Person = 3,
    Favorite = 4,
    Recent = 5,     // recent imports (created_at)
    Missing = 6,    // location lost items
    LibraryFolder = 7
};
}

enum class TimeGrouping { Year = 0, Month = 1, Day = 2, All = 3 };

struct PhotoRecord {
    qint64 id = 0;
    QString path;
    QString fileName;
    QString ext;
    qint64 size = 0;
    qint64 mtime = 0;
    int width = 0;
    int height = 0;
    qint64 dateTaken = 0;   // ms since epoch
    bool dateIsExif = false;
    bool dateCustom = false;
    QString hash;
    int orientation = 1;
    QString cameraMake;
    QString cameraModel;
    QString lens;
    double focal = 0;
    double aperture = 0;
    QString shutter;
    int iso = 0;
    bool isFavorite = false;
    bool isMissing = false;
    bool faceScanned = false;
    qint64 createdAt = 0;

    QVariantMap toVariantMap() const {
        QVariantMap m;
        m[QStringLiteral("photoId")] = id;
        m[QStringLiteral("path")] = path;
        m[QStringLiteral("fileName")] = fileName;
        m[QStringLiteral("ext")] = ext;
        m[QStringLiteral("size")] = size;
        m[QStringLiteral("mtime")] = mtime;
        m[QStringLiteral("width")] = width;
        m[QStringLiteral("height")] = height;
        m[QStringLiteral("dateTaken")] = dateTaken;
        QDateTime dt = QDateTime::fromMSecsSinceEpoch(dateTaken);
        m[QStringLiteral("dateText")] = dt.toString(QStringLiteral("yyyy年M月d日 HH:mm"));
        m[QStringLiteral("dayKey")] = dt.toString(QStringLiteral("yyyy-MM-dd"));
        m[QStringLiteral("dateIsExif")] = dateIsExif;
        m[QStringLiteral("dateCustom")] = dateCustom;
        m[QStringLiteral("isFavorite")] = isFavorite;
        m[QStringLiteral("isMissing")] = isMissing;
        m[QStringLiteral("cameraMake")] = cameraMake;
        m[QStringLiteral("cameraModel")] = cameraModel;
        m[QStringLiteral("lens")] = lens;
        m[QStringLiteral("focal")] = focal;
        m[QStringLiteral("aperture")] = aperture;
        m[QStringLiteral("shutter")] = shutter;
        m[QStringLiteral("iso")] = iso;
        m[QStringLiteral("extUpper")] = ext.toUpper();
        m[QStringLiteral("isGif")] = (ext.compare(QLatin1String("gif"), Qt::CaseInsensitive) == 0);
        m[QStringLiteral("fileUrl")] = QUrl::fromLocalFile(path).toString();
        m[QStringLiteral("sizeText")] = formatSize(size);
        return m;
    }

    static QString formatSize(qint64 bytes) {
        if (bytes <= 0) return QString();
        const double mb = bytes / (1024.0 * 1024.0);
        if (mb >= 1.0) return QString::number(mb, 'f', 1) + QStringLiteral(" MB");
        return QString::number(bytes / 1024.0, 'f', 0) + QStringLiteral(" KB");
    }
};
