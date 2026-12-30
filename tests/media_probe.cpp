#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QTimer>
#include <QDebug>
#include <QSqlQuery>
#include <QSqlDatabase>
#include <QSqlError>
#include <QThread>
#include <cstdio>

#include "core/Paths.h"
#include "core/Database.h"
#include "core/Scanner.h"
#include "core/ImageDecoder.h"
#include "face/FaceService.h"

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() < 3) {
        std::printf("Usage: PhotoLibProbe <mediaDir> <portableRoot> [--noface]\n");
        return 64;
    }
    const QString mediaDir = QDir::cleanPath(args.at(1));
    const QString portableRoot = QDir::cleanPath(args.at(2));
    const bool noFace = args.contains(QStringLiteral("--noface"));
    Paths::setPortableRoot(portableRoot);
    if (!Database::instance().init()) {
        std::printf("DB init failed\n");
        return 2;
    }

    QDir d(mediaDir);
    const QFileInfoList files = d.entryInfoList(QDir::Files, QDir::Name);
    int decodeOk = 0, decodeFail = 0;
    for (const QFileInfo &fi : files) {
        const QString path = QDir::cleanPath(fi.absoluteFilePath());
        if (!ImageDecoder::isSupportedExt(fi.suffix())) continue;
        QString err;
        QElapsedTimer t; t.start();
        int ow = 0, oh = 0;
        QImage img = ImageDecoder::decode(path, 512, false, &ow, &oh, &err);
        const qint64 ms = t.elapsed();
        bool nonBlank = false;
        if (!img.isNull()) {
            const QImage small = img.scaled(16, 16).convertToFormat(QImage::Format_RGB32);
            int minV = 255, maxV = 0;
            for (int y = 0; y < small.height(); ++y)
                for (int x = 0; x < small.width(); ++x) {
                    QRgb p = small.pixel(x, y);
                    int l = (qRed(p) + qGreen(p) + qBlue(p)) / 3;
                    minV = qMin(minV, l); maxV = qMax(maxV, l);
                }
            nonBlank = (maxV - minV) > 3 || maxV > 8;
        }
        if (!img.isNull() && nonBlank) ++decodeOk; else ++decodeFail;
        std::printf("[DECODE] %-32s %-6s -> %s size=%dx%d orig=%dx%d ms=%lld nonBlank=%d %s\n",
                    fi.fileName().toUtf8().constData(), fi.suffix().toLower().toUtf8().constData(),
                    (!img.isNull() && nonBlank) ? "OK" : "FAIL", img.width(), img.height(), ow, oh,
                    (long long)ms, int(nonBlank), err.toUtf8().constData());
        fflush(stdout);
    }

    Scanner scanner;
    scanner.scanFolders(QStringList{mediaDir}, false);
    PhotoFilter pf; pf.showDuplicates = true;
    std::printf("[SCAN] indexed photos in DB: %d\n", Database::instance().queryPhotos(pf).size());
    fflush(stdout);

    if (!noFace) {
        FaceService fs;
        fs.startScan();
        QElapsedTimer all; all.start();
        while (all.elapsed() < 180000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            if (Database::instance().unprocessedFacePhotoCount() == 0 && !fs.isRunning()) break;
            QThread::msleep(200);
        }
        fs.stopScan();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        std::printf("[FACE] status=%s persons=%d\n", fs.statusText().toUtf8().constData(), int(Database::instance().personsWithCount().size()));
        // Use a fresh connection on this thread to inspect clusters
        QSqlDatabase raw = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("probe_conn"));
        raw.setDatabaseName(Paths::dbPath());
        if (!raw.open()) std::printf("[FACE] raw db open failed: %s\n", raw.lastError().text().toUtf8().constData());
        QSqlQuery q(raw);
        q.exec(QStringLiteral("SELECT f.person_id, ph.file_name, f.x, f.y, f.w, f.h FROM faces f JOIN photos ph ON ph.id=f.photo_id ORDER BY f.person_id, ph.file_name"));
        int faceCount = 0;
        while (q.next()) {
            ++faceCount;
            std::printf("[FACE] person=%lld file=%s box=(%.3f,%.3f,%.3f,%.3f)\n",
                        (long long)q.value(0).toLongLong(), q.value(1).toString().toUtf8().constData(),
                        q.value(2).toDouble(), q.value(3).toDouble(), q.value(4).toDouble(), q.value(5).toDouble());
        }
        std::printf("[FACE] total face records: %d\n", faceCount);
    }
    fflush(stdout);
    return decodeFail > 0 ? 3 : 0;
}
