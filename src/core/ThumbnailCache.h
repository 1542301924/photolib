#pragma once
#include <QImage>
#include <QString>
#include <QCache>
#include <QMutex>

class ThumbnailCache {
public:
    static ThumbnailCache &instance();

    QString keyFor(const QString &path, qint64 size, qint64 mtime, int dim) const;
    QImage load(const QString &path, qint64 size, qint64 mtime, int dim) const; // null if not cached
    void store(const QString &path, qint64 size, qint64 mtime, int dim, const QImage &img);
    void prune(qint64 maxBytes = 2LL * 1024 * 1024 * 1024);

private:
    ThumbnailCache();
    mutable QMutex m_memMutex;
    QCache<QString, QImage> *m_mem;
};
