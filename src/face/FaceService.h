#pragma once
#include <QObject>
#include <QImage>
#include <QString>
#include <QTimer>
#include <QVector>
#include <QList>
#include <QHash>
#include <memory>
#include <atomic>
#include <QFuture>
#include <ort_c_api.h>

struct FaceBox {
    float x = 0, y = 0, w = 0, h = 0;   // normalized relative to image width/height
    float score = 0;
    QVector<float> kps;                 // 10 values normalized: x1,y1,...x5,y5 relative to image
};

class FaceService : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
    Q_PROPERTY(bool paused READ isPaused NOTIFY pausedChanged)
    Q_PROPERTY(bool available READ isAvailable NOTIFY availableChanged)
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY progressChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)

public:
    explicit FaceService(QObject *parent = nullptr);
    ~FaceService() override;

    bool isRunning() const { return m_running; }
    bool isPaused() const { return m_paused; }
    bool isAvailable() const { return m_available; }
    int pendingCount() const { return m_pendingCount; }
    QString statusText() const { return m_status; }

    Q_INVOKABLE void startScan();
    Q_INVOKABLE void stopScan();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void resume();

    // Pure math helpers (unit-tested)
    static float cosineSimilarity(const QVector<float> &a, const QVector<float> &b);
    // Computes 2x3 affine matrix [a,b,tx, c,d,ty] mapping src points (10 values) to dst points (10 values)
    static bool estimateSimilarityTransform(const QVector<float> &src, const QVector<float> &dst, float outM[6]);
    static QImage warpAffineBilinear(const QImage &src, const float m[6], int outW, int outH);
    static QList<FaceBox> decodeScrfd(const QVector<float> &scores, const QVector<float> &bboxes,
                                      const QVector<float> &kps, int gridDim, int stride,
                                      float imgW, float imgH, float scale, float scoreThresh = 0.5f);

signals:
    void runningChanged();
    void pausedChanged();
    void availableChanged();
    void progressChanged();
    void statusChanged();
    void clustersUpdated();

private slots:
    void tick();

private:
    bool initOnnx();
    void releaseOnnx();
    QList<FaceBox> detectFaces(const QImage &img);
    QVector<float> computeEmbedding(const QImage &img, const FaceBox &box);
    void processOnePhoto(qint64 photoId, const QString &path);
    void loadCentroids();
    qint64 matchOrCreatePerson(const QVector<float> &emb);
    void setStatus(const QString &s);

    struct Impl;
    std::unique_ptr<Impl> m_impl; // holds Ort handles & pointers

    QTimer *m_timer = nullptr;
    QFuture<void> m_jobFuture;
    std::atomic<bool> m_jobBusy{false};
    std::atomic<bool> m_stopRequested{false};
    bool m_running = false;
    bool m_paused = false;
    bool m_available = false;
    int m_pendingCount = 0;
    int m_ticksSinceNotify = 0;
    QString m_status = QStringLiteral("未启动");
    QHash<qint64, QPair<QVector<float>, int>> m_centroids; // personId -> (mean emb, face count)
};
