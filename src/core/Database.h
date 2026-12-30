#pragma once
#include "Types.h"
#include <QObject>
#include <QVariantMap>
#include <QVariantList>
#include <QList>
#include <QSet>
#include <QMutex>
#include <QSqlDatabase>
#include <QSqlQuery>

struct PhotoFilter {
    int kind = FilterKind::Timeline; // FilterKind::Type
    qint64 refId = 0;
    QList<qint64> extraIds;          // for folder -> multiple albums
    QString search;
    qint64 startMs = -1;             // inclusive epoch ms
    qint64 endMs = -1;               // exclusive epoch ms
    bool showDuplicates = false;
    bool sortByImport = false;       // Recent imports order

};

struct YearSummary { int year = 0; int count = 0; QList<qint64> coverIds; };
struct MonthSummary { int year = 0; int month = 0; int count = 0; QList<qint64> coverIds; };
struct DaySection { QString key; QString title; qint64 startMs = 0; qint64 endMs = 0; int count = 0; QList<qint64> ids; };

class Database {
public:
    static Database &instance();

    bool init(QString *error = nullptr);
    QSqlDatabase threadDb() const;

    // Sources
    bool addSource(const QString &path);
    bool removeSource(qint64 id);
    QVariantList sources() const;

    // Photos
    qint64 upsertPhoto(const PhotoRecord &rec, bool *outInserted = nullptr);
    PhotoRecord photoById(qint64 id) const;
    QVariantMap photoMapById(qint64 id) const;
    QList<QVariantMap> photoMapsByIds(const QList<qint64> &ids) const;
    QList<PhotoRecord> queryPhotos(const PhotoFilter &f, int limit = -1, int offset = 0) const;
    QList<qint64> queryPhotoIds(const PhotoFilter &f) const;
    int countPhotos(const PhotoFilter &f) const;
    QVariantMap photoStats() const; // total, missing, duplicates

    QList<YearSummary> yearSummaries(const PhotoFilter &f) const;
    QList<MonthSummary> monthSummaries(const PhotoFilter &f, int year) const;
    QList<DaySection> daySections(const PhotoFilter &f) const;
    QList<PhotoRecord> photosInRange(qint64 startMs, qint64 endMs, const PhotoFilter &baseFilter) const;

    // State flags
    void setFavorite(const QList<qint64> &ids, bool fav);
    void setMissingForUnfound(const QList<QString> &roots, const QSet<QString> &foundPaths);
    void removeFromLibrary(const QList<qint64> &ids);
    void removeMissingRows();
    bool adjustDate(const QList<qint64> &ids, qint64 ms);
    void updateDimensions(qint64 id, int w, int h);
    QHash<QString, QPair<qint64, qint64>> loadPhotoStatIndex() const; // path -> (mtime, size)
    int relinkMissingByHash();

    // Albums & folders
    qint64 addAlbum(const QString &name, qint64 parentId, bool isFolder);
    bool renameAlbum(qint64 id, const QString &name);
    bool moveAlbumTo(qint64 id, qint64 newParentId);
    bool deleteAlbum(qint64 id); // recursive for folders/album children
    QList<QVariantMap> allAlbumNodes() const;
    QList<qint64> descendantAlbumIds(qint64 folderOrAlbumId) const; // includes self if album
    void addToAlbum(qint64 albumId, const QList<qint64> &photoIds);
    void removeFromAlbum(qint64 albumId, const QList<qint64> &photoIds);
    QList<QVariantMap> albumsForPhoto(qint64 photoId) const;

    // Tags
    qint64 ensureTag(const QString &name);
    void addTagToPhotos(const QString &name, const QList<qint64> &photoIds);
    void removeTagFromPhotos(qint64 tagId, const QList<qint64> &photoIds);
    QVariantList tagsWithCount() const;
    QString tagName(qint64 tagId) const;
    bool renameTag(qint64 tagId, const QString &newName);
    bool deleteTag(qint64 tagId);
    QStringList tagsForPhoto(qint64 photoId) const;

    // Persons & faces
    QVariantList personsWithCount() const;
    qint64 createPerson(const QString &name = QStringLiteral(""));
    QString personName(qint64 personId) const;
    bool renamePerson(qint64 personId, const QString &name);
    bool mergePersons(qint64 targetId, qint64 sourceId);
    void removeFacesFromPerson(qint64 personId, const QList<qint64> &photoIds);
    void cleanupEmptyPersons();
    int unprocessedFacePhotoCount() const;
    QList<PhotoRecord> nextUnprocessedFacePhotos(int limit) const;
    void markFaceScanned(qint64 photoId, bool scanned);
    // Returns face id
    qint64 insertFace(qint64 photoId, const QVariantList &boxNorm, const QByteArray &embBlob);
    void assignFaceToPerson(qint64 faceId, qint64 personId);
    QList<QVariantMap> facesForPhoto(qint64 photoId) const;
    QList<QVariantMap> personMembersWithEmb(qint64 personId) const; // for centroid calc if needed

private:
    Database();
    QSqlDatabase makeConnection(const QString &connName) const;
    bool execOrLog(QSqlQuery &q, const QString &what) const;
    void buildWhere(const PhotoFilter &f, QString &where, QVariantList &binds) const;
    QList<PhotoRecord> readPhotosFromQuery(QSqlQuery &q) const;
    PhotoRecord recordFromQuery(const QSqlQuery &q) const;
    void deletePhotosByWhere(const QString &where, const QVariantList &binds);

    static QMutex s_writeMutex;
};
