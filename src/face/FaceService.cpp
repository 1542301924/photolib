#include "FaceService.h"
#include "core/Paths.h"
#include "core/Database.h"
#include "core/ImageDecoder.h"
#include <QLibrary>
#include <QDir>
#include <QFileInfo>
#include <QThread>
#include <QtConcurrent/QtConcurrent>
#include <QPointer>
#include <QVector>
#include <QMap>
#include <QtMath>
#include <QDebug>
#include <algorithm>

namespace {
using GetApiBaseFn = const OrtApiBase* (ORT_API_CALL *)(void);
QLibrary *g_ortLib = nullptr;

struct DetOut {
    std::vector<std::vector<float>> scores = std::vector<std::vector<float>>(3);
    std::vector<std::vector<float>> bboxes = std::vector<std::vector<float>>(3);
    std::vector<std::vector<float>> kps = std::vector<std::vector<float>>(3);
};

bool runOrtSession(const OrtApi *api, OrtSession *session, OrtMemoryInfo *memInfo,
                   const std::string &inputName,
                   QVector<float> &inputBuf, int64_t h, int64_t w,
                   const std::vector<std::string> &outNames,
                   std::vector<std::vector<float>> &outData, QString *err) {
    const int64_t dims[4] = {1, 3, h, w};
    OrtValue *inTensor = nullptr;
    OrtStatus *st = api->CreateTensorWithDataAsOrtValue(memInfo, inputBuf.data(),
                        inputBuf.size() * sizeof(float), dims, 4,
                        ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &inTensor);
    if (st) {
        if (err) *err = QStringLiteral("Tensor 创建失败");
        api->ReleaseStatus(st);
        return false;
    }
    std::vector<const char *> outNamePtrs;
    for (const auto &n : outNames) outNamePtrs.push_back(n.c_str());
    const char *inNames[1] = {inputName.c_str()};
    std::vector<OrtValue *> outValues(outNames.size(), nullptr);
    st = api->Run(session, nullptr, inNames, &inTensor, 1, outNamePtrs.data(), outNames.size(), outValues.data());
    api->ReleaseValue(inTensor);
    bool ok = true;
    if (st) {
        if (err) *err = QStringLiteral("模型推理失败");
        api->ReleaseStatus(st);
        ok = false;
    } else {
        for (size_t i = 0; i < outValues.size(); ++i) {
            OrtTensorTypeAndShapeInfo *info = nullptr;
            api->GetTensorTypeAndShape(outValues[i], &info);
            size_t count = 0;
            if (info) { api->GetTensorShapeElementCount(info, &count); }
            void *ptr = nullptr;
            api->GetTensorMutableData(outValues[i], &ptr);
            if (ptr && count > 0 && count < 100000000) {
                const float *f = static_cast<const float *>(ptr);
                outData[i].assign(f, f + count);
            } else {
                ok = false;
            }
            if (info) api->ReleaseTensorTypeAndShapeInfo(info);
            api->ReleaseValue(outValues[i]);
        }
    }
    return ok;
}

QString sessionInputName(const OrtApi *api, OrtSession *s) {
    OrtAllocator *alloc = nullptr;
    api->GetAllocatorWithDefaultOptions(&alloc);
    char *name = nullptr;
    if (api->SessionGetInputName(s, 0, alloc, &name) == nullptr && name) {
        std::string n(name);
        alloc->Free(alloc, name);
        return QString::fromStdString(n);
    }
    return QStringLiteral("input.1");
}

std::vector<std::string> sessionOutputNames(const OrtApi *api, OrtSession *s) {
    size_t count = 0;
    api->SessionGetOutputCount(s, &count);
    OrtAllocator *alloc = nullptr;
    api->GetAllocatorWithDefaultOptions(&alloc);
    std::vector<std::string> names;
    for (size_t i = 0; i < count; ++i) {
        char *name = nullptr;
        if (api->SessionGetOutputName(s, i, alloc, &name) == nullptr && name) {
            names.emplace_back(name);
            alloc->Free(alloc, name);
        }
    }
    return names;
}

float iou(const FaceBox &a, const FaceBox &b) {
    const float x1 = qMax(a.x, b.x), y1 = qMax(a.y, b.y);
    const float x2 = qMin(a.x + a.w, b.x + b.w), y2 = qMin(a.y + a.h, b.y + b.h);
    const float iw = qMax(0.0f, x2 - x1), ih = qMax(0.0f, y2 - y1);
    const float inter = iw * ih;
    const float ua = a.w * a.h + b.w * b.h - inter;
    return ua > 0 ? inter / ua : 0.0f;
}

QVector<float> blobFromImage(const QImage &img, float mean, float stdVal) {
    // RGB planar NCHW float
    QImage rgb = img.convertToFormat(QImage::Format_RGB888);
    const int w = rgb.width(), h = rgb.height();
    QVector<float> out(size_t(3) * w * h);
    for (int y = 0; y < h; ++y) {
        const uchar *line = rgb.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            out[x + y * w] = (line[x * 3] - mean) / stdVal;                 // R plane
            out[w * h + x + y * w] = (line[x * 3 + 1] - mean) / stdVal;     // G plane
            out[2 * w * h + x + y * w] = (line[x * 3 + 2] - mean) / stdVal; // B plane
        }
    }
    return out;
}
} // namespace

struct FaceService::Impl {
    const OrtApi *api = nullptr;
    OrtEnv *env = nullptr;
    OrtSessionOptions *opts = nullptr;
    OrtMemoryInfo *memInfo = nullptr;
    OrtSession *detSession = nullptr;
    OrtSession *recSession = nullptr;
    QString detIn, recIn;
    std::vector<std::string> detOutNames, recOutNames;

    ~Impl() {
        if (!api) return;
        if (detSession) api->ReleaseSession(detSession);
        if (recSession) api->ReleaseSession(recSession);
        if (memInfo) api->ReleaseMemoryInfo(memInfo);
        if (opts) api->ReleaseSessionOptions(opts);
        if (env) api->ReleaseEnv(env);
    }
};

FaceService::FaceService(QObject *parent) : QObject(parent), m_impl(std::make_unique<Impl>()) {
    m_timer = new QTimer(this);
    m_timer->setInterval(30);
    connect(m_timer, &QTimer::timeout, this, &FaceService::tick);
}

FaceService::~FaceService() {
    m_stopRequested = true;
    if (m_timer) m_timer->stop();
    if (m_jobFuture.isValid()) m_jobFuture.waitForFinished();
    releaseOnnx();
}

float FaceService::cosineSimilarity(const QVector<float> &a, const QVector<float> &b) {
    if (a.size() != b.size() || a.isEmpty()) return 0.0f;
    double dot = 0, na = 0, nb = 0;
    for (int i = 0; i < a.size(); ++i) { dot += double(a[i]) * b[i]; na += double(a[i]) * a[i]; nb += double(b[i]) * b[i]; }
    if (na <= 0 || nb <= 0) return 0.0f;
    return float(dot / (qSqrt(na) * qSqrt(nb)));
}

bool FaceService::estimateSimilarityTransform(const QVector<float> &src, const QVector<float> &dst, float outM[6]) {
    if (src.size() < 10 || dst.size() < 10) return false;
    const int n = src.size() / 2;
    double smx = 0, smy = 0, dmx = 0, dmy = 0;
    for (int i = 0; i < n; ++i) { smx += src[2 * i]; smy += src[2 * i + 1]; dmx += dst[2 * i]; dmy += dst[2 * i + 1]; }
    smx /= n; smy /= n; dmx /= n; dmy /= n;
    double sr0 = 0, sr1 = 0, denom = 0;
    for (int i = 0; i < n; ++i) {
        const double ux = src[2 * i] - smx, uy = src[2 * i + 1] - smy;
        const double vx = dst[2 * i] - dmx, vy = dst[2 * i + 1] - dmy;
        // v = c * u complex multiplication: c = sum(v * conj(u)) / sum(|u|^2)
        sr0 += (vx * ux + vy * uy);
        sr1 += (vy * ux - vx * uy);
        denom += (ux * ux + uy * uy);
    }
    if (denom < 1e-6) return false;
    const float a = float(sr0 / denom), b = float(sr1 / denom);
    outM[0] = a;  outM[1] = -b; outM[2] = float(dmx - (a * smx - b * smy));
    outM[3] = b;  outM[4] = a;  outM[5] = float(dmy - (b * smx + a * smy));
    return true;
}

QImage FaceService::warpAffineBilinear(const QImage &src, const float m[6], int outW, int outH) {
    QImage img = src.convertToFormat(QImage::Format_RGB32);
    // Invert 2x3 affine matrix to map dst -> src coordinates for sampling
    const double a = m[0], b = m[1], tx = m[2], c = m[3], d = m[4], ty = m[5];
    const double det = a * d - b * c;
    QImage out(outW, outH, QImage::Format_RGB32);
    if (qAbs(det) < 1e-12) return out;
    const double ia = d / det, ib = -b / det, ic = -c / det, id = a / det;
    const double itx = -(ia * tx + ib * ty), ity = -(ic * tx + id * ty);
    for (int y = 0; y < outH; ++y) {
        uint32_t *line = reinterpret_cast<uint32_t *>(out.scanLine(y));
        for (int x = 0; x < outW; ++x) {
            const double sx = ia * x + ib * y + itx;
            const double sy = ic * x + id * y + ity;
            const int x0 = int(qFloor(sx)), y0 = int(qFloor(sy));
            const float fx = float(sx - x0), fy = float(sy - y0);
            auto pix = [&](int px, int py) -> QRgb {
                px = qBound(0, px, img.width() - 1);
                py = qBound(0, py, img.height() - 1);
                return img.pixel(px, py);
            };
            const QRgb p00 = pix(x0, y0), p10 = pix(x0 + 1, y0), p01 = pix(x0, y0 + 1), p11 = pix(x0 + 1, y0 + 1);
            const float w00 = (1 - fx) * (1 - fy), w10 = fx * (1 - fy), w01 = (1 - fx) * fy, w11 = fx * fy;
            const int r = qBound(0, int(qRound(qRed(p00) * w00 + qRed(p10) * w10 + qRed(p01) * w01 + qRed(p11) * w11)), 255);
            const int g = qBound(0, int(qRound(qGreen(p00) * w00 + qGreen(p10) * w10 + qGreen(p01) * w01 + qGreen(p11) * w11)), 255);
            const int bl = qBound(0, int(qRound(qBlue(p00) * w00 + qBlue(p10) * w10 + qBlue(p01) * w01 + qBlue(p11) * w11)), 255);
            line[x] = 0xFF000000u | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(bl);
        }
    }
    return out;
}

QList<FaceBox> FaceService::decodeScrfd(const QVector<float> &scores, const QVector<float> &bboxes,
                                        const QVector<float> &kps, int gridDim, int stride,
                                        float imgW, float imgH, float scale, float scoreThresh) {
    QList<FaceBox> out;
    const int n = gridDim * gridDim * 2; // 2 anchors per cell
    if (scores.size() < n || bboxes.size() < n * 4 || kps.size() < n * 10) return out;
    for (int i = 0; i < n; ++i) {
        const float s = scores[i];
        if (s < scoreThresh || s <= 0.0f) continue;
        const int cell = i / 2;
        const int row = cell / gridDim, col = cell % gridDim;
        const float cx = col * stride, cy = row * stride;
        const float l = bboxes[i * 4 + 0] * stride, t = bboxes[i * 4 + 1] * stride;
        const float r = bboxes[i * 4 + 2] * stride, b = bboxes[i * 4 + 3] * stride;
        FaceBox fb;
        fb.score = s;
        // Convert back from letterbox 640 coords to original image pixel coords then normalize
        const float px1 = (cx - l) / scale, py1 = (cy - t) / scale;
        const float px2 = (cx + r) / scale, py2 = (cy + b) / scale;
        const float x1 = qBound(0.0f, px1, imgW), x2 = qBound(0.0f, px2, imgW);
        const float y1 = qBound(0.0f, py1, imgH), y2 = qBound(0.0f, py2, imgH);
        fb.x = x1 / imgW; fb.y = y1 / imgH;
        fb.w = qMax(0.0f, (x2 - x1) / imgW);
        fb.h = qMax(0.0f, (y2 - y1) / imgH);
        for (int k = 0; k < 5; ++k) {
            const float kx = (cx + kps[i * 10 + k * 2] * stride) / scale / imgW;
            const float ky = (cy + kps[i * 10 + k * 2 + 1] * stride) / scale / imgH;
            fb.kps.append(qBound(0.0f, kx, 1.0f));
            fb.kps.append(qBound(0.0f, ky, 1.0f));
        }
        out.append(fb);
    }
    return out;
}

bool FaceService::initOnnx() {
    if (m_available) return true;
    if (!g_ortLib) {
        g_ortLib = new QLibrary(Paths::onnxDllPath());
        if (!g_ortLib->load()) {
            qWarning() << "onnxruntime load failed:" << g_ortLib->errorString();
            setStatus(QStringLiteral("onnxruntime.dll 加载失败"));
            return false;
        }
    }
    auto getBase = reinterpret_cast<GetApiBaseFn>(g_ortLib->resolve("OrtGetApiBase"));
    if (!getBase) { setStatus(QStringLiteral("OrtGetApiBase 未找到")); return false; }
    const OrtApiBase *base = getBase();
    m_impl->api = base->GetApi(ORT_API_VERSION);
    const OrtApi *api = m_impl->api;
    if (!api) return false;

    OrtStatus *st = api->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "PhotoLibFace", &m_impl->env);
    if (st) { api->ReleaseStatus(st); return false; }
    st = api->CreateSessionOptions(&m_impl->opts);
    if (st) { api->ReleaseStatus(st); return false; }
    api->SetIntraOpNumThreads(m_impl->opts, 2);
    api->SetInterOpNumThreads(m_impl->opts, 1);
    api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &m_impl->memInfo);

    const std::wstring detPath = QDir(Paths::modelsDir()).filePath(QStringLiteral("scrfd.onnx")).toStdWString();
    const std::wstring recPath = QDir(Paths::modelsDir()).filePath(QStringLiteral("arcface_mbf.onnx")).toStdWString();
    st = api->CreateSession(m_impl->env, detPath.c_str(), m_impl->opts, &m_impl->detSession);
    if (st) { qWarning() << "det session error"; api->ReleaseStatus(st); setStatus(QStringLiteral("人脸检测模型加载失败")); return false; }
    st = api->CreateSession(m_impl->env, recPath.c_str(), m_impl->opts, &m_impl->recSession);
    if (st) { api->ReleaseStatus(st); setStatus(QStringLiteral("人脸特征模型加载失败")); return false; }

    m_impl->detIn = sessionInputName(api, m_impl->detSession);
    m_impl->recIn = sessionInputName(api, m_impl->recSession);
    m_impl->detOutNames = sessionOutputNames(api, m_impl->detSession);
    m_impl->recOutNames = sessionOutputNames(api, m_impl->recSession);
    if (m_impl->detOutNames.size() < 9 || m_impl->recOutNames.empty()) {
        setStatus(QStringLiteral("模型输出不匹配"));
        return false;
    }
    m_available = true;
    emit availableChanged();
    setStatus(QStringLiteral("就绪"));
    return true;
}

void FaceService::releaseOnnx() {
    m_impl.reset(new Impl());
}

void FaceService::startScan() {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, &FaceService::startScan, Qt::QueuedConnection);
        return;
    }
    if (m_running && !m_paused) return;
    if (!initOnnx()) return;
    m_stopRequested = false;
    if (!m_running) {
        m_centroids.clear();
        loadCentroids();
    }
    m_running = true;
    m_paused = false;
    emit runningChanged();
    emit pausedChanged();
    setStatus(QStringLiteral("正在识别人脸…"));
    m_pendingCount = Database::instance().unprocessedFacePhotoCount();
    emit progressChanged();
    m_timer->start();
}

void FaceService::stopScan() {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, &FaceService::stopScan, Qt::QueuedConnection);
        return;
    }
    m_stopRequested = true;
    m_timer->stop();
    if (m_running) {
        m_running = false;
        m_paused = false;
        emit runningChanged();
        emit pausedChanged();
    }
    Database::instance().cleanupEmptyPersons();
    setStatus(QStringLiteral("已停止"));
    emit clustersUpdated();
}

void FaceService::pause() {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, &FaceService::pause, Qt::QueuedConnection);
        return;
    }
    if (!m_running || m_paused) return;
    m_stopRequested = true;
    m_paused = true;
    m_timer->stop();
    emit pausedChanged();
    setStatus(QStringLiteral("已暂停"));
}

void FaceService::resume() {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, &FaceService::resume, Qt::QueuedConnection);
        return;
    }
    if (!m_running || !m_paused) return;
    m_stopRequested = false;
    m_paused = false;
    emit pausedChanged();
    setStatus(QStringLiteral("正在识别人脸…"));
    m_timer->start();
}

void FaceService::setStatus(const QString &s) {
    if (m_status == s) return;
    m_status = s;
    emit statusChanged();
}

void FaceService::loadCentroids() {
    auto &db = Database::instance();
    const QVariantList persons = db.personsWithCount();
    for (const QVariant &pv : persons) {
        const qint64 pid = pv.toMap().value(QStringLiteral("id")).toLongLong();
        const QList<QVariantMap> members = db.personMembersWithEmb(pid);
        QVector<float> mean;
        int n = 0;
        for (const QVariantMap &m : members) {
            const QByteArray blob = m.value(QStringLiteral("emb")).toByteArray();
            if (blob.size() != 512 * sizeof(float)) continue;
            QVector<float> v(512);
            memcpy(v.data(), blob.constData(), sizeof(float) * 512);
            if (mean.isEmpty()) mean = v;
            else for (int i = 0; i < 512; ++i) mean[i] += v[i];
            ++n;
        }
        if (n > 0 && !mean.isEmpty()) {
            double norm = 0;
            for (float f : mean) norm += double(f) * f;
            norm = qSqrt(norm);
            for (int i = 0; i < 512; ++i) mean[i] = norm > 0 ? float(mean[i] / norm) : 0.0f;
            m_centroids.insert(pid, {mean, n});
        }
    }
}

qint64 FaceService::matchOrCreatePerson(const QVector<float> &emb) {
    qint64 bestId = 0;
    float bestSim = -1.0f;
    for (auto it = m_centroids.begin(); it != m_centroids.end(); ++it) {
        const float sim = cosineSimilarity(emb, it.value().first);
        if (sim > bestSim) { bestSim = sim; bestId = it.key(); }
    }
    constexpr float kThreshold = 0.45f;
    if (bestId > 0 && bestSim >= kThreshold) {
        auto &slot = m_centroids[bestId];
        const int oldN = slot.second;
        QVector<float> merged(512);
        for (int i = 0; i < 512; ++i) merged[i] = slot.first[i] * oldN + emb[i];
        double norm = 0;
        for (float f : merged) norm += double(f) * f;
        norm = qSqrt(norm);
        for (int i = 0; i < 512; ++i) merged[i] = norm > 0 ? float(merged[i] / norm) : 0.0f;
        slot.first = merged;
        slot.second = oldN + 1;
        return bestId;
    }
    const qint64 newId = Database::instance().createPerson();
    m_centroids.insert(newId, {emb, 1});
    return newId;
}

QList<FaceBox> FaceService::detectFaces(const QImage &imgIn) {
    QList<FaceBox> allBoxes;
    if (imgIn.isNull()) return allBoxes;
    const int iw = imgIn.width(), ih = imgIn.height();
    const float scale = qMin(640.0f / iw, 640.0f / ih);
    const int rw = qMax(32, int(qRound(iw * scale)));
    const int rh = qMax(32, int(qRound(ih * scale)));
    QImage scaled = imgIn.scaled(rw, rh, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB888);
    QImage canvas(640, 640, QImage::Format_RGB888);
    canvas.fill(Qt::black);
    for (int y = 0; y < rh; ++y)
        memcpy(canvas.scanLine(y), scaled.constScanLine(y), size_t(rw) * 3);

    QVector<float> input = blobFromImage(canvas, 127.5f, 128.0f);
    // 9 outputs: 3 scores, 3 bboxes, 3 kps
    std::vector<std::vector<float>> outs(9);
    QString err;
    if (!runOrtSession(m_impl->api, m_impl->detSession, m_impl->memInfo, m_impl->detIn.toStdString(),
                       input, 640, 640, m_impl->detOutNames, outs, &err)) {
        qWarning() << "SCRFD run failed:" << err;
        return allBoxes;
    }
    const int grids[3] = {80, 40, 20};
    const int strides[3] = {8, 16, 32};
    for (int level = 0; level < 3; ++level) {
        QVector<float> s, b, k;
        const auto &sv = outs[level], &bv = outs[3 + level], &kv = outs[6 + level];
        s = QVector<float>(sv.begin(), sv.end());
        b = QVector<float>(bv.begin(), bv.end());
        k = QVector<float>(kv.begin(), kv.end());
        QList<FaceBox> levelBoxes = decodeScrfd(s, b, k, grids[level], strides[level], float(iw), float(ih), scale, 0.5f);
        allBoxes.append(levelBoxes);
    }
    // Non-maximum suppression
    std::sort(allBoxes.begin(), allBoxes.end(), [](const FaceBox &a, const FaceBox &b) { return a.score > b.score; });
    QList<FaceBox> kept;
    QVector<bool> suppressed(allBoxes.size(), false);
    for (int i = 0; i < allBoxes.size(); ++i) {
        if (suppressed[i]) continue;
        const FaceBox &bi = allBoxes[i];
        if (bi.w * iw < 16.0f || bi.h * ih < 16.0f) continue; // skip tiny noise faces
        kept.append(bi);
        for (int j = i + 1; j < allBoxes.size(); ++j) {
            if (!suppressed[j] && iou(bi, allBoxes[j]) > 0.4f) suppressed[j] = true;
        }
        if (kept.size() >= 40) break;
    }
    return kept;
}

QVector<float> FaceService::computeEmbedding(const QImage &img, const FaceBox &box) {
    static const float dst[10] = {38.2946f, 51.6963f, 73.5318f, 51.5014f, 56.0252f, 71.7366f, 41.5493f, 92.3655f, 70.7299f, 92.2041f};
    QVector<float> src(10);
    for (int i = 0; i < 10; ++i) {
        if (box.kps.size() >= 10) src[i] = box.kps[i] * (i % 2 == 0 ? img.width() : img.height());
        else src[i] = (i % 2 == 0 ? box.x + box.w * 0.5f : box.y + box.h * 0.5f) * (i % 2 == 0 ? img.width() : img.height());
    }
    float m[6] = {1, 0, 0, 0, 1, 0};
    estimateSimilarityTransform(src, QVector<float>(dst, dst + 10), m);
    QImage aligned = warpAffineBilinear(img, m, 112, 112);
    QVector<float> input = blobFromImage(aligned, 127.5f, 127.5f);

    // Run recognition via helper with dynamic output vector count
    const OrtApi *api = m_impl->api;
    OrtValue *inTensor = nullptr;
    const int64_t dims[4] = {1, 3, 112, 112};
    OrtStatus *st = api->CreateTensorWithDataAsOrtValue(m_impl->memInfo, input.data(), input.size() * sizeof(float), dims, 4,
                                                        ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &inTensor);
    QVector<float> emb;
    if (st) { api->ReleaseStatus(st); return emb; }
    const QByteArray recInUtf8 = m_impl->recIn.toUtf8();
    const char *inNames[1] = {recInUtf8.constData()};
    OrtValue *outVal = nullptr;
    std::string outName = m_impl->recOutNames.at(0);
    const char *outNames[1] = {outName.c_str()};
    st = api->Run(m_impl->recSession, nullptr, inNames, &inTensor, 1, outNames, 1, &outVal);
    api->ReleaseValue(inTensor);
    if (!st && outVal) {
        OrtTensorTypeAndShapeInfo *info = nullptr;
        api->GetTensorTypeAndShape(outVal, &info);
        size_t count = 0;
        if (info) api->GetTensorShapeElementCount(info, &count);
        void *ptr = nullptr;
        api->GetTensorMutableData(outVal, &ptr);
        if (ptr && count >= 512) {
            const float *f = static_cast<const float *>(ptr);
            emb = QVector<float>(f, f + 512);
        }
        if (info) api->ReleaseTensorTypeAndShapeInfo(info);
        api->ReleaseValue(outVal);
    }
    if (st) {
        const char *msg = api->GetErrorMessage(st);
        qWarning() << "ArcFace Run failed:" << (msg ? msg : "unknown");
        api->ReleaseStatus(st);
    }
    // L2 normalize
    if (!emb.isEmpty()) {
        double norm = 0;
        for (float f : emb) norm += double(f) * f;
        norm = qSqrt(norm);
        if (norm > 0) for (float &v : emb) v = float(v / norm);
    }
    return emb;
}

void FaceService::processOnePhoto(qint64 photoId, const QString &path) {
    auto &db = Database::instance();
    if (!QFileInfo::exists(path)) { db.markFaceScanned(photoId, true); return; }
    QImage img = ImageDecoder::decode(path, 960, false);
    if (img.isNull()) { db.markFaceScanned(photoId, true); return; }
    const QList<FaceBox> faces = detectFaces(img);
    int newPersonsOrFaces = 0;
    for (const FaceBox &box : faces) {
        QVector<float> emb = computeEmbedding(img, box);
        if (emb.size() != 512) continue;
        const QByteArray blob(reinterpret_cast<const char *>(emb.constData()), int(emb.size() * sizeof(float)));
        const qint64 faceId = db.insertFace(photoId, {box.x, box.y, box.w, box.h}, blob);
        const qint64 pid = matchOrCreatePerson(emb);
        if (faceId > 0 && pid > 0) db.assignFaceToPerson(faceId, pid);
        ++newPersonsOrFaces;
    }
    (void)newPersonsOrFaces;
    db.markFaceScanned(photoId, true);
}

void FaceService::tick() {
    if (!m_running || m_paused) return;
    auto &db = Database::instance();
    const QList<PhotoRecord> batch = db.nextUnprocessedFacePhotos(3);
    if (batch.isEmpty()) {
        m_pendingCount = 0;
        emit progressChanged();
        emit clustersUpdated();
        stopScan();
        setStatus(QStringLiteral("人物扫描完成"));
        return;
    }
    if (m_jobBusy.load()) return;
    m_jobBusy = true;
    m_timer->stop();
    QPointer<FaceService> guard(this);
    m_jobFuture = QtConcurrent::run([guard, batch]() {
        if (guard) {
            for (const PhotoRecord &rec : batch) {
                if (!guard || guard->m_stopRequested.load()) break;
                guard->processOnePhoto(rec.id, rec.path);
            }
            guard->m_jobBusy.store(false);
        }
    });
    QTimer *poll = new QTimer(this);
    poll->setInterval(60);
    connect(poll, &QTimer::timeout, this, [this, poll]() {
        if (m_jobBusy.load()) return;
        poll->stop();
        poll->deleteLater();
        m_pendingCount = Database::instance().unprocessedFacePhotoCount();
        emit progressChanged();
        if (++m_ticksSinceNotify >= 6) {
            m_ticksSinceNotify = 0;
            emit clustersUpdated();
        }
        if (m_running && !m_paused) m_timer->start();
    });
    poll->start();
}
