#include <QtTest/QtTest>
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QDateTime>
#include <QSqlQuery>
#include <cstring>

#include "core/Paths.h"
#include "core/ExifReader.h"
#include "core/ImageDecoder.h"
#include "core/Database.h"
#include "core/Scanner.h"
#include "core/NativeOps.h"
#include "face/FaceService.h"

namespace {
void put16(QByteArray &b, qsizetype off, quint16 v) {
    b[off] = char(v & 0xFF); b[off + 1] = char((v >> 8) & 0xFF);
}
void put32(QByteArray &b, qsizetype off, quint32 v) {
    for (int i = 0; i < 4; ++i) b[off + i] = char((v >> (8 * i)) & 0xFF);
}

QByteArray makeSyntheticExifTiff() {
    // TIFF header (8) + IFD0 with 3 entries (2+36+4=42) at offset 8 -> IFD0 ends at 50
    // Exif IFD at offset 50 with 3 entries (2+36+4=42) -> ends at 92
    // Strings pool at 92
    QByteArray t(200, '\0');
    t[0] = 'I'; t[1] = 'I'; put16(t, 2, 42); put32(t, 4, 8);
    // IFD0: count 3
    put16(t, 8, 3);
    // Entry0: Make ASCII 6 at offset 92 ("Canon\0")
    qsizetype e0 = 10;
    put16(t, e0, 0x010F); put16(t, e0 + 2, 2); put32(t, e0 + 4, 6); put32(t, e0 + 8, 92);
    // Entry1: Orientation SHORT = 6 in-place
    qsizetype e1 = e0 + 12;
    put16(t, e1, 0x0112); put16(t, e1 + 2, 3); put32(t, e1 + 4, 1); put16(t, e1 + 8, 6);
    // Entry2: ExifIFD pointer = 50
    qsizetype e2 = e1 + 12;
    put16(t, e2, 0x8769); put16(t, e2 + 2, 4); put32(t, e2 + 4, 1); put32(t, e2 + 8, 50);
    put32(t, 46, 0); // next IFD = 0

    // Exif IFD at 50
    put16(t, 50, 3);
    // DateTimeOriginal 0x9003 ASCII 20 at offset 98
    qsizetype x0 = 52;
    put16(t, x0, 0x9003); put16(t, x0 + 2, 2); put32(t, x0 + 4, 20); put32(t, x0 + 8, 98);
    // FNumber 0x829D RATIONAL at offset 120 (28/10 = 2.8)
    qsizetype x1 = x0 + 12;
    put16(t, x1, 0x829D); put16(t, x1 + 2, 5); put32(t, x1 + 4, 1); put32(t, x1 + 8, 120);
    // ExposureTime 0x829A RATIONAL at offset 128 (1/200)
    qsizetype x2 = x1 + 12;
    put16(t, x2, 0x829A); put16(t, x2 + 2, 5); put32(t, x2 + 4, 1); put32(t, x2 + 8, 128);
    put32(t, 88, 0);
    // Next IFD pointer position for IFD0 was at 8+2+36=46 -> done

    memcpy(t.data() + 92, "Canon\0", 6);
    memcpy(t.data() + 98, "2024:05:01 13:45:12\0", 20);
    put32(t, 120, 28); put32(t, 124, 10);
    put32(t, 128, 1); put32(t, 132, 200);
    return t.left(136);
}

QByteArray wrapInJpegApp1(const QByteArray &tiff) {
    QByteArray app1;
    app1.append(char(0xFF)); app1.append(char(0xE1));
    int segLen = 2 + 6 + tiff.size();
    app1.append(char((segLen >> 8) & 0xFF)); app1.append(char(segLen & 0xFF));
    app1.append("Exif\0\0", 6);
    app1.append(tiff);
    QByteArray jpg;
    jpg.append(char(0xFF)); jpg.append(char(0xD8)); // SOI
    jpg.append(app1);
    jpg.append(char(0xFF)); jpg.append(char(0xD9)); // EOI
    return jpg;
}
}

class CoreTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void testExifParser();
    void testExifOrientationDecode();
    void testFaceMath();
    void testDatabaseFeatures();
    void testTransferToLibrary();
    void testHeicColorFidelity();
};

void CoreTests::initTestCase() {
    const QString tmpRoot = QDir::temp().filePath(QStringLiteral("PhotoLibTestRoot_%1").arg(QUuid::createUuid().toString(QUuid::Id128)));
    QDir().mkpath(tmpRoot);
    Paths::setPortableRoot(tmpRoot);
    QVERIFY2(Database::instance().init(), "DB init should succeed");
}

void CoreTests::testExifParser() {
    QByteArray tiff = makeSyntheticExifTiff();
    ExifInfo info = ExifReader::parseTiff(reinterpret_cast<const uchar *>(tiff.constData()), tiff.size());
    QCOMPARE(info.orientation, 6);
    QCOMPARE(info.make, QStringLiteral("Canon"));
    QVERIFY(info.hasDate);
    QDateTime dt = QDateTime::fromMSecsSinceEpoch(info.dateTimeMs);
    QCOMPARE(dt.date().year(), 2024); QCOMPARE(dt.date().month(), 5); QCOMPARE(dt.date().day(), 1);
    QCOMPARE(dt.time().hour(), 13); QCOMPARE(dt.time().minute(), 45);
    QVERIFY(qAbs(info.aperture - 2.8) < 0.001);
    QCOMPARE(info.shutter, QStringLiteral("1/200s"));

    QByteArray jpg = wrapInJpegApp1(tiff);
    ExifInfo jInfo = ExifReader::parseJpegBytes(jpg);
    QCOMPARE(jInfo.orientation, 6);
    QVERIFY(jInfo.hasDate);

    // Fuzz: truncated & random data must never crash or return bogus out-of-range orientation
    for (int len = 0; len < tiff.size(); len += 7) {
        ExifInfo fi = ExifReader::parseTiff(reinterpret_cast<const uchar *>(tiff.constData()), len);
        QVERIFY(fi.orientation >= 1 && fi.orientation <= 8);
    }
}

void CoreTests::testExifOrientationDecode() {
    QTemporaryDir td;
    QVERIFY(td.isValid());
    // Landscape 800x600 image; EXIF orientation 6 (90 CW) should make decoded display 600x800
    QImage base(800, 600, QImage::Format_RGB32);
    base.fill(Qt::blue);
    const QString p = td.filePath(QStringLiteral("orient_test.jpg"));
    QVERIFY(base.save(p, "JPEG"));
    QFile f(p);
    f.open(QIODevice::ReadOnly);
    QByteArray raw = f.readAll();
    f.close();
    // Build APP1 with orientation 6 only
    QByteArray t(26, '\0');
    t[0] = 'I'; t[1] = 'I'; put16(t, 2, 42); put32(t, 4, 8);
    put16(t, 8, 1); put16(t, 10, 0x0112); put16(t, 12, 3); put32(t, 14, 1);
    put16(t, 10 + 8, 6);
    put32(t, 22, 0);
    QByteArray seg;
    seg.append(char(0xFF)); seg.append(char(0xE1));
    int segLen = 2 + 6 + t.size();
    seg.append(char((segLen >> 8) & 0xFF)); seg.append(char(segLen & 0xFF));
    seg.append("Exif\0\0", 6); seg.append(t);
    QByteArray outJpg;
    outJpg.append(raw.left(2)); outJpg.append(seg); outJpg.append(raw.mid(2));
    QFile f2(p); f2.open(QIODevice::WriteOnly | QIODevice::Truncate); f2.write(outJpg); f2.close();

    ExifInfo ex = ExifReader::readFromFile(p);
    QCOMPARE(ex.orientation, 6);

    int ow = 0, oh = 0;
    QImage thumb = ImageDecoder::decode(p, 200, false, &ow, &oh);
    QVERIFY(!thumb.isNull());
    QVERIFY(ow == 600 && oh == 800); // oriented dimensions swapped

    int w = 0, h = 0;
    ImageDecoder::readDimensions(p, w, h);
    QCOMPARE(w, 600); QCOMPARE(h, 800);
}

void CoreTests::testFaceMath() {
    QVector<float> a(3, 1.0f), b(3, 2.0f), c{1.0f, 0.0f, 0.0f}, d{0.0f, 1.0f, 0.0f};
    QVERIFY(qAbs(FaceService::cosineSimilarity(a, b) - 1.0f) < 1e-5);
    QVERIFY(qAbs(FaceService::cosineSimilarity(c, d)) < 1e-5);

    QVector<float> src{10, 10, 50, 10, 30, 28, 14, 42, 46, 42};
    // Rotate 90 deg & scale 2: x' = -2*y + 200, y' = 2*x + 0
    QVector<float> dst;
    for (int i = 0; i < 5; ++i) { dst << (-2 * src[2 * i + 1] + 200) << (2 * src[2 * i]); }
    float m[6];
    QVERIFY(FaceService::estimateSimilarityTransform(src, dst, m));
    for (int i = 0; i < 5; ++i) {
        float tx = m[0] * src[2 * i] + m[1] * src[2 * i + 1] + m[2];
        float ty = m[3] * src[2 * i] + m[4] * src[2 * i + 1] + m[5];
        QVERIFY(qAbs(tx - dst[2 * i]) < 0.01f);
        QVERIFY(qAbs(ty - dst[2 * i + 1]) < 0.01f);
    }

    // SCRFD decode test: gridDim=2 -> 8 anchors
    QVector<float> scores(8, 0.1f), boxes(32, 0.0f), kps(80, 0.0f);
    scores[2] = 0.9f; // second anchor of cell (1,0) at col=1, row=0 -> center (8,0)
    boxes[2*4+0] = 0.5f; boxes[2*4+1] = 0.5f; boxes[2*4+2] = 1.0f; boxes[2*4+3] = 1.0f;
    QList<FaceBox> det = FaceService::decodeScrfd(scores, boxes, kps, 2, 8, 100.0f, 100.0f, 1.0f, 0.5f);
    QCOMPARE(det.size(), 1);
    QVERIFY(qAbs(det[0].x - 0.04f) < 1e-3); // x1 = (8 - 0.5*8) / 100 = 0.04
}

void CoreTests::testDatabaseFeatures() {
    auto &db = Database::instance();
    PhotoFilter all;
    const int baseCount = db.countPhotos(all);

    QList<PhotoRecord> inserted;
    qint64 firstId = 0;
    for (int i = 0; i < 6; ++i) {
        PhotoRecord r;
        r.path = QDir(Paths::dataDir()).filePath(QStringLiteral("unit_fake_%1_%2.jpg").arg(QDateTime::currentMSecsSinceEpoch()).arg(i));
        r.fileName = QStringLiteral("unit_fake_%1.jpg").arg(i);
        r.ext = QStringLiteral("jpg");
        r.size = 1000 + i;
        r.mtime = 1700000000000LL;
        r.width = 800; r.height = 600;
        r.dateTaken = QDateTime(QDate(2024, (i < 3 ? 5 : 6), i + 1), QTime(10, 0)).toMSecsSinceEpoch();
        r.hash = (i == 1) ? QStringLiteral("duphash") : QStringLiteral("hash_%1").arg(i);
        // i==0 also same hash to test dedup: set i==0 hash duphash too
        if (i == 0) r.hash = QStringLiteral("duphash");
        r.isFavorite = (i == 2);
        qint64 id = db.upsertPhoto(r);
        if (firstId == 0) firstId = id;
        inserted.append(r);
    }

    PhotoFilter plain; // default showDuplicates=false
    // Only count our specific test rows via search filename prefix
    plain.search = QStringLiteral("unit_fake_");
    QList<PhotoRecord> deduped = db.queryPhotos(plain);
    QCOMPARE(deduped.size(), 5); // 6 rows, 2 share duphash -> 5 unique
    PhotoFilter withDup = plain; withDup.showDuplicates = true;
    QCOMPARE(db.queryPhotos(withDup).size(), 6);

    // Album + tag + favorite
    const qint64 albumId = db.addAlbum(QStringLiteral("测试相簿"), 0, false);
    QVERIFY(albumId > 0);
    QList<PhotoRecord> allRecs = db.queryPhotos(withDup);
    QList<qint64> ids;
    QList<qint64> dupPair;
    QHash<QString, qint64> firstByHash;
    for (const PhotoRecord &r : allRecs) {
        ids.append(r.id);
        if (!r.hash.isEmpty()) {
            if (firstByHash.contains(r.hash)) dupPair = {firstByHash.value(r.hash), r.id};
            else firstByHash.insert(r.hash, r.id);
        }
    }
    QVERIFY(dupPair.size() == 2);
    qint64 thirdId = 0;
    for (qint64 idv : ids) if (idv != dupPair[0] && idv != dupPair[1]) { thirdId = idv; break; }
    db.addToAlbum(albumId, {dupPair[0], dupPair[1], thirdId});
    db.addTagToPhotos(QStringLiteral("风景"), ids.mid(0, 2));

    PhotoFilter af; af.kind = FilterKind::Album; af.refId = albumId;
    QCOMPARE(db.queryPhotos(af).size(), 2);
    // In album ids 0 & 1 share hash duphash, so default dedup shows 2; with showDuplicates shows 3
    af.showDuplicates = true;
    QCOMPARE(db.queryPhotos(af).size(), 3);
    af.showDuplicates = false;
    QCOMPARE(db.queryPhotos(af).size(), 2);

    QVariantList tags = db.tagsWithCount();
    bool foundTag = false;
    for (const QVariant &v : tags) {
        if (v.toMap().value(QStringLiteral("name")).toString() == QStringLiteral("风景")) {
            foundTag = true;
            PhotoFilter tf; tf.kind = FilterKind::Tag; tf.refId = v.toMap().value(QStringLiteral("id")).toLongLong();
            QCOMPARE(db.queryPhotos(tf).size(), 2);
        }
    }
    QVERIFY(foundTag);

    // Year / month / day aggregations for our dates
    const QList<YearSummary> years = db.yearSummaries(plain);
    bool has2024 = false;
    for (const auto &y : years) if (y.year == 2024) has2024 = true;
    QVERIFY(has2024);
    QVERIFY(!db.monthSummaries(plain, 2024).isEmpty());
    QVERIFY(db.daySections(plain).size() >= 4);

    // Simulate file move: old path goes missing, new path with same hash appears
    PhotoRecord moved = inserted.at(2);
    const QString oldPath = moved.path;
    const QString newPath = oldPath + QStringLiteral(".moved.jpg");
    // Find actual id of inserted[2]
    QList<PhotoRecord> allDup = db.queryPhotos(withDup);
    qint64 movedId = 0;
    for (const auto &r : allDup) if (r.path == oldPath) movedId = r.id;
    QVERIFY(movedId > 0);
    db.setFavorite({movedId}, true);

    PhotoRecord movedNew = moved;
    movedNew.path = newPath; movedNew.fileName = QFileInfo(newPath).fileName(); movedNew.hash = moved.hash;
    const qint64 newId = db.upsertPhoto(movedNew);
    QVERIFY(newId > 0);
    QSet<QString> found;
    for (const auto &r : db.queryPhotos(withDup)) if (r.path != oldPath) found.insert(r.path);
    found.insert(newPath);
    db.setMissingForUnfound({QDir(Paths::dataDir()).absolutePath()}, found);
    QCOMPARE(db.photoById(movedId).isMissing, true);

    const int relinked = db.relinkMissingByHash();
    QVERIFY(relinked >= 1);
    // Favorite flag migrated to newId (or another same-hash row)
    QVERIFY(db.photoById(newId).isFavorite || db.photoById(movedId).id == 0);

    // Cleanup test rows
    QList<qint64> allMoved;
    PhotoFilter sm; sm.showDuplicates = true; sm.search = QStringLiteral("unit_fake_");
    for (const auto &r : db.queryPhotos(sm)) allMoved.append(r.id);
    PhotoFilter sm2 = sm; sm2.search = QStringLiteral(".moved.jpg");
    for (const auto &r : db.queryPhotos(sm2)) allMoved.append(r.id);
    db.removeFromLibrary(allMoved);
    db.deleteAlbum(albumId);
    QCOMPARE(db.countPhotos(PhotoFilter{}), baseCount);
}


void CoreTests::testTransferToLibrary() {
    QTemporaryDir td;
    QVERIFY(td.isValid());
    QStringList files;
    for (int i = 0; i < 3; ++i) {
        QImage img(64, 48, QImage::Format_RGB32);
        img.fill(QColor(100 + i * 30, 150, 200));
        QString p = td.filePath(QStringLiteral("pic_%1.jpg").arg(i));
        QVERIFY(img.save(p, "JPEG"));
        files << p;
    }
    const QString libRoot = td.filePath(QStringLiteral("ManagedLib"));
    QVariantMap r1 = NativeOps::transferToLibrary({files.at(0), files.at(1)}, libRoot, false);
    QCOMPARE(r1.value(QStringLiteral("successCount")).toInt(), 2);
    QVERIFY(QFileInfo::exists(files.at(0))); // originals still exist on copy

    QVariantMap r2 = NativeOps::transferToLibrary({files.at(2)}, libRoot, true);
    QCOMPARE(r2.value(QStringLiteral("successCount")).toInt(), 1);
    QVERIFY(!QFileInfo::exists(files.at(2))); // moved original removed
}

void CoreTests::testHeicColorFidelity() {
    const QString p = QCoreApplication::applicationDirPath() + QStringLiteral("/fixtures/red_sample.heic");
    if (!QFileInfo::exists(p)) QFAIL("red_sample.heic fixture missing next to test exe");
    QString err;
    QImage img = ImageDecoder::decode(p, 0, true, nullptr, nullptr, &err);
    QVERIFY2(!img.isNull(), qPrintable(err));
    const QColor col = img.pixelColor(img.width() / 2, img.height() / 2);
    qInfo() << "Decoded HEIC center color:" << col.name() << "size:" << img.size();
    QVERIFY(col.red() > 195 && col.green() < 45 && col.blue() < 35);
    const QColor tl = img.pixelColor(8, 8);
    QVERIFY(qAbs(tl.red() - col.red()) <= 5 && qAbs(tl.green() - col.green()) <= 5);
}

QTEST_GUILESS_MAIN(CoreTests)
#include "tst_core.moc"
