#include "Database.h"
#include "Paths.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlRecord>
#include <QThread>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QDebug>
#include <QVariant>
#include <algorithm>

QMutex Database::s_writeMutex;

Database &Database::instance() {
    static Database db;
    return db;
}

Database::Database() = default;

QSqlDatabase Database::makeConnection(const QString &connName) const {
    if (QSqlDatabase::contains(connName)) {
        QSqlDatabase c = QSqlDatabase::database(connName, true);
        if (c.isOpen()) return c;
        if (!c.open()) qWarning() << "DB reopen failed:" << c.lastError().text();
        return c;
    }
    QSqlDatabase c = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connName);
    c.setDatabaseName(Paths::dbPath());
    if (!c.open()) qWarning() << "DB open failed:" << c.lastError().text();
    QSqlQuery q(c);
    q.exec(QStringLiteral("PRAGMA journal_mode=WAL;"));
    q.exec(QStringLiteral("PRAGMA synchronous=NORMAL;"));
    q.exec(QStringLiteral("PRAGMA busy_timeout=15000;"));
    q.exec(QStringLiteral("PRAGMA foreign_keys=ON;"));
    return c;
}

QSqlDatabase Database::threadDb() const {
    const QString name = QStringLiteral("pl_conn_%1").arg(reinterpret_cast<quintptr>(QThread::currentThreadId()), 0, 16);
    return makeConnection(name);
}

bool Database::execOrLog(QSqlQuery &q, const QString &what) const {
    if (!q.exec()) {
        qWarning() << "SQL error [" << what << "]:" << q.lastError().text() << "\nQuery:" << q.lastQuery();
        return false;
    }
    return true;
}

bool Database::init(QString *error) {
    QMutexLocker lock(&s_writeMutex);
    QSqlDatabase c = threadDb();
    QSqlQuery q(c);
    const char *stmts[] = {
        "PRAGMA journal_mode=WAL;",
        "CREATE TABLE IF NOT EXISTS sources ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "path TEXT UNIQUE NOT NULL,"
            "added_at INTEGER NOT NULL DEFAULT 0)",
        "CREATE TABLE IF NOT EXISTS photos ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "path TEXT UNIQUE NOT NULL,"
            "file_name TEXT NOT NULL,"
            "ext TEXT NOT NULL DEFAULT '',"
            "size INTEGER NOT NULL DEFAULT 0,"
            "mtime INTEGER NOT NULL DEFAULT 0,"
            "width INTEGER NOT NULL DEFAULT 0,"
            "height INTEGER NOT NULL DEFAULT 0,"
            "date_taken INTEGER NOT NULL DEFAULT 0,"
            "date_is_exif INTEGER NOT NULL DEFAULT 0,"
            "date_custom INTEGER NOT NULL DEFAULT 0,"
            "hash TEXT NOT NULL DEFAULT '',"
            "orientation INTEGER NOT NULL DEFAULT 1,"
            "camera_make TEXT NOT NULL DEFAULT '',"
            "camera_model TEXT NOT NULL DEFAULT '',"
            "lens TEXT NOT NULL DEFAULT '',"
            "focal REAL NOT NULL DEFAULT 0,"
            "aperture REAL NOT NULL DEFAULT 0,"
            "shutter TEXT NOT NULL DEFAULT '',"
            "iso INTEGER NOT NULL DEFAULT 0,"
            "gps_lat REAL NOT NULL DEFAULT 0,"
            "gps_lon REAL NOT NULL DEFAULT 0,"
            "is_favorite INTEGER NOT NULL DEFAULT 0,"
            "is_missing INTEGER NOT NULL DEFAULT 0,"
            "face_scanned INTEGER NOT NULL DEFAULT 0,"
            "created_at INTEGER NOT NULL DEFAULT 0)",
        "CREATE INDEX IF NOT EXISTS idx_photos_date ON photos(date_taken DESC);",
        "CREATE INDEX IF NOT EXISTS idx_photos_hash ON photos(hash);",
        "CREATE INDEX IF NOT EXISTS idx_photos_missing ON photos(is_missing);",
        "CREATE INDEX IF NOT EXISTS idx_photos_fav ON photos(is_favorite);",
        "CREATE TABLE IF NOT EXISTS albums ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "name TEXT NOT NULL,"
            "parent_id INTEGER NOT NULL DEFAULT 0,"
            "is_folder INTEGER NOT NULL DEFAULT 0,"
            "sort_order INTEGER NOT NULL DEFAULT 0,"
            "created_at INTEGER NOT NULL DEFAULT 0)",
        "CREATE TABLE IF NOT EXISTS album_photos ("
            "album_id INTEGER NOT NULL,"
            "photo_id INTEGER NOT NULL,"
            "added_at INTEGER NOT NULL DEFAULT 0,"
            "PRIMARY KEY(album_id, photo_id))",
        "CREATE INDEX IF NOT EXISTS idx_ap_photo ON album_photos(photo_id);",
        "CREATE TABLE IF NOT EXISTS tags ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "name TEXT UNIQUE NOT NULL COLLATE NOCASE)",
        "CREATE TABLE IF NOT EXISTS photo_tags ("
            "tag_id INTEGER NOT NULL,"
            "photo_id INTEGER NOT NULL,"
            "PRIMARY KEY(tag_id, photo_id))",
        "CREATE INDEX IF NOT EXISTS idx_pt_photo ON photo_tags(photo_id);",
        "CREATE TABLE IF NOT EXISTS persons ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "name TEXT NOT NULL DEFAULT '',"
            "created_at INTEGER NOT NULL DEFAULT 0)",
        "CREATE TABLE IF NOT EXISTS faces ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "photo_id INTEGER NOT NULL,"
            "person_id INTEGER NOT NULL DEFAULT 0,"
            "x REAL NOT NULL DEFAULT 0,"
            "y REAL NOT NULL DEFAULT 0,"
            "w REAL NOT NULL DEFAULT 0,"
            "h REAL NOT NULL DEFAULT 0,"
            "emb BLOB)",
        "CREATE INDEX IF NOT EXISTS idx_faces_photo ON faces(photo_id);",
        "CREATE INDEX IF NOT EXISTS idx_faces_person ON faces(person_id);",
        "PRAGMA user_version=1;"
    };
    for (const char *s : stmts) {
        if (!q.exec(QString::fromLatin1(s))) {
            if (error) *error = q.lastError().text();
            qWarning() << "Init DB failed:" << q.lastError().text();
            return false;
        }
    }
    return true;
}

bool Database::addSource(const QString &path) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("INSERT OR IGNORE INTO sources(path, added_at) VALUES(?, ?)"));
    q.addBindValue(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
    q.addBindValue(QDateTime::currentMSecsSinceEpoch());
    return execOrLog(q, "addSource");
}

bool Database::removeSource(qint64 id) {
    QMutexLocker lock(&s_writeMutex);
    QSqlDatabase c = threadDb();
    QSqlQuery q(c);
    c.transaction();
    q.prepare(QStringLiteral("SELECT path FROM sources WHERE id=?"));
    q.addBindValue(id);
    QString target;
    if (q.exec() && q.next()) target = q.value(0).toString();
    q.prepare(QStringLiteral("DELETE FROM sources WHERE id=?"));
    q.addBindValue(id);
    execOrLog(q, "removeSource row");
    if (!target.isEmpty()) {
        // Find photos under removed root that are not covered by remaining sources
        QStringList remaining;
        QSqlQuery rq(c);
        if (rq.exec(QStringLiteral("SELECT path FROM sources"))) {
            while (rq.next()) remaining.append(QDir::cleanPath(rq.value(0).toString()).replace(QLatin1Char('\\'), QLatin1Char('/')) + QStringLiteral("/"));
        }
        QString normTarget = target.replace(QLatin1Char('\\'), QLatin1Char('/')) + QStringLiteral("/");
        QString where = QStringLiteral("(replace(path, '\\', '/') LIKE ?)");
        QVariantList binds{normTarget + QStringLiteral("%")};
        for (const QString &r : remaining) {
            where += QStringLiteral(" AND replace(path, '\\', '/') NOT LIKE ?");
            binds.append(r + QStringLiteral("%"));
        }
        deletePhotosByWhere(where, binds);
    }
    c.commit();
    return true;
}

QVariantList Database::sources() const {
    QVariantList out;
    QSqlQuery q(threadDb());
    if (q.exec(QStringLiteral("SELECT id, path, added_at FROM sources ORDER BY added_at ASC"))) {
        while (q.next()) {
            QVariantMap m;
            m[QStringLiteral("id")] = q.value(0).toLongLong();
            m[QStringLiteral("path")] = q.value(1).toString();
            m[QStringLiteral("addedAt")] = q.value(2).toLongLong();
            out.append(m);
        }
    }
    return out;
}

void Database::buildWhere(const PhotoFilter &f, QString &where, QVariantList &binds) const {
    QStringList conds;
    if (f.kind == FilterKind::Missing) {
        conds << QStringLiteral("p.is_missing = 1");
    } else {
        conds << QStringLiteral("p.is_missing = 0");
        if (!f.showDuplicates) {
            conds << QStringLiteral("p.id IN (SELECT MIN(id) FROM photos WHERE is_missing = 0 GROUP BY CASE WHEN hash <> '' THEN hash ELSE 'path:' || path END)");
        }
    }
    if (f.kind == FilterKind::Album) {
        QList<qint64> ids = f.extraIds.isEmpty() ? QList<qint64>{f.refId} : f.extraIds;
        if (ids.isEmpty()) ids.append(-1);
        QStringList ph;
        for (qint64 aid : ids) { ph << QStringLiteral("?"); binds.append(aid); }
        conds << QStringLiteral("p.id IN (SELECT photo_id FROM album_photos WHERE album_id IN (%1))").arg(ph.join(QStringLiteral(",")));
    } else if (f.kind == FilterKind::Tag) {
        conds << QStringLiteral("p.id IN (SELECT photo_id FROM photo_tags WHERE tag_id = ?)");
        binds.append(f.refId);
    } else if (f.kind == FilterKind::Person) {
        conds << QStringLiteral("p.id IN (SELECT photo_id FROM faces WHERE person_id = ? AND person_id > 0)");
        binds.append(f.refId);
    } else if (f.kind == FilterKind::Favorite) {
        conds << QStringLiteral("p.is_favorite = 1");
    }
    if (f.startMs >= 0 && f.endMs > f.startMs) {
        conds << QStringLiteral("p.date_taken >= ? AND p.date_taken < ?");
        binds.append(f.startMs);
        binds.append(f.endMs);
    }
    if (!f.search.trimmed().isEmpty()) {
        const QString like = QStringLiteral("%") + f.search.trimmed() + QStringLiteral("%");
        conds << QStringLiteral("(p.file_name LIKE ? OR p.id IN (SELECT pt.photo_id FROM photo_tags pt JOIN tags t ON t.id = pt.tag_id WHERE t.name LIKE ?))");
        binds.append(like);
        binds.append(like);
    }
    where = conds.join(QStringLiteral(" AND "));
}

QList<PhotoRecord> Database::queryPhotos(const PhotoFilter &f, int limit, int offset) const {
    QString where;
    QVariantList binds;
    buildWhere(f, where, binds);
    QString order = f.sortByImport
        ? QStringLiteral("p.created_at DESC, p.id DESC")
        : QStringLiteral("p.date_taken DESC, p.id DESC");
    QString sql = QStringLiteral("SELECT p.* FROM photos p WHERE %1 ORDER BY %2").arg(where, order);
    if (limit > 0) {
        sql += QStringLiteral(" LIMIT ? OFFSET ?");
        binds.append(limit);
        binds.append(qMax(0, offset));
    }
    QSqlQuery q(threadDb());
    q.prepare(sql);
    for (const QVariant &v : binds) q.addBindValue(v);
    QList<PhotoRecord> out;
    if (execOrLog(q, "queryPhotos")) {
        while (q.next()) out.append(recordFromQuery(q));
    }
    return out;
}

QList<qint64> Database::queryPhotoIds(const PhotoFilter &f) const {
    QString where;
    QVariantList binds;
    buildWhere(f, where, binds);
    const QString order = f.sortByImport ? QStringLiteral("p.created_at DESC, p.id DESC") : QStringLiteral("p.date_taken DESC, p.id DESC");
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("SELECT p.id FROM photos p WHERE %1 ORDER BY %2").arg(where, order));
    for (const QVariant &v : binds) q.addBindValue(v);
    QList<qint64> ids;
    if (execOrLog(q, "queryPhotoIds")) while (q.next()) ids.append(q.value(0).toLongLong());
    return ids;
}

int Database::countPhotos(const PhotoFilter &f) const {
    QString where;
    QVariantList binds;
    buildWhere(f, where, binds);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM photos p WHERE %1").arg(where));
    for (const QVariant &v : binds) q.addBindValue(v);
    if (q.exec() && q.next()) return q.value(0).toInt();
    return 0;
}

QVariantMap Database::photoStats() const {
    QVariantMap m;
    QSqlQuery q(threadDb());
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM photos WHERE is_missing=0")) && q.next())
        m[QStringLiteral("total")] = q.value(0).toInt();
    else m[QStringLiteral("total")] = 0;
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM photos WHERE is_missing=1")) && q.next())
        m[QStringLiteral("missing")] = q.value(0).toInt();
    else m[QStringLiteral("missing")] = 0;
    if (q.exec(QStringLiteral("SELECT COALESCE(SUM(c-1),0) FROM (SELECT COUNT(*) c FROM photos WHERE hash<>'' AND is_missing=0 GROUP BY hash HAVING COUNT(*)>1)")) && q.next())
        m[QStringLiteral("duplicates")] = q.value(0).toInt();
    else m[QStringLiteral("duplicates")] = 0;
    return m;
}

QList<YearSummary> Database::yearSummaries(const PhotoFilter &f) const {
    QString where;
    QVariantList binds;
    PhotoFilter tmp = f;
    buildWhere(tmp, where, binds);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("SELECT CAST(strftime('%Y', CAST(p.date_taken/1000 AS INTEGER), 'unixepoch', 'localtime') AS INTEGER) AS yr, COUNT(*) FROM photos p WHERE %1 GROUP BY yr ORDER BY yr DESC").arg(where));
    for (const QVariant &v : binds) q.addBindValue(v);
    QList<YearSummary> out;
    if (execOrLog(q, "yearSummaries")) {
        while (q.next()) {
            YearSummary ys;
            ys.year = q.value(0).toInt();
            ys.count = q.value(1).toInt();
            if (ys.year < 1900 || ys.year > 2200) continue;
            out.append(ys);
        }
    }
    for (YearSummary &ys : out) {
        PhotoFilter pf = f;
        pf.startMs = QDateTime(QDate(ys.year, 1, 1), QTime(0, 0)).toMSecsSinceEpoch();
        pf.endMs = QDateTime(QDate(ys.year + 1, 1, 1), QTime(0, 0)).toMSecsSinceEpoch();
        const auto list = queryPhotos(pf, 4, 0);
        for (const PhotoRecord &r : list) ys.coverIds.append(r.id);
    }
    return out;
}

QList<MonthSummary> Database::monthSummaries(const PhotoFilter &f, int year) const {
    QList<MonthSummary> out;
    for (int m = 12; m >= 1; --m) {
        QDate s(year, m, 1);
        QDate e = (m == 12) ? QDate(year + 1, 1, 1) : QDate(year, m + 1, 1);
        PhotoFilter pf = f;
        pf.startMs = QDateTime(s, QTime(0, 0)).toMSecsSinceEpoch();
        pf.endMs = QDateTime(e, QTime(0, 0)).toMSecsSinceEpoch();
        int cnt = countPhotos(pf);
        if (cnt <= 0) continue;
        MonthSummary ms;
        ms.year = year; ms.month = m; ms.count = cnt;
        const auto list = queryPhotos(pf, 4, 0);
        for (const PhotoRecord &r : list) ms.coverIds.append(r.id);
        out.append(ms);
    }
    return out;
}

QList<DaySection> Database::daySections(const PhotoFilter &f) const {
    QString where;
    QVariantList binds;
    buildWhere(f, where, binds);
    const QString order = f.sortByImport ? QStringLiteral("p.created_at DESC, p.id DESC") : QStringLiteral("p.date_taken DESC, p.id DESC");
    QSqlQuery q(threadDb());
    // Group by local day string via SQLite localtime conversion
    const QString dayExpr = QStringLiteral("strftime('%Y-%m-%d', CAST(p.date_taken/1000 AS INTEGER), 'unixepoch', 'localtime')");
    q.prepare(QStringLiteral("SELECT %1, p.id FROM photos p WHERE %2 ORDER BY %3").arg(dayExpr, where, order));
    for (const QVariant &v : binds) q.addBindValue(v);
    QList<DaySection> sections;
    QHash<QString, int> indexOf;
    static const char *weekdays[] = {"周一", "周二", "周三", "周四", "周五", "周六", "周日"};
    if (execOrLog(q, "daySections")) {
        while (q.next()) {
            const QString key = q.value(0).toString();
            const qint64 pid = q.value(1).toLongLong();
            int idx = indexOf.value(key, -1);
            if (idx < 0) {
                DaySection ds;
                ds.key = key;
                QDate d = QDate::fromString(key, QStringLiteral("yyyy-MM-dd"));
                ds.startMs = QDateTime(d, QTime(0, 0)).toMSecsSinceEpoch();
                ds.endMs = ds.startMs + 86400000LL;
                QString wd = d.isValid() ? QString::fromUtf8(weekdays[qBound(0, d.dayOfWeek() - 1, 6)]) : QString();
                ds.title = d.isValid() ? QStringLiteral("%1年%2月%3日  %4").arg(d.year()).arg(d.month()).arg(d.day()).arg(wd) : key;
                idx = sections.size();
                sections.append(ds);
                indexOf.insert(key, idx);
            }
            sections[idx].ids.append(pid);
        }
    }
    for (DaySection &ds : sections) ds.count = ds.ids.size();
    return sections;
}

QList<PhotoRecord> Database::photosInRange(qint64 startMs, qint64 endMs, const PhotoFilter &baseFilter) const {
    PhotoFilter f = baseFilter;
    f.startMs = startMs;
    f.endMs = endMs;
    return queryPhotos(f);
}

static QString rowPhotoRecordSelect() { return QStringLiteral("SELECT p.* FROM photos p"); }

PhotoRecord Database::recordFromQuery(const QSqlQuery &q) const {
    PhotoRecord r;
    r.id = q.value(q.record().indexOf(QStringLiteral("id"))).toLongLong();
    auto val = [&](const char *name) -> QVariant { return q.value(q.record().indexOf(QString::fromLatin1(name))); };
    r.path = val("path").toString();
    r.fileName = val("file_name").toString();
    r.ext = val("ext").toString();
    r.size = val("size").toLongLong();
    r.mtime = val("mtime").toLongLong();
    r.width = val("width").toInt();
    r.height = val("height").toInt();
    r.dateTaken = val("date_taken").toLongLong();
    r.dateIsExif = val("date_is_exif").toInt() != 0;
    r.dateCustom = val("date_custom").toInt() != 0;
    r.hash = val("hash").toString();
    r.orientation = val("orientation").toInt();
    r.cameraMake = val("camera_make").toString();
    r.cameraModel = val("camera_model").toString();
    r.lens = val("lens").toString();
    r.focal = val("focal").toDouble();
    r.aperture = val("aperture").toDouble();
    r.shutter = val("shutter").toString();
    r.iso = val("iso").toInt();
    r.isFavorite = val("is_favorite").toInt() != 0;
    r.isMissing = val("is_missing").toInt() != 0;
    r.faceScanned = val("face_scanned").toInt() != 0;
    r.createdAt = val("created_at").toLongLong();
    return r;
}

QList<PhotoRecord> Database::readPhotosFromQuery(QSqlQuery &q) const {
    QList<PhotoRecord> out;
    while (q.next()) out.append(recordFromQuery(q));
    return out;
}

qint64 Database::upsertPhoto(const PhotoRecord &r, bool *outInserted) {
    QMutexLocker lock(&s_writeMutex);
    if (outInserted) {
        QSqlQuery ex(threadDb());
        ex.prepare(QStringLiteral("SELECT 1 FROM photos WHERE path=?"));
        ex.addBindValue(r.path);
        *outInserted = !(ex.exec() && ex.next());
    }
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral(
        "INSERT INTO photos(path, file_name, ext, size, mtime, width, height, date_taken, date_is_exif, date_custom, hash, orientation,"
        " camera_make, camera_model, lens, focal, aperture, shutter, iso, is_missing, face_scanned, created_at)"
        " VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,0,0,?)"
        " ON CONFLICT(path) DO UPDATE SET"
        " size=excluded.size, mtime=excluded.mtime, width=excluded.width, height=excluded.height,"
        " date_taken=CASE WHEN photos.date_custom=1 THEN photos.date_taken ELSE excluded.date_taken END,"
        " date_is_exif=excluded.date_is_exif, hash=excluded.hash, orientation=excluded.orientation,"
        " camera_make=excluded.camera_make, camera_model=excluded.camera_model, lens=excluded.lens,"
        " focal=excluded.focal, aperture=excluded.aperture, shutter=excluded.shutter, iso=excluded.iso,"
        " is_missing=0"));
    auto nn = [](const QString &v) -> QVariant { return v.isNull() ? QVariant(QStringLiteral("")) : QVariant(v); };
    q.addBindValue(nn(r.path));
    q.addBindValue(nn(r.fileName));
    q.addBindValue(nn(r.ext));
    q.addBindValue(r.size);
    q.addBindValue(r.mtime);
    q.addBindValue(r.width);
    q.addBindValue(r.height);
    q.addBindValue(r.dateTaken);
    q.addBindValue(r.dateIsExif ? 1 : 0);
    q.addBindValue(r.dateCustom ? 1 : 0);
    q.addBindValue(nn(r.hash));
    q.addBindValue(r.orientation);
    q.addBindValue(nn(r.cameraMake));
    q.addBindValue(nn(r.cameraModel));
    q.addBindValue(nn(r.lens));
    q.addBindValue(r.focal);
    q.addBindValue(r.aperture);
    q.addBindValue(nn(r.shutter));
    q.addBindValue(r.iso);
    q.addBindValue(r.createdAt > 0 ? r.createdAt : QDateTime::currentMSecsSinceEpoch());
    if (!execOrLog(q, "upsertPhoto")) return 0;
    q.finish();
    QSqlQuery sel(threadDb());
    sel.prepare(QStringLiteral("SELECT id, created_at FROM photos WHERE path=?"));
    sel.addBindValue(r.path);
    qint64 id = 0;
    if (sel.exec() && sel.next()) {
        id = sel.value(0).toLongLong();
    }
    return id;
}

PhotoRecord Database::photoById(qint64 id) const {
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("SELECT p.* FROM photos p WHERE p.id=?"));
    q.addBindValue(id);
    if (execOrLog(q, "photoById") && q.next()) return recordFromQuery(q);
    return PhotoRecord();
}

QVariantMap Database::photoMapById(qint64 id) const {
    PhotoRecord r = photoById(id);
    return r.id > 0 ? r.toVariantMap() : QVariantMap();
}

void Database::setFavorite(const QList<qint64> &ids, bool fav) {
    if (ids.isEmpty()) return;
    QMutexLocker lock(&s_writeMutex);
    QSqlDatabase c = threadDb();
    c.transaction();
    QSqlQuery q(c);
    q.prepare(QStringLiteral("UPDATE photos SET is_favorite=? WHERE id=?"));
    for (qint64 id : ids) { q.addBindValue(fav ? 1 : 0); q.addBindValue(id); q.exec(); }
    c.commit();
}

void Database::setMissingForUnfound(const QList<QString> &roots, const QSet<QString> &foundPaths) {
    QMutexLocker lock(&s_writeMutex);
    QSqlDatabase c = threadDb();
    c.transaction();
    QSqlQuery q(c);
    q.exec(QStringLiteral("SELECT id, path FROM photos WHERE is_missing=0"));
    QList<qint64> toMark;
    while (q.next()) {
        const qint64 id = q.value(0).toLongLong();
        QString p = QDir::cleanPath(q.value(1).toString());
        QString normP = p.replace(QLatin1Char('\\'), QLatin1Char('/')).toLower();
        bool underRoot = false;
        for (const QString &r : roots) {
            QString normR = QDir::cleanPath(r).replace(QLatin1Char('\\'), QLatin1Char('/')).toLower();
            if (!normR.endsWith(QLatin1Char('/'))) normR += QLatin1Char('/');
            if (normP.startsWith(normR)) { underRoot = true; break; }
        }
        if (underRoot && !foundPaths.contains(p)) toMark.append(id);
    }
    QSqlQuery upd(c);
    upd.prepare(QStringLiteral("UPDATE photos SET is_missing=1 WHERE id=?"));
    for (qint64 id : toMark) { upd.addBindValue(id); upd.exec(); }
    c.commit();
}

void Database::deletePhotosByWhere(const QString &where, const QVariantList &binds) {
    // Caller holds write lock and transaction
    QSqlDatabase c = threadDb();
    QSqlQuery q(c);
    const QString sub = QStringLiteral("SELECT id FROM photos WHERE %1").arg(where);
    for (const QString &tbl : {QStringLiteral("album_photos"), QStringLiteral("photo_tags"), QStringLiteral("faces")}) {
        q.prepare(QStringLiteral("DELETE FROM %1 WHERE photo_id IN (%2)").arg(tbl, sub));
        for (const QVariant &v : binds) q.addBindValue(v);
        q.exec();
        q.finish();
    }
    q.prepare(QStringLiteral("DELETE FROM photos WHERE %1").arg(where));
    for (const QVariant &v : binds) q.addBindValue(v);
    q.exec();
    q.finish();
    QSqlQuery clean(c);
    clean.exec(QStringLiteral("DELETE FROM persons WHERE id NOT IN (SELECT DISTINCT person_id FROM faces WHERE person_id > 0)"));
}

void Database::removeFromLibrary(const QList<qint64> &ids) {
    if (ids.isEmpty()) return;
    QMutexLocker lock(&s_writeMutex);
    QSqlDatabase c = threadDb();
    c.transaction();
    // Chunk by 500 to stay under SQL variable limits
    for (int i = 0; i < ids.size(); i += 500) {
        const QList<qint64> chunk = ids.mid(i, 500);
        QStringList ph;
        QVariantList binds;
        for (qint64 id : chunk) { ph << QStringLiteral("?"); binds.append(id); }
        deletePhotosByWhere(QStringLiteral("id IN (%1)").arg(ph.join(QStringLiteral(","))), binds);
    }
    c.commit();
}

void Database::removeMissingRows() {
    QMutexLocker lock(&s_writeMutex);
    QSqlDatabase c = threadDb();
    c.transaction();
    deletePhotosByWhere(QStringLiteral("is_missing=1"), QVariantList());
    c.commit();
}

bool Database::adjustDate(const QList<qint64> &ids, qint64 ms) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("UPDATE photos SET date_taken=?, date_custom=1, date_is_exif=0 WHERE id=?"));
    for (qint64 id : ids) { q.addBindValue(ms); q.addBindValue(id); if (!q.exec()) return false; }
    return true;
}

void Database::updateDimensions(qint64 id, int w, int h) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("UPDATE photos SET width=?, height=? WHERE id=?"));
    q.addBindValue(w); q.addBindValue(h); q.addBindValue(id);
    q.exec();
}

qint64 Database::addAlbum(const QString &name, qint64 parentId, bool isFolder) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("INSERT INTO albums(name, parent_id, is_folder, created_at) VALUES(?,?,?,?)"));
    q.addBindValue(name.trimmed().isEmpty() ? QStringLiteral("未命名相簿") : name.trimmed());
    q.addBindValue(parentId);
    q.addBindValue(isFolder ? 1 : 0);
    q.addBindValue(QDateTime::currentMSecsSinceEpoch());
    if (!execOrLog(q, "addAlbum")) return 0;
    return q.lastInsertId().toLongLong();
}

bool Database::renameAlbum(qint64 id, const QString &name) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("UPDATE albums SET name=? WHERE id=?"));
    q.addBindValue(name.trimmed());
    q.addBindValue(id);
    return execOrLog(q, "renameAlbum");
}

bool Database::moveAlbumTo(qint64 id, qint64 newParentId) {
    if (id == newParentId) return false;
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("UPDATE albums SET parent_id=? WHERE id=?"));
    q.addBindValue(newParentId);
    q.addBindValue(id);
    return execOrLog(q, "moveAlbumTo");
}

QList<QVariantMap> Database::allAlbumNodes() const {
    QList<QVariantMap> out;
    QSqlQuery q(threadDb());
    q.exec(QStringLiteral("SELECT a.id, a.name, a.parent_id, a.is_folder, a.sort_order,"
                          "(SELECT COUNT(*) FROM album_photos ap WHERE ap.album_id=a.id) AS cnt,"
                          "(SELECT photo_id FROM album_photos ap2 WHERE ap2.album_id=a.id ORDER BY added_at DESC LIMIT 1) AS cov "
                          "FROM albums a ORDER BY a.sort_order ASC, a.name COLLATE NOCASE ASC"));
    while (q.next()) {
        QVariantMap m;
        m[QStringLiteral("id")] = q.value(0).toLongLong();
        m[QStringLiteral("name")] = q.value(1).toString();
        m[QStringLiteral("parentId")] = q.value(2).toLongLong();
        m[QStringLiteral("isFolder")] = q.value(3).toInt() == 1;
        m[QStringLiteral("count")] = q.value(5).toInt();
        m[QStringLiteral("coverId")] = q.value(6).toLongLong();
        out.append(m);
    }
    return out;
}

QList<qint64> Database::descendantAlbumIds(qint64 folderOrAlbumId) const {
    QList<qint64> result;
    const QList<QVariantMap> all = allAlbumNodes();
    QHash<qint64, bool> folderMap;
    for (const QVariantMap &m : all)
        folderMap.insert(m[QStringLiteral("id")].toLongLong(), m[QStringLiteral("isFolder")].toBool());
    QList<qint64> queue{folderOrAlbumId};
    QSet<qint64> visited;
    while (!queue.isEmpty()) {
        const qint64 cur = queue.takeFirst();
        if (visited.contains(cur)) continue;
        visited.insert(cur);
        const bool isFolder = folderMap.value(cur, false);
        if (!isFolder && cur > 0) result.append(cur);
        for (const QVariantMap &m : all) {
            if (m[QStringLiteral("parentId")].toLongLong() == cur) queue.append(m[QStringLiteral("id")].toLongLong());
        }
    }
    if (result.isEmpty()) result.append(-1);
    return result;
}

bool Database::deleteAlbum(qint64 id) {
    QMutexLocker lock(&s_writeMutex);
    QSqlDatabase c = threadDb();
    c.transaction();
    // Recursive descendants
    QList<qint64> all{ id };
    for (int i = 0; i < all.size(); ++i) {
        QSqlQuery ch(c);
        ch.prepare(QStringLiteral("SELECT id FROM albums WHERE parent_id=?"));
        ch.addBindValue(all.at(i));
        while (ch.exec() && ch.next()) all.append(ch.value(0).toLongLong());
    }
    QStringList ph;
    QVariantList binds;
    for (qint64 aid : all) { ph << QStringLiteral("?"); binds.append(aid); }
    const QString inExpr = ph.join(QStringLiteral(","));
    QSqlQuery q(c);
    q.prepare(QStringLiteral("DELETE FROM album_photos WHERE album_id IN (%1)").arg(inExpr));
    for (const QVariant &v : binds) q.addBindValue(v);
    q.exec();
    q.finish();
    q.prepare(QStringLiteral("DELETE FROM albums WHERE id IN (%1)").arg(inExpr));
    for (const QVariant &v : binds) q.addBindValue(v);
    q.exec();
    c.commit();
    return true;
}

void Database::addToAlbum(qint64 albumId, const QList<qint64> &photoIds) {
    if (albumId <= 0 || photoIds.isEmpty()) return;
    // If target is folder, disallow direct membership (only leaf albums hold photos)
    QMutexLocker lock(&s_writeMutex);
    QSqlDatabase c = threadDb();
    c.transaction();
    QSqlQuery q(c);
    q.prepare(QStringLiteral("INSERT OR IGNORE INTO album_photos(album_id, photo_id, added_at) VALUES(?,?,?)"));
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (qint64 pid : photoIds) { q.addBindValue(albumId); q.addBindValue(pid); q.addBindValue(now); q.exec(); }
    c.commit();
}

void Database::removeFromAlbum(qint64 albumId, const QList<qint64> &photoIds) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("DELETE FROM album_photos WHERE album_id=? AND photo_id=?"));
    for (qint64 pid : photoIds) { q.addBindValue(albumId); q.addBindValue(pid); q.exec(); }
}

QList<QVariantMap> Database::albumsForPhoto(qint64 photoId) const {
    QList<QVariantMap> out;
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("SELECT a.id, a.name FROM albums a JOIN album_photos ap ON a.id=ap.album_id WHERE ap.photo_id=? AND a.is_folder=0 ORDER BY a.name"));
    q.addBindValue(photoId);
    if (q.exec()) while (q.next()) {
        QVariantMap m; m[QStringLiteral("id")] = q.value(0).toLongLong(); m[QStringLiteral("name")] = q.value(1).toString();
        out.append(m);
    }
    return out;
}

qint64 Database::ensureTag(const QString &name) {
    const QString clean = name.trimmed();
    if (clean.isEmpty()) return 0;
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("INSERT OR IGNORE INTO tags(name) VALUES(?)"));
    q.addBindValue(clean);
    q.exec();
    q.finish();
    QSqlQuery s(threadDb());
    s.prepare(QStringLiteral("SELECT id FROM tags WHERE name=? COLLATE NOCASE"));
    s.addBindValue(clean);
    if (s.exec() && s.next()) return s.value(0).toLongLong();
    return 0;
}

void Database::addTagToPhotos(const QString &name, const QList<qint64> &photoIds) {
    const qint64 tid = ensureTag(name);
    if (tid <= 0 || photoIds.isEmpty()) return;
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("INSERT OR IGNORE INTO photo_tags(tag_id, photo_id) VALUES(?,?)"));
    for (qint64 pid : photoIds) { q.addBindValue(tid); q.addBindValue(pid); q.exec(); }
}

void Database::removeTagFromPhotos(qint64 tagId, const QList<qint64> &photoIds) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("DELETE FROM photo_tags WHERE tag_id=? AND photo_id=?"));
    for (qint64 pid : photoIds) { q.addBindValue(tagId); q.addBindValue(pid); q.exec(); }
}

QVariantList Database::tagsWithCount() const {
    QVariantList out;
    QSqlQuery q(threadDb());
    q.exec(QStringLiteral("SELECT t.id, t.name, COUNT(pt.photo_id) FROM tags t LEFT JOIN photo_tags pt ON t.id=pt.tag_id GROUP BY t.id ORDER BY t.name COLLATE NOCASE"));
    while (q.next()) {
        QVariantMap m; m[QStringLiteral("id")] = q.value(0).toLongLong(); m[QStringLiteral("name")] = q.value(1).toString();
        m[QStringLiteral("count")] = q.value(2).toInt(); out.append(m);
    }
    return out;
}

QString Database::tagName(qint64 tagId) const {
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("SELECT name FROM tags WHERE id=?"));
    q.addBindValue(tagId);
    if (q.exec() && q.next()) return q.value(0).toString();
    return QString();
}

bool Database::renameTag(qint64 tagId, const QString &newName) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("UPDATE tags SET name=? WHERE id=?"));
    q.addBindValue(newName.trimmed()); q.addBindValue(tagId);
    return execOrLog(q, "renameTag");
}

bool Database::deleteTag(qint64 tagId) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("DELETE FROM photo_tags WHERE tag_id=?"));
    q.addBindValue(tagId); q.exec(); q.finish();
    q.prepare(QStringLiteral("DELETE FROM tags WHERE id=?"));
    q.addBindValue(tagId);
    return q.exec();
}

QStringList Database::tagsForPhoto(qint64 photoId) const {
    QStringList out;
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("SELECT t.name FROM tags t JOIN photo_tags pt ON t.id=pt.tag_id WHERE pt.photo_id=? ORDER BY t.name"));
    q.addBindValue(photoId);
    if (q.exec()) while (q.next()) out.append(q.value(0).toString());
    return out;
}

QVariantList Database::personsWithCount() const {
    QVariantList out;
    QSqlQuery q(threadDb());
    q.exec(QStringLiteral("SELECT p.id, p.name, COUNT(DISTINCT f.photo_id),"
                          "(SELECT photo_id FROM faces f2 WHERE f2.person_id=p.id ORDER BY f2.id DESC LIMIT 1) AS pid, p.created_at "
                          "FROM persons p LEFT JOIN faces f ON f.person_id=p.id GROUP BY p.id HAVING COUNT(DISTINCT f.photo_id) > 0 "
                          "ORDER BY COUNT(DISTINCT f.photo_id) DESC, p.created_at DESC"));
    int unnamed = 0;
    while (q.next()) {
        QVariantMap m;
        qint64 pid = q.value(0).toLongLong();
        QString name = q.value(1).toString();
        m[QStringLiteral("id")] = pid;
        m[QStringLiteral("name")] = name;
        m[QStringLiteral("photoCount")] = q.value(2).toInt();
        m[QStringLiteral("coverPhotoId")] = q.value(3).toLongLong();
        out.append(m);
    }
    (void)unnamed;
    return out;
}

QString Database::personName(qint64 personId) const {
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("SELECT name FROM persons WHERE id=?"));
    q.addBindValue(personId);
    if (q.exec() && q.next()) return q.value(0).toString();
    return QString();
}

bool Database::renamePerson(qint64 personId, const QString &name) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("UPDATE persons SET name=? WHERE id=?"));
    q.addBindValue(name.trimmed()); q.addBindValue(personId);
    return execOrLog(q, "renamePerson");
}

bool Database::mergePersons(qint64 targetId, qint64 sourceId) {
    if (targetId == sourceId || targetId <= 0 || sourceId <= 0) return false;
    QMutexLocker lock(&s_writeMutex);
    QSqlDatabase c = threadDb();
    c.transaction();
    QSqlQuery q(c);
    q.prepare(QStringLiteral("UPDATE faces SET person_id=? WHERE person_id=?"));
    q.addBindValue(targetId); q.addBindValue(sourceId); q.exec(); q.finish();
    q.prepare(QStringLiteral("DELETE FROM persons WHERE id=?"));
    q.addBindValue(sourceId); q.exec();
    c.commit();
    return true;
}

void Database::removeFacesFromPerson(qint64 personId, const QList<qint64> &photoIds) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("UPDATE faces SET person_id=0 WHERE person_id=? AND photo_id=?"));
    for (qint64 pid : photoIds) { q.addBindValue(personId); q.addBindValue(pid); q.exec(); }
    cleanupEmptyPersons();
}

void Database::cleanupEmptyPersons() {
    QSqlQuery q(threadDb());
    q.exec(QStringLiteral("DELETE FROM persons WHERE id NOT IN (SELECT DISTINCT person_id FROM faces WHERE person_id > 0)"));
}

int Database::unprocessedFacePhotoCount() const {
    QSqlQuery q(threadDb());
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM photos WHERE face_scanned=0 AND is_missing=0")) && q.next())
        return q.value(0).toInt();
    return 0;
}

QList<PhotoRecord> Database::nextUnprocessedFacePhotos(int limit) const {
    PhotoFilter f;
    QList<PhotoRecord> out;
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("SELECT p.* FROM photos p WHERE face_scanned=0 AND is_missing=0 ORDER BY id ASC LIMIT ?"));
    q.addBindValue(limit);
    if (execOrLog(q, "nextUnprocessedFacePhotos")) out = readPhotosFromQuery(q);
    (void)f;
    return out;
}

void Database::markFaceScanned(qint64 photoId, bool scanned) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("UPDATE photos SET face_scanned=? WHERE id=?"));
    q.addBindValue(scanned ? 1 : 0); q.addBindValue(photoId);
    q.exec();
}

qint64 Database::insertFace(qint64 photoId, const QVariantList &boxNorm, const QByteArray &embBlob) {
    if (boxNorm.size() < 4) return 0;
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("INSERT INTO faces(photo_id, person_id, x, y, w, h, emb) VALUES(?,0,?,?,?,?,?)"));
    q.addBindValue(photoId);
    for (int i = 0; i < 4; ++i) q.addBindValue(boxNorm.at(i).toDouble());
    q.addBindValue(embBlob);
    if (!execOrLog(q, "insertFace")) return 0;
    return q.lastInsertId().toLongLong();
}

void Database::assignFaceToPerson(qint64 faceId, qint64 personId) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("UPDATE faces SET person_id=? WHERE id=?"));
    q.addBindValue(personId); q.addBindValue(faceId);
    q.exec();
}

QList<QVariantMap> Database::facesForPhoto(qint64 photoId) const {
    QList<QVariantMap> out;
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("SELECT id, person_id, x, y, w, h FROM faces WHERE photo_id=?"));
    q.addBindValue(photoId);
    if (q.exec()) while (q.next()) {
        QVariantMap m;
        m[QStringLiteral("id")] = q.value(0).toLongLong();
        m[QStringLiteral("personId")] = q.value(1).toLongLong();
        m[QStringLiteral("rect")] = QVariantList{q.value(2).toDouble(), q.value(3).toDouble(), q.value(4).toDouble(), q.value(5).toDouble()};
        out.append(m);
    }
    return out;
}

QList<QVariantMap> Database::personMembersWithEmb(qint64 personId) const {
    QList<QVariantMap> out;
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("SELECT id, photo_id, emb FROM faces WHERE person_id=?"));
    q.addBindValue(personId);
    if (q.exec()) while (q.next()) {
        QVariantMap m; m[QStringLiteral("id")] = q.value(0).toLongLong(); m[QStringLiteral("photoId")] = q.value(1).toLongLong();
        m[QStringLiteral("emb")] = q.value(2).toByteArray(); out.append(m);
    }
    return out;
}

QHash<QString, QPair<qint64, qint64>> Database::loadPhotoStatIndex() const {
    QHash<QString, QPair<qint64, qint64>> out;
    QSqlQuery q(threadDb());
    if (q.exec(QStringLiteral("SELECT path, mtime, size FROM photos"))) {
        out.reserve(100000);
        while (q.next()) out.insert(q.value(0).toString(), {q.value(1).toLongLong(), q.value(2).toLongLong()});
    }
    return out;
}

int Database::relinkMissingByHash() {
    QMutexLocker lock(&s_writeMutex);
    QSqlDatabase c = threadDb();
    int mergedCount = 0;
    QSqlQuery sel(c);
    sel.exec(QStringLiteral("SELECT id, hash FROM photos WHERE is_missing=1 AND hash<>''"));
    QList<QPair<qint64, QString>> missing;
    while (sel.next()) missing.append({sel.value(0).toLongLong(), sel.value(1).toString()});

    for (const auto &pair : missing) {
        const qint64 missId = pair.first;
        const QString hash = pair.second;
        c.transaction();
        QSqlQuery find(c);
        find.prepare(QStringLiteral("SELECT id FROM photos WHERE hash=? AND is_missing=0 AND id<>? LIMIT 1"));
        find.addBindValue(hash);
        find.addBindValue(missId);
        if (find.exec() && find.next()) {
            const qint64 targetId = find.value(0).toLongLong();
            QSqlQuery u(c);
            u.prepare(QStringLiteral("INSERT OR IGNORE INTO album_photos(album_id, photo_id, added_at) SELECT album_id, ?, added_at FROM album_photos WHERE photo_id=?"));
            u.addBindValue(targetId); u.addBindValue(missId); u.exec();
            u.finish();
            u.prepare(QStringLiteral("INSERT OR IGNORE INTO photo_tags(tag_id, photo_id) SELECT tag_id, ? FROM photo_tags WHERE photo_id=?"));
            u.addBindValue(targetId); u.addBindValue(missId); u.exec();
            u.finish();
            u.prepare(QStringLiteral("UPDATE photos SET is_favorite = MAX(is_favorite, (SELECT is_favorite FROM photos WHERE id=?)) WHERE id=?"));
            u.addBindValue(missId); u.addBindValue(targetId); u.exec();
            u.finish();
            u.prepare(QStringLiteral("UPDATE faces SET photo_id=? WHERE photo_id=?"));
            u.addBindValue(targetId); u.addBindValue(missId); u.exec();
            u.finish();
            deletePhotosByWhere(QStringLiteral("id=?"), QVariantList{missId});
            c.commit();
            ++mergedCount;
        } else {
            c.rollback();
        }
    }
    return mergedCount;
}

QList<QVariantMap> Database::photoMapsByIds(const QList<qint64> &ids) const {
    QHash<qint64, QVariantMap> byId;
    for (int i = 0; i < ids.size(); i += 900) {
        QStringList ph;
        QVariantList binds;
        const int end = qMin(ids.size(), i + 900);
        for (int j = i; j < end; ++j) { ph << QStringLiteral("?"); binds.append(ids.at(j)); }
        QSqlQuery q(threadDb());
        q.prepare(QStringLiteral("SELECT p.* FROM photos p WHERE p.id IN (%1)").arg(ph.join(QStringLiteral(","))));
        for (const QVariant &v : binds) q.addBindValue(v);
        if (q.exec()) while (q.next()) {
            PhotoRecord r = recordFromQuery(q);
            byId.insert(r.id, r.toVariantMap());
        }
    }
    QList<QVariantMap> out;
    out.reserve(ids.size());
    for (qint64 id : ids) {
        if (byId.contains(id)) out.append(byId.value(id));
    }
    return out;
}

qint64 Database::createPerson(const QString &name) {
    QMutexLocker lock(&s_writeMutex);
    QSqlQuery q(threadDb());
    q.prepare(QStringLiteral("INSERT INTO persons(name, created_at) VALUES(?,?)"));
    q.addBindValue(name.isNull() ? QVariant(QStringLiteral("")) : QVariant(name));
    q.addBindValue(QDateTime::currentMSecsSinceEpoch());
    if (!execOrLog(q, "createPerson")) return 0;
    return q.lastInsertId().toLongLong();
}
