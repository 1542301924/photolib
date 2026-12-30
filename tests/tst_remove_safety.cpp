#include <QTest>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QSettings>
#include <QSqlQuery>
#include <QSqlDatabase>
#include <QVariantMap>
#include <QDebug>
#include <memory>
#include <functional>

#include "core/Paths.h"
#include "core/Database.h"
#include "core/LibraryController.h"

namespace {
static QStringList snapshotTree(const QString &root) {
    QStringList lines;
    std::function<void(const QString &)> walk = [&](const QString &dirPath) {
        QDir d(dirPath);
        lines.append(QStringLiteral("DIR  ") + QDir(root).relativeFilePath(d.absolutePath()).replace(QLatin1Char('\\'), QLatin1Char('/')));
        const QFileInfoList entries = d.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::Name);
        for (const QFileInfo &fi : entries) {
            if (fi.isDir()) {
                walk(fi.absoluteFilePath());
            } else {
                QFile f(fi.absoluteFilePath());
                f.open(QIODevice::ReadOnly);
                const QByteArray content = f.readAll();
                f.close();
                const QString rel = QDir(root).relativeFilePath(fi.absoluteFilePath()).replace(QLatin1Char('\\'), QLatin1Char('/'));
                lines.append(QStringLiteral("FILE %1 size=%2 sha256=%3")
                                 .arg(rel)
                                 .arg(content.size())
                                 .arg(QString::fromLatin1(QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex())));
            }
        }
    };
    walk(root);
    std::sort(lines.begin(), lines.end());
    return lines;
}

static QVariantList toVariantList(const QList<qint64> &ids) {
    QVariantList out;
    for (qint64 id : ids) out.append(id);
    return out;
}
}

class RemoveSafetyTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        const QString portablePath = QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/_safety_portable_root"));
        QDir(portablePath).removeRecursively();
        QDir().mkpath(portablePath);
        Paths::setPortableRoot(portablePath);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, Paths::dataDir());
        QVERIFY(Database::instance().init());
    }

    void cleanupTestCase() {
        // Portable DB folder is cleaned externally after process exit (SQLite handles released on exit).
    }

    void testRemoveNeverDeletesLocalFoldersOrFiles() {
        QTemporaryDir userDir;
        QVERIFY(userDir.isValid());
        const QString photoRoot = QDir::cleanPath(userDir.filePath(QStringLiteral("我的本地照片库")));
        QVERIFY(QDir().mkpath(photoRoot));

        // Nested Chinese folders, spaces, mixed formats, non-image files, hidden file, empty subfolders
        const QStringList relImages = {
            QStringLiteral("2024 春节/旅行 大理/IMG_001.jpg"),
            QStringLiteral("2024 春节/旅行 大理/IMG_002.jpg"),
            QStringLiteral("2024 春节/旅行 大理/IMG_003.jpg"),
            QStringLiteral("2024 春节/旅行 大理/IMG_004.jpg"),
            QStringLiteral("2024 春节/旅行 大理/IMG_005.jpg"),
            QStringLiteral("2024 春节/家人 聚会/IMG_010.jpg"),
            QStringLiteral("2024 春节/家人 聚会/IMG_011.jpg"),
            QStringLiteral("2024 春节/家人 聚会/IMG_012.jpg"),
            QStringLiteral("2025 夏天/海边 日落/图 1.png"),
            QStringLiteral("2025 夏天/海边 日落/图 2.png"),
            QStringLiteral("2025 夏天/海边 日落/图 3.png"),
            QStringLiteral("2025 夏天/海边 日落/图 4.png")
        };
        int idx = 0;
        for (const QString &rel : relImages) {
            const QString full = QDir(photoRoot).filePath(rel);
            QVERIFY(QDir().mkpath(QFileInfo(full).absolutePath()));
            QImage img(320 + (idx % 3) * 40, 240, QImage::Format_RGB32);
            img.fill(QColor::fromHsv((idx * 31) % 360, 180, 210));
            QVERIFY(img.save(full));
            ++idx;
        }
        auto writeText = [](const QString &p, const QByteArray &bytes) {
            QFile f(p);
            if (!f.open(QIODevice::WriteOnly)) return false;
            f.write(bytes);
            f.close();
            return true;
        };
        QVERIFY(writeText(QDir(photoRoot).filePath(QStringLiteral("说明文档.txt")), QByteArray("这是用户的说明文档，绝不能被删除。")));
        QVERIFY(writeText(QDir(photoRoot).filePath(QStringLiteral("2024 春节/配置 备份.json")), QByteArray("{\"keep\":true,\"owner\":\"user\"}")));
        QVERIFY(writeText(QDir(photoRoot).filePath(QStringLiteral(".keep")) , QByteArray("hidden-marker")));
        QVERIFY(QDir().mkpath(QDir(photoRoot).filePath(QStringLiteral("空文件夹/空的子目录"))));

        const QStringList snapBefore = snapshotTree(photoRoot);
        QVERIFY(snapBefore.size() >= 20);

        {
            LibraryController library;
            QVERIFY(library.addSourceFolder(photoRoot));
            QElapsedTimer timer; timer.start();
            while (timer.elapsed() < 20000) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
                PhotoFilter allPf; allPf.showDuplicates = true;
                if (Database::instance().queryPhotos(allPf).size() == relImages.size() && !library.isScanning()) break;
                QThread::msleep(40);
            }
            PhotoFilter allPf; allPf.showDuplicates = true;
            QList<PhotoRecord> allRecs = Database::instance().queryPhotos(allPf);
            QCOMPARE(allRecs.size(), relImages.size());
            // Scanning itself must not create thumbnails or temp files inside the user folder
            QCOMPARE(snapshotTree(photoRoot), snapBefore);

            QList<qint64> allIds;
            QVariantList allVarIds;
            for (const PhotoRecord &r : allRecs) { allIds.append(r.id); allVarIds.append(r.id); }
            const qint64 albumId = library.createAlbum(QStringLiteral("安全测试相簿"), 0);
            QVERIFY(albumId > 0);
            library.addToAlbum(albumId, allVarIds.mid(0, 6));
            library.addTag(allVarIds.mid(0, 8), QStringLiteral("重要"));
            library.setFavorite(allVarIds.mid(0, 4), true);

            // --- Step A: Remove 7 of 12 from library via controller entry point (same as QML dialog callback) ---
            const QVariantList remove7 = allVarIds.mid(0, 7);
            const QList<qint64> remove7Ids = [&]() { QList<qint64> l; for (int i = 0; i < 7; ++i) l.append(allIds.at(i)); return l; }();
            library.removeFromLibrary(remove7);
            QCOMPARE(Database::instance().queryPhotos(allPf).size(), 5);
            for (qint64 id : remove7Ids) QVERIFY(Database::instance().photoById(id).id == 0);
            // Disk must be byte-for-byte identical (folders, non-images, hidden files, all 12 photos intact)
            QCOMPARE(snapshotTree(photoRoot), snapBefore);
            qInfo() << "[PASS] Step A: removeFromLibrary(7 photos) removed only index rows; disk tree identical.";

            // SQL cascade check: no orphan album_photos or photo_tags rows reference removed photo IDs
            {
                QSqlDatabase raw = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("safety_check_conn"));
                raw.setDatabaseName(Paths::dbPath());
                QVERIFY(raw.open());
                for (qint64 id : remove7Ids) {
                    QSqlQuery q(raw);
                    q.prepare(QStringLiteral("SELECT (SELECT COUNT(*) FROM album_photos WHERE photo_id=?) + (SELECT COUNT(*) FROM photo_tags WHERE photo_id=?)"));
                    q.addBindValue(id); q.addBindValue(id);
                    QVERIFY(q.exec() && q.next());
                    QCOMPARE(q.value(0).toInt(), 0);
                }
                raw.close();
            }
            QSqlDatabase::removeDatabase(QStringLiteral("safety_check_conn"));

            // --- Step B: Re-scan source proves original files were never moved or deleted ---
            library.scanNow();
            timer.restart();
            while (timer.elapsed() < 20000) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
                if (Database::instance().queryPhotos(allPf).size() == relImages.size() && !library.isScanning()) break;
                QThread::msleep(40);
            }
            QCOMPARE(Database::instance().queryPhotos(allPf).size(), relImages.size());
            QCOMPARE(snapshotTree(photoRoot), snapBefore);
            qInfo() << "[PASS] Step B: re-scan re-indexed all 12 files from original locations (proof files stayed on disk).";

            // --- Step C: Remove all 12 from library ---
            allIds.clear(); allVarIds.clear();
            for (const PhotoRecord &r : Database::instance().queryPhotos(allPf)) { allIds.append(r.id); allVarIds.append(r.id); }
            library.removeFromLibrary(allVarIds);
            QCOMPARE(Database::instance().queryPhotos(allPf).size(), 0);
            QCOMPARE(snapshotTree(photoRoot), snapBefore);
            qInfo() << "[PASS] Step C: removeFromLibrary(all 12) left all files and folders untouched on disk.";

            // --- Step D: Remove entire source folder index via removeSource (sidebar x button backend) ---
            library.scanNow();
            timer.restart();
            while (timer.elapsed() < 20000) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
                if (Database::instance().queryPhotos(allPf).size() == relImages.size() && !library.isScanning()) break;
                QThread::msleep(40);
            }
            QCOMPARE(Database::instance().queryPhotos(allPf).size(), relImages.size());
            const QVariantList srcs = Database::instance().sources();
            QCOMPARE(srcs.size(), 1);
            const qint64 srcId = srcs.first().toMap().value(QStringLiteral("id")).toLongLong();
            library.removeSource(srcId);
            QCOMPARE(Database::instance().queryPhotos(allPf).size(), 0);
            QCOMPARE(Database::instance().sources().size(), 0);
            QCOMPARE(snapshotTree(photoRoot), snapBefore);
            QVERIFY(QFileInfo::exists(QDir(photoRoot).filePath(QStringLiteral("空文件夹/空的子目录"))));
            QVERIFY(QFileInfo::exists(QDir(photoRoot).filePath(QStringLiteral(".keep"))));
            qInfo() << "[PASS] Step D: removeSource removed only index + source entry; all folders/files (incl. empty dirs & hidden files) intact.";

            Q_UNUSED(allIds);
        }
        // Final check after LibraryController destruction as well
        QCOMPARE(snapshotTree(photoRoot), snapBefore);
    }

private:

};

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("PhotoLibSafetyTest"));
    QCoreApplication::setApplicationName(QStringLiteral("PhotoLibRemoveSafety"));
    RemoveSafetyTest tc;
    return QTest::qExec(&tc, argc, argv);
}
#include "tst_remove_safety.moc"
