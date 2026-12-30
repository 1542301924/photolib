#include "LibraryController.h"
#include "Database.h"
#include "Paths.h"
#include "Scanner.h"
#include "NativeOps.h"
#include "face/FaceService.h"
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QUrl>
#include <QDate>
#include <QDateTime>
#include <QGuiApplication>
#include <QStyleHints>
#include <QtConcurrent/QtConcurrent>
#include <QFuture>
#include <QFutureWatcher>
#include <QCoreApplication>
#include <QDirIterator>
#include <QSet>
#include <QDebug>
#include <QPainter>
#include <QColor>

static QList<QPair<QByteArray, QByteArray>> tagKeys() { return {{"id", "itemId"}, {"name", "name"}, {"count", "count"}}; }
static QList<QPair<QByteArray, QByteArray>> personKeys() { return {{"id", "itemId"}, {"name", "name"}, {"photoCount", "photoCount"}, {"coverPhotoId", "coverPhotoId"}}; }
static QList<QPair<QByteArray, QByteArray>> sourceKeys() { return {{"id", "itemId"}, {"path", "path"}, {"addedAt", "addedAt"}}; }

LibraryController::LibraryController(QObject *parent)
    : QObject(parent),
      m_yearModel(new YearModel(this)),
      m_monthModel(new MonthModel(this)),
      m_sectionModel(new SectionModel(this)),
      m_albumModel(new SidebarAlbumModel(this)),
      m_tagModel(new SimpleListModel(tagKeys(), this)),
      m_personModel(new SimpleListModel(personKeys(), this)),
      m_sourceModel(new SimpleListModel(sourceKeys(), this)) {
    QSettings settings;
    m_thumbSize = settings.value(QStringLiteral("ui/thumbSize"), 180).toInt();
    m_timeGrouping = settings.value(QStringLiteral("ui/timeGrouping"), 3).toInt();
    if (m_timeGrouping < 0 || m_timeGrouping > 3) m_timeGrouping = 3;
    m_darkTheme = settings.value(QStringLiteral("ui/darkTheme"),
                                 QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark).toBool();
    m_fontScale = qBound(0.8, settings.value(QStringLiteral("ui/fontScale"), 1.15).toDouble(), 1.5);
    const QStringList expanded = settings.value(QStringLiteral("ui/expandedAlbums")).toStringList();
    for (const QString &s : expanded) m_albumModel->setExpanded(s.toLongLong(), true);

    m_reloadThrottle = new QTimer(this);
    m_reloadThrottle->setSingleShot(true);
    connect(m_reloadThrottle, &QTimer::timeout, this, [this]() { reloadModels(); refreshStatsAndSidebars(); });

    Database::instance().init();
    QList<QVariantMap> initSrc;
    for (const QVariant &v : Database::instance().sources()) initSrc.append(v.toMap());
    m_sourceModel->setRows(initSrc);
    m_albumModel->refresh();
    refreshStatsAndSidebars();
    reloadMainView();

    // Scanner worker thread
    m_scanner = new Scanner();
    m_scanThread = new QThread(this);
    m_scanThread->setObjectName(QStringLiteral("ScannerThread"));
    m_scanner->moveToThread(m_scanThread);
    m_scanThread->start();
    connect(this, &LibraryController::requestScan, m_scanner, &Scanner::scanFolders, Qt::QueuedConnection);
    connect(m_scanner, &Scanner::scanStarted, this, [this]() {
        m_isScanning = true; m_scanProgress = 0; m_scanTotal = 0;
        emit scanStateChanged(); emit scanProgressChanged();
    }, Qt::QueuedConnection);
    connect(m_scanner, &Scanner::scanProgress, this, [this](int done, int total, const QString &cur) {
        m_scanProgress = done; m_scanTotal = total; m_scanCurrent = cur;
        emit scanProgressChanged();
    }, Qt::QueuedConnection);
    connect(m_scanner, &Scanner::scanBatchCommitted, this, [this]() {
        m_reloadThrottle->start(350);
    }, Qt::QueuedConnection);
    connect(m_scanner, &Scanner::scanFinished, this, [this](int changed, int relinked) {
        m_isScanning = false;
        emit scanStateChanged();
        m_reloadThrottle->start(100);
        updateWatcher();
        if (changed > 0 || relinked > 0) {
            emit toast(QStringLiteral("已索引 %1 张照片%2").arg(changed).arg(relinked > 0 ? QStringLiteral("，找回 %1 张已移动照片").arg(relinked) : QString()));
        } else {
            emit toast(QStringLiteral("扫描完成，图库已是最新"));
        }
    }, Qt::QueuedConnection);

    m_scanDebounce = new QTimer(this);
    m_scanDebounce->setSingleShot(true);
    m_scanDebounce->setInterval(2000);
    connect(m_scanDebounce, &QTimer::timeout, this, &LibraryController::scanNow);

    m_searchDebounce = new QTimer(this);
    m_searchDebounce->setSingleShot(true);
    m_searchDebounce->setInterval(200);
    connect(m_searchDebounce, &QTimer::timeout, this, [this]() {
        m_filter.search = m_pendingSearch;
        reloadMainView();
        refreshStatsAndSidebars();
        emit filterChanged();
    });

    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &) { m_scanDebounce->start(); });
    updateWatcher();

    // Initial auto-scan of existing sources in background
    if (!sourcePaths().isEmpty()) {
        QTimer::singleShot(300, this, &LibraryController::scanNow);
    }

    // FaceService lives on main thread for QML property bindings; inference runs in QtConcurrent pool
    m_faceService = new FaceService(this);
    m_faceThread = nullptr;
    connect(m_faceService, &FaceService::clustersUpdated, this, [this]() {
        refreshStatsAndSidebars();
        if (m_filter.kind == FilterKind::Person || m_filter.kind == FilterKind::Timeline) reloadMainView();
    }, Qt::QueuedConnection);
}

LibraryController::~LibraryController() {
    if (m_faceService) { m_faceService->stopScan(); m_faceService->setParent(nullptr); delete m_faceService; m_faceService = nullptr; }

    if (m_scanner) m_scanner->requestCancel();
    if (m_scanThread) { m_scanThread->quit(); m_scanThread->wait(5000); }
    if (m_scanner) { delete m_scanner; m_scanner = nullptr; }
}

QString LibraryController::dataDir() const { return Paths::dataDir(); }
bool LibraryController::isPortableFallback() const { return Paths::isDataDirFallback(); }
QString LibraryController::libraryDir() const { return Paths::libraryDir(); }

QList<qint64> LibraryController::toIds(const QVariantList &list) const {
    QList<qint64> out;
    out.reserve(list.size());
    for (const QVariant &v : list) {
        bool ok = false;
        qint64 id = v.toLongLong(&ok);
        if (ok && id > 0) out.append(id);
    }
    return out;
}

QStringList LibraryController::sourcePaths() const {
    QStringList out;
    for (const QVariant &v : Database::instance().sources()) out.append(v.toMap().value(QStringLiteral("path")).toString());
    return out;
}

void LibraryController::setTimeGrouping(int g) {
    if (g < 0 || g > 3 || g == m_timeGrouping) return;
    m_timeGrouping = g;
    QSettings().setValue(QStringLiteral("ui/timeGrouping"), g);
    reloadMainView();
    emit timeGroupingChanged();
    emit photosShouldClearSelection();
}

void LibraryController::setThumbnailSize(int s) {
    s = qBound(96, s, 340);
    if (s == m_thumbSize) return;
    m_thumbSize = s;
    QSettings().setValue(QStringLiteral("ui/thumbSize"), m_thumbSize);
    emit thumbnailSizeChanged();
}

void LibraryController::setShowDuplicates(bool v) {
    if (m_showDuplicates == v) return;
    m_showDuplicates = v;
    reloadMainView();
    refreshStatsAndSidebars();
    emit showDuplicatesChanged();
}

void LibraryController::setDarkTheme(bool v) {
    if (m_darkTheme == v) return;
    m_darkTheme = v;
    QSettings().setValue(QStringLiteral("ui/darkTheme"), v);
    emit darkThemeChanged();
}

void LibraryController::setFontScale(double s) {
    s = qBound(0.8, qRound(s * 100.0) / 100.0, 1.5);
    if (qFuzzyCompare(m_fontScale, s)) return;
    m_fontScale = s;
    QSettings().setValue(QStringLiteral("ui/fontScale"), s);
    emit fontScaleChanged();
}

void LibraryController::applyFilter(const PhotoFilter &f, const QString &title, bool clearDrill) {
    if (clearDrill) {
        m_drill.clear();
        m_drillStartMs = -1;
        m_drillEndMs = -1;
        emit drillChanged();
    }
    m_filter = f;
    m_filterTitle = title;
    emit filterChanged();
    emit drillChanged();
    emit photosShouldClearSelection();
    reloadMainView();
    refreshStatsAndSidebars();
}

void LibraryController::showTimeline() {
    PhotoFilter f;
    applyFilter(f, QStringLiteral("图库"));
}

void LibraryController::showFavorites() {
    PhotoFilter f; f.kind = FilterKind::Favorite;
    applyFilter(f, QStringLiteral("已收藏"));
}

void LibraryController::showRecent() {
    PhotoFilter f; f.kind = FilterKind::Recent; f.sortByImport = true;
    applyFilter(f, QStringLiteral("最近导入"));
}

void LibraryController::showMissing() {
    PhotoFilter f; f.kind = FilterKind::Missing; f.showDuplicates = true;
    applyFilter(f, QStringLiteral("位置丢失"));
}

void LibraryController::selectAlbum(qint64 id, const QString &name, bool isFolder) {
    PhotoFilter f; f.kind = FilterKind::Album; f.refId = id;
    if (isFolder) f.extraIds = Database::instance().descendantAlbumIds(id);
    applyFilter(f, name);
}

void LibraryController::selectTag(qint64 id, const QString &name) {
    PhotoFilter f; f.kind = FilterKind::Tag; f.refId = id;
    applyFilter(f, QStringLiteral("标签：%1").arg(name));
}

void LibraryController::selectPerson(qint64 id, const QString &name) {
    PhotoFilter f; f.kind = FilterKind::Person; f.refId = id;
    applyFilter(f, name.isEmpty() ? QStringLiteral("人物") : name);
}

void LibraryController::openYear(int year) {
    DrillFrame fr{m_timeGrouping, m_filter, m_filterTitle};
    m_drill.append(fr);
    m_filter.startMs = QDateTime(QDate(year, 1, 1), QTime(0, 0)).toMSecsSinceEpoch();
    m_filter.endMs = QDateTime(QDate(year + 1, 1, 1), QTime(0, 0)).toMSecsSinceEpoch();
    m_drillLabel = QStringLiteral("%1年").arg(year);
    m_timeGrouping = 1; // Month view of this year
    emit timeGroupingChanged();
    emit drillChanged();
    reloadMainView();
    refreshStatsAndSidebars();
}

void LibraryController::openMonth(int year, int month) {
    DrillFrame fr{m_timeGrouping, m_filter, m_filterTitle};
    m_drill.append(fr);
    QDate s(year, month, 1);
    QDate e = month == 12 ? QDate(year + 1, 1, 1) : QDate(year, month + 1, 1);
    m_filter.startMs = QDateTime(s, QTime(0, 0)).toMSecsSinceEpoch();
    m_filter.endMs = QDateTime(e, QTime(0, 0)).toMSecsSinceEpoch();
    m_drillLabel = QStringLiteral("%1年%2月").arg(year).arg(month);
    m_timeGrouping = 2; // Day view of this month
    emit timeGroupingChanged();
    emit drillChanged();
    reloadMainView();
    refreshStatsAndSidebars();
}

void LibraryController::openDay(qint64 startMs, const QString &label) {
    DrillFrame fr{m_timeGrouping, m_filter, m_filterTitle};
    m_drill.append(fr);
    m_filter.startMs = startMs;
    m_filter.endMs = startMs + 86400000LL;
    m_drillLabel = label;
    m_timeGrouping = 3;
    emit timeGroupingChanged();
    emit drillChanged();
    reloadMainView();
    refreshStatsAndSidebars();
}

void LibraryController::popDrill() {
    if (m_drill.isEmpty()) return;
    const DrillFrame prev = m_drill.takeLast();
    m_timeGrouping = prev.grouping;
    m_filter = prev.filter;
    m_filterTitle = prev.title;
    emit timeGroupingChanged();
    emit filterChanged();
    emit drillChanged();
    reloadMainView();
    refreshStatsAndSidebars();
}

void LibraryController::setSearchText(const QString &text) {
    m_pendingSearch = text;
    m_searchDebounce->start();
}

void LibraryController::reloadMainView() {
    m_filter.showDuplicates = m_showDuplicates || (m_filter.kind == FilterKind::Missing);
    auto &db = Database::instance();
    if (m_timeGrouping == 0) {
        m_yearModel->setItems(db.yearSummaries(m_filter));
    } else if (m_timeGrouping == 1) {
        int year = QDate::currentDate().year();
        if (m_filter.startMs > 0) year = QDateTime::fromMSecsSinceEpoch(m_filter.startMs).date().year();
        else {
            const auto ys = db.yearSummaries(m_filter);
            if (!ys.isEmpty()) year = ys.first().year;
        }
        m_monthModel->setItems(db.monthSummaries(m_filter, year));
    } else {
        m_sectionModel->setSections(db.daySections(m_filter));
    }
    m_currentFilterCount = db.countPhotos(m_filter);
    emit currentFilterCountChanged();
    emit viewReloaded();
}

void LibraryController::reloadModels() {
    reloadMainView();
}

void LibraryController::refreshStatsAndSidebars() {
    auto &db = Database::instance();
    const QVariantMap st = db.photoStats();
    m_totalCount = st.value(QStringLiteral("total")).toInt();
    m_missingCount = st.value(QStringLiteral("missing")).toInt();
    m_duplicateCount = st.value(QStringLiteral("duplicates")).toInt();
    emit statsChanged();
    m_albumModel->refresh();
    QList<QVariantMap> tagRows;
    for (const QVariant &v : db.tagsWithCount()) tagRows.append(v.toMap());
    m_tagModel->setRows(tagRows);
    QList<QVariantMap> personRows;
    for (const QVariant &v : db.personsWithCount()) personRows.append(v.toMap());
    m_personModel->setRows(personRows);
    QList<QVariantMap> srcRows;
    for (const QVariant &v : db.sources()) srcRows.append(v.toMap());
    m_sourceModel->setRows(srcRows);
}

bool LibraryController::addSourceFolder(const QString &pathOrUrl) {
    QString p = pathOrUrl.trimmed();
    if (p.startsWith(QLatin1String("file://"))) p = QUrl(p).toLocalFile();
    p = QDir::cleanPath(p);
    QFileInfo fi(p);
    if (!fi.exists() || !fi.isDir()) {
        emit toast(QStringLiteral("所选文件夹不存在"));
        return false;
    }
    // Avoid nested duplicate sources covering same root
    for (const QString &existing : sourcePaths()) {
        if (existing.compare(p, Qt::CaseInsensitive) == 0) {
            emit toast(QStringLiteral("该文件夹已在图库中"));
            return false;
        }
    }
    Database::instance().addSource(p);
    m_sourceModel->setRows([&]() { QList<QVariantMap> l; for (const QVariant &v : Database::instance().sources()) l.append(v.toMap()); return l; }());
    updateWatcher();
    scanNow();
    return true;
}

void LibraryController::removeSource(qint64 sourceId) {
    Database::instance().removeSource(sourceId);
    updateWatcher();
    reloadModels();
    refreshStatsAndSidebars();
    emit toast(QStringLiteral("已移除来源文件夹索引，原文件未改动"));
}

void LibraryController::scanNow() {
    const QStringList roots = sourcePaths();
    if (roots.isEmpty()) {
        emit toast(QStringLiteral("请先在左下角点击「添加文件夹」选择照片目录"));
        return;
    }
    emit requestScan(roots, true);
}

void LibraryController::cancelScan() {
    if (m_scanner) m_scanner->requestCancel();
}

QStringList LibraryController::watchedDirs() const {
    QStringList dirs;
    const QString dataNorm = QDir::cleanPath(Paths::dataDir()).toLower();
    for (const QString &root : sourcePaths()) {
        if (!QFileInfo::exists(root)) continue;
        dirs.append(root);
        QDirIterator it(root, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext() && dirs.size() < 1500) {
            it.next();
            const QString p = QDir::cleanPath(it.filePath());
            if (p.toLower().startsWith(dataNorm)) continue;
            if (it.fileName().startsWith(QLatin1Char('.'))) continue;
            dirs.append(p);
        }
    }
    return dirs;
}

void LibraryController::updateWatcher() {
    if (!m_watcher) return;
    const QStringList old = m_watcher->directories();
    if (!old.isEmpty()) m_watcher->removePaths(old);
    const QStringList dirs = watchedDirs();
    if (!dirs.isEmpty()) m_watcher->addPaths(dirs);
}

void LibraryController::cleanMissingFromIndex() {
    Database::instance().removeMissingRows();
    reloadModels();
    refreshStatsAndSidebars();
    emit toast(QStringLiteral("已清除丢失项索引记录"));
}

qint64 LibraryController::createAlbum(const QString &name, qint64 parentId) {
    const qint64 id = Database::instance().addAlbum(name, parentId, false);
    m_albumModel->refresh();
    return id;
}

qint64 LibraryController::createAlbumFolder(const QString &name, qint64 parentId) {
    const qint64 id = Database::instance().addAlbum(name, parentId, true);
    m_albumModel->refresh();
    return id;
}

void LibraryController::renameAlbum(qint64 id, const QString &name) {
    Database::instance().renameAlbum(id, name);
    if (m_filter.kind == FilterKind::Album && m_filter.refId == id) {
        m_filterTitle = name.trimmed();
        emit filterChanged(); emit drillChanged();
    }
    refreshStatsAndSidebars();
}

void LibraryController::deleteAlbum(qint64 id) {
    Database::instance().deleteAlbum(id);
    if (m_filter.kind == FilterKind::Album && (m_filter.refId == id || m_filter.extraIds.contains(id))) {
        showTimeline();
        return;
    }
    refreshStatsAndSidebars();
    reloadMainView();
}

void LibraryController::addToAlbum(qint64 albumId, const QVariantList &photoIds) {
    const QList<qint64> ids = toIds(photoIds);
    if (ids.isEmpty()) return;
    Database::instance().addToAlbum(albumId, ids);
    refreshStatsAndSidebars();
    reloadMainView();
    emit toast(QStringLiteral("已加入相簿（%1 张）").arg(ids.size()));
}

void LibraryController::removeFromAlbum(qint64 albumId, const QVariantList &photoIds) {
    const QList<qint64> ids = toIds(photoIds);
    Database::instance().removeFromAlbum(albumId, ids);
    refreshStatsAndSidebars();
    reloadMainView();
    emit toast(QStringLiteral("已从当前相簿移除（原图保留）"));
}

void LibraryController::addTag(const QVariantList &photoIds, const QString &tagName) {
    const QList<qint64> ids = toIds(photoIds);
    if (tagName.trimmed().isEmpty() || ids.isEmpty()) return;
    Database::instance().addTagToPhotos(tagName.trimmed(), ids);
    refreshStatsAndSidebars();
    emit toast(QStringLiteral("已添加标签「%1」").arg(tagName.trimmed()));
}

void LibraryController::removeTag(const QVariantList &photoIds, qint64 tagId) {
    Database::instance().removeTagFromPhotos(tagId, toIds(photoIds));
    refreshStatsAndSidebars();
    reloadMainView();
}

void LibraryController::renameTag(qint64 tagId, const QString &newName) {
    if (newName.trimmed().isEmpty()) return;
    Database::instance().renameTag(tagId, newName.trimmed());
    refreshStatsAndSidebars();
}

void LibraryController::deleteTag(qint64 tagId) {
    Database::instance().deleteTag(tagId);
    if (m_filter.kind == FilterKind::Tag && m_filter.refId == tagId) showTimeline();
    else { refreshStatsAndSidebars(); reloadMainView(); }
}

void LibraryController::renamePerson(qint64 personId, const QString &name) {
    Database::instance().renamePerson(personId, name);
    if (m_filter.kind == FilterKind::Person && m_filter.refId == personId) {
        m_filterTitle = name; emit filterChanged(); emit drillChanged();
    }
    refreshStatsAndSidebars();
}

void LibraryController::mergePersons(qint64 targetId, qint64 sourceId) {
    Database::instance().mergePersons(targetId, sourceId);
    refreshStatsAndSidebars();
    reloadMainView();
    emit toast(QStringLiteral("已合并人物"));
}

void LibraryController::removePersonPhotos(qint64 personId, const QVariantList &photoIds) {
    Database::instance().removeFacesFromPerson(personId, toIds(photoIds));
    refreshStatsAndSidebars();
    reloadMainView();
    emit toast(QStringLiteral("已从该人物中移除所选照片"));
}

void LibraryController::setFavorite(const QVariantList &photoIds, bool fav) {
    const QList<qint64> ids = toIds(photoIds);
    if (ids.isEmpty()) return;
    Database::instance().setFavorite(ids, fav);
    if (m_filter.kind == FilterKind::Favorite) reloadMainView();
    else m_reloadThrottle->start(250);
    emit toast(fav ? QStringLiteral("已加入收藏") : QStringLiteral("已取消收藏"));
}

void LibraryController::removeFromLibrary(const QVariantList &photoIds) {
    const QList<qint64> ids = toIds(photoIds);
    if (ids.isEmpty()) return;
    Database::instance().removeFromLibrary(ids);
    reloadMainView();
    refreshStatsAndSidebars();
    emit toast(QStringLiteral("已从图库移除索引，原文件未删除"));
}

void LibraryController::trashPhotos(const QVariantList &photoIds) {
    const QList<qint64> ids = toIds(photoIds);
    QStringList paths;
    QList<qint64> foundIds;
    for (qint64 id : ids) {
        PhotoRecord r = Database::instance().photoById(id);
        if (r.id > 0 && !r.isMissing) { paths.append(r.path); foundIds.append(id); }
    }
    if (paths.isEmpty()) return;
    bool ok = false;
    QString err;
    int done = NativeOps::moveToRecycleBin(paths, &ok, &err);
    if (done > 0) {
        // Remove only rows whose files no longer exist at original location
        QList<qint64> removedIds;
        for (int i = 0; i < paths.size(); ++i) {
            if (!QFileInfo::exists(paths.at(i))) removedIds.append(foundIds.at(i));
        }
        if (!removedIds.isEmpty()) Database::instance().removeFromLibrary(removedIds);
    }
    reloadMainView();
    refreshStatsAndSidebars();
    if (done == paths.size()) emit toast(QStringLiteral("已将 %1 个原文件移入 Windows 回收站").arg(done));
    else emit toast(QStringLiteral("部分文件未能移入回收站：%1").arg(err));
}

void LibraryController::transferToLibrary(const QVariantList &photoIds, bool moveOriginals) {
    const QList<qint64> ids = toIds(photoIds);
    if (ids.isEmpty()) return;
    QStringList paths;
    for (qint64 id : ids) {
        PhotoRecord r = Database::instance().photoById(id);
        if (r.id > 0 && !r.isMissing) paths.append(r.path);
    }
    const QString libRoot = Paths::libraryDir();
    emit toast(moveOriginals ? QStringLiteral("正在移动到软件图库…") : QStringLiteral("正在复制到软件图库…"));
    // Run file transfer off the UI thread
    QFuture<QVariantMap> fut = QtConcurrent::run([paths, libRoot, moveOriginals]() {
        return NativeOps::transferToLibrary(paths, libRoot, moveOriginals);
    });
    // Watch completion via QFutureWatcher
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, libRoot]() {
        const QVariantMap res = watcher->result();
        watcher->deleteLater();
        const int okC = res.value(QStringLiteral("successCount")).toInt();
        const int failC = res.value(QStringLiteral("failedCount")).toInt();
        emit toast(QStringLiteral("图库迁移完成：成功 %1，失败 %2（目录：%3）").arg(okC).arg(failC).arg(libRoot));
        // Rescan all sources plus managed library folder to index copies & relink moved files
        QStringList roots = sourcePaths();
        if (!roots.contains(libRoot)) roots.append(libRoot);
        emit requestScan(roots, true);
    });
    watcher->setFuture(fut);
}

int LibraryController::exportCopies(const QVariantList &photoIds, const QString &destDirOrUrl) {
    QString dest = destDirOrUrl.trimmed();
    if (dest.startsWith(QLatin1String("file://"))) dest = QUrl(dest).toLocalFile();
    QDir d(dest);
    if (!d.exists() && !d.mkpath(QStringLiteral("."))) {
        emit toast(QStringLiteral("无法创建导出目录"));
        return 0;
    }
    int count = 0;
    for (qint64 id : toIds(photoIds)) {
        PhotoRecord r = Database::instance().photoById(id);
        if (r.id <= 0 || r.isMissing) continue;
        QFileInfo fi(r.path);
        QString target = d.filePath(fi.fileName());
        int seq = 1;
        while (QFileInfo::exists(target)) {
            target = d.filePath(QStringLiteral("%1 (%2).%3").arg(fi.completeBaseName()).arg(seq++).arg(fi.suffix()));
        }
        if (QFile::copy(r.path, target)) ++count;
    }
    emit toast(QStringLiteral("已导出 %1 张照片到 %2").arg(count).arg(d.absolutePath()));
    return count;
}

void LibraryController::adjustDate(const QVariantList &photoIds, double epochMs) {
    Database::instance().adjustDate(toIds(photoIds), qint64(epochMs));
    reloadMainView();
    emit toast(QStringLiteral("已调整照片显示日期（仅修改索引，未改原图）"));
}

void LibraryController::revealInExplorer(const QString &path) {
    if (QFileInfo::exists(path)) NativeOps::revealInExplorer(path);
    else emit toast(QStringLiteral("原文件当前不在该位置"));
}

void LibraryController::openWithSystem(const QString &path) {
    if (QFileInfo::exists(path)) NativeOps::openWithSystemDefault(path);
    else emit toast(QStringLiteral("原文件当前不在该位置"));
}

bool LibraryController::copyImageToClipboard(const QString &path) {
    const bool ok = NativeOps::copyImageToClipboard(path);
    emit toast(ok ? QStringLiteral("已复制图片到剪贴板") : QStringLiteral("复制失败"));
    return ok;
}

QVariantMap LibraryController::photoDetail(qint64 photoId) {
    auto &db = Database::instance();
    QVariantMap m = db.photoMapById(photoId);
    if (m.isEmpty()) return m;
    m[QStringLiteral("tags")] = QVariant::fromValue(db.tagsForPhoto(photoId));
    m[QStringLiteral("albums")] = QVariant::fromValue(db.albumsForPhoto(photoId));
    return m;
}

QVariantList LibraryController::listAllLeafAlbums() const {
    QVariantList out;
    for (const QVariantMap &m : Database::instance().allAlbumNodes()) {
        if (!m.value(QStringLiteral("isFolder")).toBool()) out.append(m);
    }
    return out;
}

QVariantList LibraryController::currentViewPhotoIds() const {
    QVariantList out;
    for (qint64 id : Database::instance().queryPhotoIds(m_filter)) out.append(id);
    return out;
}

int LibraryController::generateDemoPhotos() {
    const QString dir = QDir::cleanPath(Paths::dataDir() + QStringLiteral("/../DemoPhotos"));
    QDir().mkpath(dir);
    struct Sample { int y, m, d; const char *name; QColor c1, c2; };
    const QList<Sample> samples = {
        {2026,12,30,"玉龙雪山晨光.jpg",{36,110,220},{255,190,140}},
        {2026,12,30,"洱海边骑行.png",{20,160,170},{120,230,210}},
        {2026,12,28,"深圳湾日落.jpg",{240,95,60},{255,210,110}},
        {2026,12,24,"圣诞集市夜景.jpg",{150,40,90},{255,130,80}},
        {2026,11,16,"梧桐大道秋色.jpg",{210,110,20},{250,210,60}},
        {2026,10,03,"国庆山野徒步.jpg",{40,120,70},{160,220,120}},
        {2026,8,20,"青海湖夏天.jpg",{20,110,200},{110,210,255}},
        {2026,5,1,"京都樱花小道.jpg",{230,110,150},{255,215,225}},
        {2026,2,14,"城市建筑光影.jpg",{70,85,120},{190,200,225}},
        {2025,12,25,"冬日森林.jpg",{50,90,100},{200,225,230}},
        {2025,10,1,"沙漠星空.jpg",{30,30,90},{170,90,140}},
        {2025,6,18,"毕业旅行海岸.jpg",{0,130,190},{160,240,255}},
        {2025,3,8,"植物园郁金香.jpg",{200,60,90},{255,170,60}},
        {2024,11,11,"银杏叶特写.jpg",{230,170,20},{250,225,90}},
        {2024,7,22,"海岛浮潜.jpg",{10,90,160},{40,200,210}},
        {2024,1,1,"新年第一缕阳光.jpg",{230,80,40},{255,200,90}},
        {2023,9,15,"老街咖啡屋.jpg",{120,80,50},{215,175,120}},
        {2023,4,5,"油菜花田野.jpg",{180,160,20},{245,235,80}},
        {2022,8,12,"夜空烟花.jpg",{50,30,110},{255,120,180}},
        {2022,1,20,"雪山滑雪.jpg",{70,130,180},{230,245,255}}
    };
    int made = 0;
    for (int i = 0; i < samples.size(); ++i) {
        const Sample &s = samples.at(i);
        const QString path = QDir(dir).filePath(QString::fromUtf8(s.name));
        if (QFileInfo::exists(path)) continue;
        QImage img(960, 640, QImage::Format_RGB32);
        QLinearGradient g(0, 0, 960, 640);
        g.setColorAt(0, s.c1); g.setColorAt(1, s.c2);
        QPainter p(&img);
        p.fillRect(0, 0, 960, 640, g);
        // Artistic layered hills + sun + caption card
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 70));
        p.drawEllipse(QPointF(720, 160), 85, 85);
        QPolygonF hill1;
        hill1 << QPointF(0, 640) << QPointF(0, 430) << QPointF(260, 270) << QPointF(480, 440) << QPointF(740, 300) << QPointF(960, 410) << QPointF(960, 640);
        p.setBrush(QColor(0, 0, 0, 38));
        p.drawPolygon(hill1);
        QPolygonF hill2;
        hill2 << QPointF(0, 640) << QPointF(0, 520) << QPointF(340, 390) << QPointF(640, 540) << QPointF(960, 470) << QPointF(960, 640);
        p.setBrush(QColor(0, 0, 0, 45));
        p.drawPolygon(hill2);
        p.setPen(Qt::white);
        QFont f = p.font(); f.setPixelSize(34); f.setBold(true); p.setFont(f);
        p.drawText(QRect(48, 440, 864, 60), Qt::AlignLeft, QString::fromUtf8(s.name).section(QLatin1Char('.'), 0, 0));
        QFont f2 = p.font(); f2.setPixelSize(20); f2.setBold(false); p.setFont(f2);
        p.drawText(QRect(48, 502, 864, 36), Qt::AlignLeft, QStringLiteral("PhotoLib 示例照片 · %1-%2-%3").arg(s.y).arg(s.m, 2, 10, QLatin1Char('0')).arg(s.d, 2, 10, QLatin1Char('0')));
        p.end();
        img.save(path, "jpg", 90);
        // Set file mtime so fallback EXIF-less date matches sample date
        QFile fmod(path);
        if (fmod.open(QIODevice::ReadWrite)) {
            fmod.setFileTime(QDateTime(QDate(s.y, s.m, s.d), QTime(10 + i % 10, 30)), QFileDevice::FileModificationTime);
            fmod.close();
        }
        ++made;
    }
    // Add source & scan immediately
    addSourceFolder(dir);
    return made;
}

void LibraryController::removeTagByName(const QVariantList &photoIds, const QString &name) {
    const QVariantList all = Database::instance().tagsWithCount();
    for (const QVariant &v : all) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("name")).toString().compare(name, Qt::CaseInsensitive) == 0) {
            removeTag(photoIds, m.value(QStringLiteral("id")).toLongLong());
            return;
        }
    }
}
