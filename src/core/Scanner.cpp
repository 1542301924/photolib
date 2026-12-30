#include "Scanner.h"
#include "Database.h"
#include "ExifReader.h"
#include "ImageDecoder.h"
#include "Paths.h"
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFile>
#include <QCryptographicHash>
#include <QDateTime>
#include <QCoreApplication>
#include <QEventLoop>
#include <QMetaObject>
#include <QThread>
#include <QDebug>

QString computeFastHash(const QString &path, qint64 fileSize) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    QCryptographicHash sha(QCryptographicHash::Sha1);
    const QByteArray sizeBytes = QByteArray::number(fileSize) + QByteArray(1, '|');
    sha.addData(sizeBytes);
    const qint64 chunk = 128 * 1024;
    sha.addData(f.read(chunk));
    if (fileSize > chunk * 2) {
        f.seek(fileSize / 2 - chunk / 2);
        sha.addData(f.read(chunk));
        f.seek(qMax<qint64>(0, fileSize - chunk));
        sha.addData(f.read(chunk));
    } else {
        f.seek(0);
        sha.addData(f.readAll());
    }
    return QString::fromLatin1(sha.result().toHex());
}

Scanner::Scanner(QObject *parent) : QObject(parent) {}

Scanner::~Scanner() { stopWorker(); }

void Scanner::startWorker() {
    if (m_thread) return;
    m_thread = new QThread();
    m_thread->setObjectName(QStringLiteral("ScannerThread"));
    moveToThread(m_thread);
    m_thread->start();
}

void Scanner::stopWorker() {
    m_cancel = true;
    if (m_thread) {
        m_thread->quit();
        m_thread->wait(4000);
        delete m_thread;
        m_thread = nullptr;
    }
}

void Scanner::requestCancel() { m_cancel = true; }

bool Scanner::processFile(const QString &path, const QHash<QString, QPair<qint64, qint64>> &statMap, bool force) {
    QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) return false;
    const QString cleanPath = QDir::cleanPath(fi.absoluteFilePath());
    const qint64 mtime = fi.lastModified().toMSecsSinceEpoch();
    const qint64 size = fi.size();

    if (!force && statMap.contains(cleanPath)) {
        const auto prev = statMap.value(cleanPath);
        if (prev.first == mtime && prev.second == size) return false; // unchanged
    }

    PhotoRecord rec;
    rec.path = cleanPath;
    rec.fileName = fi.fileName();
    rec.ext = fi.suffix().toLower();
    rec.size = size;
    rec.mtime = mtime;
    rec.createdAt = QDateTime::currentMSecsSinceEpoch();
    rec.hash = computeFastHash(cleanPath, size);

    ExifInfo ex = ExifReader::readFromFile(cleanPath);
    rec.orientation = ex.orientation;
    if (ex.hasDate) { rec.dateTaken = ex.dateTimeMs; rec.dateIsExif = true; }
    else { rec.dateTaken = mtime; rec.dateIsExif = false; }
    rec.width = ex.width;
    rec.height = ex.height;
    rec.cameraMake = ex.make;
    rec.cameraModel = ex.model;
    rec.lens = ex.lens;
    rec.focal = ex.focal;
    rec.aperture = ex.aperture;
    rec.shutter = ex.shutter;
    rec.iso = ex.iso;
    if (rec.width <= 0 || rec.height <= 0) {
        ImageDecoder::readDimensions(cleanPath, rec.width, rec.height);
    }
    Database::instance().upsertPhoto(rec);
    return true;
}

void Scanner::scanFolders(const QStringList &rootsIn, bool pruneMissing) {
    QStringList roots = rootsIn;
    QMutexLocker plock(&m_pendingMutex);
    if (m_scanning.load()) {
        for (const QString &r : rootsIn)
            if (!m_pendingRoots.contains(r, Qt::CaseInsensitive)) m_pendingRoots.append(r);
        m_pendingPrune = m_pendingPrune || pruneMissing;
        m_hasPending = true;
        return;
    }
    m_cancel = false;
    m_scanning = true;
    m_hasPending = false;
    m_pendingRoots.clear();
    plock.unlock();

    int totalChanged = 0, totalRelinked = 0;
    while (true) {
        const bool pruneThis = pruneMissing;
        emit scanStarted();

        const QString dataDirNorm = QDir::cleanPath(Paths::dataDir()).toLower();
        QList<QString> allFiles;
        allFiles.reserve(100000);
        const QStringList exts = ImageDecoder::supportedExtensions();

        for (const QString &rootIn : roots) {
            if (m_cancel.load()) break;
            const QString root = QDir::cleanPath(QFileInfo(rootIn).absoluteFilePath());
            if (!QFileInfo::exists(root)) continue;
            QStringList dirStack{root};
            while (!dirStack.isEmpty()) {
                if (m_cancel.load()) break;
                const QString curDir = dirStack.takeLast();
                QDir d(curDir);
                const QFileInfoList entries = d.entryInfoList(
                    QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
                for (const QFileInfo &fi : entries) {
                    const QString p = QDir::cleanPath(fi.absoluteFilePath());
                    const QString lp = p.toLower();
                    if (fi.isDir()) {
                        const QString name = fi.fileName();
                        if (lp == dataDirNorm || lp.startsWith(dataDirNorm + QLatin1Char('/')) ||
                            name.startsWith(QLatin1Char('.')) ||
                            name.compare(QStringLiteral("$RECYCLE.BIN"), Qt::CaseInsensitive) == 0 ||
                            name.compare(QStringLiteral("System Volume Information"), Qt::CaseInsensitive) == 0)
                            continue;
                        dirStack.append(p);
                        continue;
                    }
                    if (lp.startsWith(dataDirNorm + QLatin1Char('/'))) continue;
                    if (fi.fileName().startsWith(QLatin1Char('.'))) continue;
                    if (exts.contains(fi.suffix().toLower())) allFiles.append(p);
                }
            }
        }

        auto &db = Database::instance();
        const auto statMap = db.loadPhotoStatIndex();
        int changed = 0;
        const int total = allFiles.size();
        QSet<QString> foundPaths;
        foundPaths.reserve(total);

        for (int i = 0; i < total; ++i) {
            if (m_cancel.load()) break;
            const QString &p = allFiles.at(i);
            foundPaths.insert(p);
            try {
                if (processFile(p, statMap, false)) ++changed;
            } catch (...) {
                qWarning() << "Error processing file:" << p;
            }
            if (i % 40 == 0 || i == total - 1) {
                emit scanProgress(i + 1, total, p);
                QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            }
            if (changed > 0 && changed % 500 == 0) emit scanBatchCommitted();
        }

        int relinked = 0;
        if (!m_cancel.load()) {
            if (pruneMissing) db.setMissingForUnfound(roots, foundPaths);
            relinked = db.relinkMissingByHash();
            emit scanBatchCommitted();
        }
    
        totalChanged += changed;
        totalRelinked += relinked;

        QMutexLocker lock(&m_pendingMutex);
        if (m_hasPending && !m_cancel.load()) {
            roots = m_pendingRoots;
            pruneMissing = m_pendingPrune;
            m_hasPending = false;
            m_pendingRoots.clear();
            m_pendingPrune = false;
            continue;
        }
        m_hasPending = false;
        m_pendingRoots.clear();
        m_pendingPrune = false;
        break;
    }
    m_scanning = false;
    emit scanFinished(totalChanged, totalRelinked);
}
