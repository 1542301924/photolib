#pragma once
#include <QObject>
#include <QThread>
#include <QTimer>
#include <QFileSystemWatcher>
#include <QVariantList>
#include <QVariantMap>
#include "Types.h"
#include "face/FaceService.h"
#include "models/YearModel.h"
#include "models/MonthModel.h"
#include "models/SectionModel.h"
#include "models/SidebarAlbumModel.h"
#include "models/SimpleListModel.h"

class Scanner;

class LibraryController : public QObject {
    Q_OBJECT
    Q_PROPERTY(YearModel* yearModel READ yearModel CONSTANT)
    Q_PROPERTY(MonthModel* monthModel READ monthModel CONSTANT)
    Q_PROPERTY(SectionModel* sectionModel READ sectionModel CONSTANT)
    Q_PROPERTY(SidebarAlbumModel* albumModel READ albumModel CONSTANT)
    Q_PROPERTY(SimpleListModel* tagModel READ tagModel CONSTANT)
    Q_PROPERTY(SimpleListModel* personModel READ personModel CONSTANT)
    Q_PROPERTY(SimpleListModel* sourceModel READ sourceModel CONSTANT)

    Q_PROPERTY(int timeGrouping READ timeGrouping WRITE setTimeGrouping NOTIFY timeGroupingChanged)
    Q_PROPERTY(int filterKind READ filterKind NOTIFY filterChanged)
    Q_PROPERTY(qint64 filterRefId READ filterRefId NOTIFY filterChanged)
    Q_PROPERTY(QString filterTitle READ filterTitle NOTIFY filterChanged)
    Q_PROPERTY(QString drillLabel READ drillLabel NOTIFY drillChanged)
    Q_PROPERTY(bool hasDrill READ hasDrill NOTIFY drillChanged)
    Q_PROPERTY(int thumbnailSize READ thumbnailSize WRITE setThumbnailSize NOTIFY thumbnailSizeChanged)
    Q_PROPERTY(bool showDuplicates READ showDuplicates WRITE setShowDuplicates NOTIFY showDuplicatesChanged)
    Q_PROPERTY(bool darkTheme READ darkTheme WRITE setDarkTheme NOTIFY darkThemeChanged)
    Q_PROPERTY(double fontScale READ fontScale WRITE setFontScale NOTIFY fontScaleChanged)

    Q_PROPERTY(bool isScanning READ isScanning NOTIFY scanStateChanged)
    Q_PROPERTY(int scanProgress READ scanProgress NOTIFY scanProgressChanged)
    Q_PROPERTY(int scanTotal READ scanTotal NOTIFY scanProgressChanged)
    Q_PROPERTY(QString scanCurrent READ scanCurrent NOTIFY scanProgressChanged)

    Q_PROPERTY(int totalCount READ totalCount NOTIFY statsChanged)
    Q_PROPERTY(int missingCount READ missingCount NOTIFY statsChanged)
    Q_PROPERTY(int duplicateCount READ duplicateCount NOTIFY statsChanged)
    Q_PROPERTY(int currentFilterCount READ currentFilterCount NOTIFY currentFilterCountChanged)

    Q_PROPERTY(QString dataDir READ dataDir CONSTANT)
    Q_PROPERTY(bool isPortableFallback READ isPortableFallback CONSTANT)
    Q_PROPERTY(QString libraryDir READ libraryDir CONSTANT)
    Q_PROPERTY(FaceService* faceService READ faceService CONSTANT)

public:
    explicit LibraryController(QObject *parent = nullptr);
    ~LibraryController() override;

    YearModel *yearModel() const { return m_yearModel; }
    MonthModel *monthModel() const { return m_monthModel; }
    SectionModel *sectionModel() const { return m_sectionModel; }
    SidebarAlbumModel *albumModel() const { return m_albumModel; }
    SimpleListModel *tagModel() const { return m_tagModel; }
    SimpleListModel *personModel() const { return m_personModel; }
    SimpleListModel *sourceModel() const { return m_sourceModel; }
    FaceService *faceService() const { return m_faceService; }

    int timeGrouping() const { return m_timeGrouping; }
    void setTimeGrouping(int g);
    int filterKind() const { return m_filter.kind; }
    qint64 filterRefId() const { return m_filter.refId; }
    QString filterTitle() const { return m_filterTitle; }
    QString drillLabel() const { return m_drill.isEmpty() ? m_filterTitle : m_drillLabel; }
    bool hasDrill() const { return !m_drill.isEmpty(); }
    int thumbnailSize() const { return m_thumbSize; }
    void setThumbnailSize(int s);
    bool showDuplicates() const { return m_showDuplicates; }
    void setShowDuplicates(bool v);
    bool darkTheme() const { return m_darkTheme; }
    void setDarkTheme(bool v);
    double fontScale() const { return m_fontScale; }
    Q_INVOKABLE void setFontScale(double s);

    bool isScanning() const { return m_isScanning; }
    int scanProgress() const { return m_scanProgress; }
    int scanTotal() const { return m_scanTotal; }
    QString scanCurrent() const { return m_scanCurrent; }

    int totalCount() const { return m_totalCount; }
    int missingCount() const { return m_missingCount; }
    int duplicateCount() const { return m_duplicateCount; }
    int currentFilterCount() const { return m_currentFilterCount; }

    QString dataDir() const;
    bool isPortableFallback() const;
    QString libraryDir() const;

    // Navigation & grouping
    Q_INVOKABLE void showTimeline();
    Q_INVOKABLE void showFavorites();
    Q_INVOKABLE void showRecent();
    Q_INVOKABLE void showMissing();
    Q_INVOKABLE void selectAlbum(qint64 id, const QString &name, bool isFolder);
    Q_INVOKABLE void selectTag(qint64 id, const QString &name);
    Q_INVOKABLE void selectPerson(qint64 id, const QString &name);
    Q_INVOKABLE void openYear(int year);
    Q_INVOKABLE void openMonth(int year, int month);
    Q_INVOKABLE void openDay(qint64 startMs, const QString &label);
    Q_INVOKABLE void popDrill();
    Q_INVOKABLE void setSearchText(const QString &text);

    // Sources & scanning
    Q_INVOKABLE bool addSourceFolder(const QString &pathOrUrl);
    Q_INVOKABLE void removeSource(qint64 sourceId);
    Q_INVOKABLE void scanNow();
    Q_INVOKABLE void cancelScan();
    Q_INVOKABLE void cleanMissingFromIndex();

    // Albums
    Q_INVOKABLE qint64 createAlbum(const QString &name, qint64 parentId);
    Q_INVOKABLE qint64 createAlbumFolder(const QString &name, qint64 parentId);
    Q_INVOKABLE void renameAlbum(qint64 id, const QString &name);
    Q_INVOKABLE void deleteAlbum(qint64 id);
    Q_INVOKABLE void addToAlbum(qint64 albumId, const QVariantList &photoIds);
    Q_INVOKABLE void removeFromAlbum(qint64 albumId, const QVariantList &photoIds);

    // Tags
    Q_INVOKABLE void addTag(const QVariantList &photoIds, const QString &tagName);
    Q_INVOKABLE void removeTag(const QVariantList &photoIds, qint64 tagId);
    Q_INVOKABLE void removeTagByName(const QVariantList &photoIds, const QString &name);
    Q_INVOKABLE void renameTag(qint64 tagId, const QString &newName);
    Q_INVOKABLE void deleteTag(qint64 tagId);

    // Persons
    Q_INVOKABLE void renamePerson(qint64 personId, const QString &name);
    Q_INVOKABLE void mergePersons(qint64 targetId, qint64 sourceId);
    Q_INVOKABLE void removePersonPhotos(qint64 personId, const QVariantList &photoIds);

    // Photo actions
    Q_INVOKABLE void setFavorite(const QVariantList &photoIds, bool fav);
    Q_INVOKABLE void removeFromLibrary(const QVariantList &photoIds);
    Q_INVOKABLE void trashPhotos(const QVariantList &photoIds);
    Q_INVOKABLE void transferToLibrary(const QVariantList &photoIds, bool moveOriginals);
    Q_INVOKABLE int exportCopies(const QVariantList &photoIds, const QString &destDirOrUrl);
    Q_INVOKABLE void adjustDate(const QVariantList &photoIds, double epochMs);
    Q_INVOKABLE void revealInExplorer(const QString &path);
    Q_INVOKABLE void openWithSystem(const QString &path);
    Q_INVOKABLE bool copyImageToClipboard(const QString &path);
    Q_INVOKABLE QVariantMap photoDetail(qint64 photoId);
    Q_INVOKABLE QVariantList listAllLeafAlbums() const;
    Q_INVOKABLE QVariantList currentViewPhotoIds() const;
    Q_INVOKABLE int generateDemoPhotos();

signals:
    void timeGroupingChanged();
    void filterChanged();
    void drillChanged();
    void thumbnailSizeChanged();
    void showDuplicatesChanged();
    void darkThemeChanged();
    void fontScaleChanged();
    void scanStateChanged();
    void scanProgressChanged();
    void statsChanged();
    void currentFilterCountChanged();
    void toast(const QString &message);
    void requestScan(const QStringList &roots, bool pruneMissing);
    void viewReloaded();
    void photosShouldClearSelection();

public slots:
    void reloadModels();
    void refreshStatsAndSidebars();

private:
    void applyFilter(const PhotoFilter &f, const QString &title, bool clearDrill = true);
    void reloadMainView();
    QList<qint64> toIds(const QVariantList &list) const;
    QStringList sourcePaths() const;
    QStringList watchedDirs() const;
    void updateWatcher();

    YearModel *m_yearModel;
    MonthModel *m_monthModel;
    SectionModel *m_sectionModel;
    SidebarAlbumModel *m_albumModel;
    SimpleListModel *m_tagModel;
    SimpleListModel *m_personModel;
    SimpleListModel *m_sourceModel;

    PhotoFilter m_filter;
    QString m_filterTitle = QStringLiteral("图库");
    int m_timeGrouping = 3; // All photos by default
    struct DrillFrame { int grouping; PhotoFilter filter; QString title; };
    QList<DrillFrame> m_drill;
    QString m_drillLabel;
    qint64 m_drillStartMs = -1, m_drillEndMs = -1;

    int m_thumbSize = 180;
    bool m_showDuplicates = false;
    bool m_darkTheme = false;
    double m_fontScale = 1.15;
    bool m_isScanning = false;
    int m_scanProgress = 0, m_scanTotal = 0;
    QString m_scanCurrent;
    int m_totalCount = 0, m_missingCount = 0, m_duplicateCount = 0, m_currentFilterCount = 0;

    Scanner *m_scanner = nullptr;
    QThread *m_scanThread = nullptr;
    QTimer *m_scanDebounce = nullptr;
    QTimer *m_reloadThrottle = nullptr;
    QTimer *m_searchDebounce = nullptr;
    QString m_pendingSearch;
    QFileSystemWatcher *m_watcher = nullptr;

    FaceService *m_faceService = nullptr;
    QThread *m_faceThread = nullptr;
};
