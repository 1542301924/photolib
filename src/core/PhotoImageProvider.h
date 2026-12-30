#pragma once
#include <QQuickImageProvider>
#include <QImage>
#include <QThreadPool>
#include <QRunnable>
#include <QPointer>
#include <atomic>

class AsyncPhotoResponse;

class PhotoImageProvider : public QQuickAsyncImageProvider {
public:
    PhotoImageProvider();
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

    // Synchronous entry used by unit tests
    static QImage renderForId(qint64 photoId, int targetSize, bool fullRes, QString *err = nullptr);
};

class AsyncPhotoResponse : public QQuickImageResponse {
public:
    explicit AsyncPhotoResponse(const QString &id, const QSize &requestedSize);
    ~AsyncPhotoResponse() override { m_cancel = true; }
    QQuickTextureFactory *textureFactory() const override;
    void run();
private:
    friend class PhotoWorkerTask;
    qint64 m_photoId = 0;
    int m_targetSize = 320;
    bool m_fullRes = false;
    bool m_rawThumbOnly = false;
    QString m_cachePath; // optional direct file path for face crops
    QImage m_image;
    std::atomic<bool> m_cancel{false};
};
