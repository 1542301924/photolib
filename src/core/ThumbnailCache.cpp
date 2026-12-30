#include "ThumbnailCache.h"
#include "Paths.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QFile>
#include <QDateTime>
#include <QVector>
#include <algorithm>

ThumbnailCache &ThumbnailCache::instance() {
    static ThumbnailCache c;
    return c;
}

ThumbnailCache::ThumbnailCache() {
    m_mem = new QCache<QString, QImage>();
    m_mem->setMaxCost(131072); // ~128 MB in KB
}

QString ThumbnailCache::keyFor(const QString &path, qint64 size, qint64 mtime, int dim) const {
    const QByteArray raw = QStringLiteral("%1|%2|%3|%4").arg(path).arg(size).arg(mtime).arg(dim).toUtf8();
    return QString::fromLatin1(QCryptographicHash::hash(raw, QCryptographicHash::Sha1).toHex());
}

QImage ThumbnailCache::load(const QString &path, qint64 size, qint64 mtime, int dim) const {
    const QString k = keyFor(path, size, mtime, dim);
    {
        QMutexLocker lock(&m_memMutex);
        QImage *hit = m_mem->object(k);
        if (hit) return *hit;
    }
    const QString dirPath = QDir(Paths::thumbCacheDir()).filePath(k.left(2));
    const QString filePath = QDir(dirPath).filePath(k + QStringLiteral(".webp"));
    QImage img;
    if (img.load(filePath, "webp")) {
        QMutexLocker lock(&m_memMutex);
        m_mem->insert(k, new QImage(img), img.width() * img.height() * 4 / 1024 + 1);
        return img;
    }
    return QImage();
}

void ThumbnailCache::store(const QString &path, qint64 size, qint64 mtime, int dim, const QImage &img) {
    if (img.isNull()) return;
    const QString k = keyFor(path, size, mtime, dim);
    {
        QMutexLocker lock(&m_memMutex);
        m_mem->insert(k, new QImage(img), img.width() * img.height() * 4 / 1024 + 1);
    }
    const QString dirPath = QDir(Paths::thumbCacheDir()).filePath(k.left(2));
    Paths::ensureDir(dirPath);
    QSaveFile f(QDir(dirPath).filePath(k + QStringLiteral(".webp")));
    if (f.open(QIODevice::WriteOnly)) {
        img.save(&f, "webp", 85);
        f.commit();
    }
}

void ThumbnailCache::prune(qint64 maxBytes) {
    const QDir root(Paths::thumbCacheDir());
    struct Entry { QString path; QDateTime access; qint64 size; };
    QVector<Entry> files;
    qint64 total = 0;
    const QStringList subDirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &sd : subDirs) {
        const QDir d(root.filePath(sd));
        for (const QFileInfo &fi : d.entryInfoList(QStringList() << QStringLiteral("*.webp"), QDir::Files)) {
            files.append({fi.absoluteFilePath(), fi.lastRead(), fi.size()});
            total += fi.size();
        }
    }
    if (total <= maxBytes) return;
    std::sort(files.begin(), files.end(), [](const Entry &a, const Entry &b) { return a.access < b.access; });
    qint64 toFree = total - (maxBytes * 7 / 10);
    for (const Entry &e : files) {
        if (toFree <= 0) break;
        if (QFile::remove(e.path)) toFree -= e.size;
    }
}
