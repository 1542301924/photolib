#include "Paths.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QUuid>
#include <QDebug>

namespace Paths {
static QString g_portableRoot;
static bool g_fallbackComputed = false;
static bool g_isFallback = false;

void setPortableRoot(const QString &dir) {
    g_portableRoot = QDir::cleanPath(QFileInfo(dir).absoluteFilePath());
}

QString portableRoot() {
    if (g_portableRoot.isEmpty()) {
        const QStringList args = QCoreApplication::arguments();
        for (int i = 0; i + 1 < args.size(); ++i) {
            if (args.at(i) == QLatin1String("--portable-root")) {
                setPortableRoot(args.at(i + 1));
                break;
            }
        }
    }
    if (g_portableRoot.isEmpty())
        g_portableRoot = QCoreApplication::applicationDirPath();
    return g_portableRoot;
}

bool ensureDir(const QString &path) {
    QDir d(path);
    return d.exists() || d.mkpath(QStringLiteral("."));
}

bool isDirWritable(const QString &path) {
    if (!ensureDir(path)) return false;
    const QString probe = QDir(path).filePath(QStringLiteral(".write_probe_%1.tmp").arg(QUuid::createUuid().toString(QUuid::Id128)));
    QFile f(probe);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write("ok", 2);
    f.close();
    return QFile::remove(probe);
}

QString dataDir() {
    static QString cached;
    if (!cached.isEmpty()) return cached;
    const QString candidate = QDir(portableRoot()).filePath(QStringLiteral("data"));
    if (isDirWritable(candidate)) {
        g_isFallback = false;
        cached = QDir::cleanPath(candidate);
        return cached;
    }
    const QString fallback = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                             + QStringLiteral("/data");
    ensureDir(fallback);
    g_isFallback = true;
    cached = QDir::cleanPath(fallback);
    qWarning() << "Portable data dir not writable, falling back to" << cached;
    return cached;
}

bool isDataDirFallback() {
    dataDir();
    return g_isFallback;
}

QString cacheDir() {
    const QString p = QDir(dataDir()).filePath(QStringLiteral("cache"));
    ensureDir(p);
    return p;
}

QString thumbCacheDir() {
    const QString p = QDir(cacheDir()).filePath(QStringLiteral("thumbs"));
    ensureDir(p);
    return p;
}

QString dbPath() {
    return QDir(dataDir()).filePath(QStringLiteral("photolib.sqlite"));
}

QString libraryDir() {
    const QString p = QDir(dataDir()).filePath(QStringLiteral("Library"));
    ensureDir(p);
    return p;
}

QString modelsDir() {
    const QString env = qEnvironmentVariable("PHOTOLIB_MODELS_DIR");
    if (!env.isEmpty()) return env;
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("models"));
}

QString onnxDllPath() {
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("onnxruntime.dll"));
}
}
