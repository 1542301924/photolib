#include "PhotoImageProvider.h"
#include "Database.h"
#include "ImageDecoder.h"
#include "ThumbnailCache.h"
#include <QQuickTextureFactory>
#include <QPainter>
#include <QLinearGradient>
#include <QUrl>
#include <QUrlQuery>
#include <QFileInfo>

static QImage placeholderImage(int w, int h) {
    w = qBound(64, w, 512);
    h = w;
    QImage img(w, h, QImage::Format_ARGB32);
    QPainter p(&img);
    QLinearGradient g(0, 0, w, h);
    g.setColorAt(0, QColor(238, 240, 245));
    g.setColorAt(1, QColor(214, 219, 228));
    p.fillRect(0, 0, w, h, g);
    // subtle photo mountain glyph
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(185, 193, 206, 140));
    QPolygon poly;
    poly << QPoint(w * 0.2, h * 0.72) << QPoint(w * 0.42, h * 0.4) << QPoint(w * 0.56, h * 0.56)
         << QPoint(w * 0.68, h * 0.44) << QPoint(w * 0.82, h * 0.72);
    p.drawPolygon(poly);
    p.setBrush(QColor(175, 185, 200, 150));
    p.drawEllipse(QPointF(w * 0.68, h * 0.3), w * 0.055, h * 0.055);
    return img;
}

PhotoImageProvider::PhotoImageProvider()
    : QQuickAsyncImageProvider() {}

QQuickImageResponse *PhotoImageProvider::requestImageResponse(const QString &id, const QSize &requestedSize) {
    auto *resp = new AsyncPhotoResponse(id, requestedSize);
    struct FnTask : public QRunnable {
        QPointer<AsyncPhotoResponse> r;
        explicit FnTask(AsyncPhotoResponse *p) : r(p) {}
        void run() override { if (r) r->run(); }
    };
    QThreadPool::globalInstance()->start(new FnTask(resp));
    return resp;
}

QImage PhotoImageProvider::renderForId(qint64 photoId, int targetSize, bool fullRes, QString *err) {
    const PhotoRecord rec = Database::instance().photoById(photoId);
    if (rec.id <= 0) return placeholderImage(256, 256);
    if (rec.isMissing || !QFileInfo::exists(rec.path)) {
        QImage miss = placeholderImage(256, 256);
        return miss;
    }
    if (!fullRes) {
        const int dim = targetSize > 0 ? qBound(64, targetSize, 2048) : 640;
        QImage cached = ThumbnailCache::instance().load(rec.path, rec.size, rec.mtime, dim);
        if (!cached.isNull()) return cached;
        int ow = 0, oh = 0;
        QImage img = ImageDecoder::decode(rec.path, dim, false, &ow, &oh, err);
        if (!img.isNull()) {
            if (rec.width <= 0 || rec.height <= 0) {
                if (ow > 0 && oh > 0) Database::instance().updateDimensions(rec.id, ow, oh);
            }
            ThumbnailCache::instance().store(rec.path, rec.size, rec.mtime, dim, img);
            return img;
        }
        return placeholderImage(dim, dim);
    }
    return ImageDecoder::decode(rec.path, targetSize, true, nullptr, nullptr, err);
}

AsyncPhotoResponse::AsyncPhotoResponse(const QString &id, const QSize &requestedSize) {
    // id looks like: 12?s=320 or full/12 or crop/<faceId>?s=160
    QString pathPart = id;
    QUrlQuery query;
    int qIdx = id.indexOf(QLatin1Char('?'));
    if (qIdx >= 0) {
        pathPart = id.left(qIdx);
        query = QUrlQuery(id.mid(qIdx + 1));
    }
    const QStringList segs = pathPart.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (segs.isEmpty()) { m_photoId = 0; return; }
    if (segs.at(0) == QLatin1String("full")) {
        m_fullRes = true;
        m_photoId = segs.value(1).toLongLong();
        m_targetSize = query.queryItemValue(QStringLiteral("s")).toInt();
    } else if (segs.at(0) == QLatin1String("crop")) {
        // Face crop: id encoded as photoId_x_y_w_h
        const QStringList parts = segs.value(1).split(QLatin1Char('_'));
        m_photoId = parts.value(0).toLongLong();
        m_rawThumbOnly = true; // reuse flag as faceCrop marker
        m_targetSize = query.queryItemValue(QStringLiteral("s")).toInt();
        if (m_targetSize <= 0) m_targetSize = 240;
        m_cachePath = pathPart; // store normalized params in m_cachePath
    } else {
        m_photoId = pathPart.toLongLong();
        m_targetSize = query.queryItemValue(QStringLiteral("s")).toInt();
    }
    if (query.queryItemValue(QStringLiteral("s")) == QLatin1String("0")) {
        m_targetSize = 0; // explicit native resolution
    } else if (m_targetSize <= 0) {
        if (requestedSize.width() > 0) m_targetSize = requestedSize.width();
        else m_targetSize = m_fullRes ? 2048 : 360;
    }
}

void AsyncPhotoResponse::run() {
    if (m_cancel.load()) return;
    if (m_rawThumbOnly && m_cachePath.startsWith(QLatin1String("crop/"))) {
        // Face crop image
        const QStringList parts = m_cachePath.mid(5).split(QLatin1Char('_'));
        const PhotoRecord rec = Database::instance().photoById(m_photoId);
        QImage out;
        if (rec.id > 0 && !rec.isMissing) {
            QImage src = PhotoImageProvider::renderForId(rec.id, qMax(640, m_targetSize * 2), false);
            if (!src.isNull() && parts.size() >= 4) {
                const double rx = parts.value(1).toDouble(), ry = parts.value(2).toDouble();
                const double rw = parts.value(3).toDouble(), rh = parts.value(4).toDouble();
                QRectF r(rx * src.width(), ry * src.height(), rw * src.width(), rh * src.height());
                r = r.intersected(QRectF(0, 0, src.width(), src.height())).adjusted(-r.width() * 0.2, -r.height() * 0.2, r.width() * 0.2, r.height() * 0.2);
                r = r.intersected(QRectF(0, 0, src.width(), src.height()));
                if (r.width() > 4 && r.height() > 4)
                    out = src.copy(r.toAlignedRect()).scaled(m_targetSize, m_targetSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            }
        }
        if (out.isNull()) out = placeholderImage(m_targetSize, m_targetSize);
        if (m_cancel.load()) return;
        m_image = out;
    } else {
        QImage img = PhotoImageProvider::renderForId(m_photoId, m_targetSize, m_fullRes);
        if (m_cancel.load()) return;
        m_image = img.isNull() ? placeholderImage(256, 256) : img;
    }
    QPointer<AsyncPhotoResponse> guard(this);
    QMetaObject::invokeMethod(this, [guard]() {
        if (guard) guard->finished();
    }, Qt::QueuedConnection);
}

QQuickTextureFactory *AsyncPhotoResponse::textureFactory() const {
    return QQuickTextureFactory::textureFactoryForImage(m_image);
}
