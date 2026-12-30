#include "ImageDecoder.h"
#include "ExifReader.h"
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QImageReader>
#include <QTransform>
#include <QDebug>
#include <algorithm>
#include <libheif/heif.h>
#include <libraw/libraw.h>

static QImage scaleDown(const QImage &img, int targetSize) {
    if (img.isNull() || targetSize <= 0) return img;
    if (img.width() <= targetSize && img.height() <= targetSize) return img;
    return img.scaled(targetSize, targetSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

static QImage decodeHeic(const QString &path, int targetSize, QString *error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取文件");
        return QImage();
    }
    QByteArray bytes = f.readAll();
    heif_context *ctx = heif_context_alloc();
    if (!ctx) { if (error) *error = QStringLiteral("内存不足"); return QImage(); }
    heif_error err = heif_context_read_from_memory(ctx, bytes.constData(), bytes.size(), nullptr);
    QImage result;
    if (err.code != heif_error_Ok) {
        if (error) *error = QString::fromUtf8(err.message);
        heif_context_free(ctx);
        return QImage();
    }
    heif_image_handle *handle = nullptr;
    err = heif_context_get_primary_image_handle(ctx, &handle);
    if (err.code == heif_error_Ok && handle) {
        int w = heif_image_handle_get_width(handle);
        int h = heif_image_handle_get_height(handle);
        heif_image *img = nullptr;
        err = heif_decode_image(handle, &img, heif_colorspace_RGB, heif_chroma_interleaved_RGB, nullptr);
        if (err.code == heif_error_Ok && img) {
            int stride = 0;
            const uint8_t *plane = heif_image_get_plane_readonly(img, heif_channel_interleaved, &stride);
            int iw = heif_image_get_width(img, heif_channel_interleaved);
            int ih = heif_image_get_height(img, heif_channel_interleaved);
            if (plane && iw > 0 && ih > 0) {
                // libheif RGB interleaved plane is packed 3 bytes/pixel (R,G,B); convert properly to 32-bit ARGB
                QImage tmp(iw, ih, QImage::Format_RGB888);
                for (int y = 0; y < ih; ++y) {
                    memcpy(tmp.scanLine(y), plane + qsizetype(y) * stride, size_t(iw) * 3);
                }
                tmp = tmp.convertToFormat(QImage::Format_RGB32);
                // Orientation from Exif metadata block if present
                int orient = 1;
                int metaCount = heif_image_handle_get_number_of_metadata_blocks(handle, "Exif");
                if (metaCount > 0) {
                    QVector<heif_item_id> ids(qMin(metaCount, 8));
                    int got = heif_image_handle_get_list_of_metadata_block_IDs(handle, "Exif", ids.data(), ids.size());
                    if (got > 0) {
                        size_t msz = heif_image_handle_get_metadata_size(handle, ids.at(0));
                        if (msz > 8 && msz < 16 * 1024 * 1024) {
                            QByteArray mbytes(int(msz), Qt::Uninitialized);
                            if (heif_image_handle_get_metadata(handle, ids.at(0), mbytes.data()).code == heif_error_Ok) {
                                ExifInfo info = ExifReader::parseExifBlob(mbytes);
                                orient = info.orientation;
                            }
                        }
                    }
                }
                if (orient != 1) tmp = ExifReader::applyOrientation(tmp, orient);
                result = scaleDown(tmp, targetSize);
            }
            heif_image_release(img);
        } else if (error) {
            *error = QString::fromUtf8(err.message);
        }
        (void)w; (void)h;
        heif_image_handle_release(handle);
    } else if (error) {
        *error = QString::fromUtf8(err.message);
    }
    heif_context_free(ctx);
    return result;
}

static int mapDcrawFlipToExif(int flip) {
    switch (flip) {
    case 0: case 1: return 1;
    case 3: return 3;
    case 5: return 8; // 90 CCW == 270 CW
    case 6: return 6; // 90 CW
    default: return 1;
    }
}

static QImage decodeRaw(const QString &path, int targetSize, bool fullResolution,
                        int *outOrigW, int *outOrigH, QString *error) {
    LibRaw raw;
    int ret = raw.open_file(path.toStdWString().c_str());
    if (ret != LIBRAW_SUCCESS) {
        if (error) *error = QStringLiteral("RAW 打开失败 (%1)").arg(ret);
        return QImage();
    }
    if (outOrigW) *outOrigW = raw.imgdata.sizes.width;
    if (outOrigH) *outOrigH = raw.imgdata.sizes.height;

    int exifOrient = mapDcrawFlipToExif(raw.imgdata.sizes.flip);
    QImage img;

    if (!fullResolution) {
        if (raw.unpack_thumb() == LIBRAW_SUCCESS) {
            const libraw_thumbnail_t &t = raw.imgdata.thumbnail;
            if (t.tformat == LIBRAW_THUMBNAIL_JPEG && t.thumb && t.tlength > 0) {
                img = QImage::fromData(reinterpret_cast<const uchar *>(t.thumb), int(t.tlength));
                if (!img.isNull() && exifOrient > 1)
                    img = ExifReader::applyOrientation(img, exifOrient);
            } else if (t.tformat == LIBRAW_THUMBNAIL_BITMAP && t.thumb && t.tcolors == 3 && t.twidth > 0) {
                int w = t.twidth, h = t.theight;
                QImage tmp(w, h, QImage::Format_RGB32);
                for (int y = 0; y < h; ++y) {
                    const uchar *src = reinterpret_cast<const uchar *>(t.thumb) + qsizetype(y) * (w * 3);
                    uint32_t *dst = reinterpret_cast<uint32_t *>(tmp.scanLine(y));
                    for (int x = 0; x < w; ++x)
                        dst[x] = 0xFF000000u | (uint32_t(src[x * 3]) << 16) | (uint32_t(src[x * 3 + 1]) << 8) | uint32_t(src[x * 3 + 2]);
                }
                img = tmp;
            }
            // Use embedded preview as long as it is reasonably sized for the request
            if (!img.isNull() && targetSize > 0) {
                // If embedded thumbnail is too small (< half requested), fall back to half-res decode
                if (qMin(img.width(), img.height()) >= qMin(targetSize / 3, 800)) {
                    raw.recycle();
                    return scaleDown(img, targetSize);
                }
            } else if (!img.isNull() && targetSize <= 0) {
                // Still prefer a real full decode for 100% view below
            }
        }
    }

    // Fallback / full-resolution decode
    raw.imgdata.params.output_bps = 8;
    raw.imgdata.params.output_color = 1; // sRGB
    raw.imgdata.params.use_auto_wb = 0;
    if (!fullResolution && targetSize > 0) {
        int maxDim = qMax(raw.imgdata.sizes.width, raw.imgdata.sizes.height);
        if (targetSize < maxDim / 2) raw.imgdata.params.half_size = 1;
    }
    if (raw.unpack() == LIBRAW_SUCCESS && raw.dcraw_process() == LIBRAW_SUCCESS) {
        int err = 0;
        libraw_processed_image_t *proc = raw.dcraw_make_mem_image(&err);
        if (proc && proc->type == LIBRAW_IMAGE_BITMAP && proc->data) {
            int w = proc->width, h = proc->height, c = proc->colors;
            QImage tmp(w, h, QImage::Format_RGB32);
            const uchar *base = proc->data;
            for (int y = 0; y < h; ++y) {
                const uchar *row = base + qsizetype(y) * w * c;
                uint32_t *dst = reinterpret_cast<uint32_t *>(tmp.scanLine(y));
                for (int x = 0; x < w; ++x) {
                    if (c >= 3)
                        dst[x] = 0xFF000000u | (uint32_t(row[x * c]) << 16) | (uint32_t(row[x * c + 1]) << 8) | uint32_t(row[x * c + 2]);
                    else
                        dst[x] = 0xFF000000u | (uint32_t(row[x]) << 16) | (uint32_t(row[x]) << 8) | uint32_t(row[x]);
                }
            }
            img = tmp;
        }
        if (proc) LibRaw::dcraw_clear_mem(proc);
    } else if (!img.isNull() && !fullResolution) {
        // Keep embedded preview if full decode failed
        if (outOrigW && outOrigH) { /* keep */ }
    } else if (error) {
        *error = QStringLiteral("RAW 解码失败");
    }
    if (!img.isNull() && exifOrient > 1 && fullResolution) {
        // dcraw_process applies orientation only when user_flip unset (-1 default uses sizes.flip)
    }
    raw.recycle();
    return scaleDown(img, targetSize);
}

QImage ImageDecoder::decode(const QString &path, int targetSize, bool fullResolution,
                            int *outOrigW, int *outOrigH, QString *error) {
    const QString ext = QFileInfo(path).suffix().toLower();
    QImage img;
    if (isHeicExt(ext)) {
        img = decodeHeic(path, targetSize, error);
    } else if (isRawExt(ext)) {
        img = decodeRaw(path, targetSize, fullResolution, outOrigW, outOrigH, error);
        if (outOrigW && *outOrigW > 0) {
            // dimensions reported by LibRaw are unrotated raw sensor dims; swap for 90-degree rotations
            // raw.decode path below handles orientation via QImage result ratio
        }
    } else {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        reader.setDecideFormatFromContent(true);
        QSize sz = reader.size();
        if (sz.isValid()) {
            bool landscapeSwapped = (reader.transformation() == QImageIOHandler::TransformationRotate90) ||
                                    (reader.transformation() == QImageIOHandler::TransformationRotate270);
            QSize disp = landscapeSwapped ? QSize(sz.height(), sz.width()) : sz;
            if (outOrigW) *outOrigW = disp.width();
            if (outOrigH) *outOrigH = disp.height();
            if (!fullResolution && targetSize > 0 && disp.width() > 0 && disp.height() > 0) {
                QSize target = disp.scaled(targetSize, targetSize, Qt::KeepAspectRatio);
                reader.setScaledSize(target);
            }
        }
        img = reader.read();
        if (img.isNull()) {
            if (error) *error = reader.errorString();
            return QImage();
        }
        img = scaleDown(img, targetSize);
    }
    if (outOrigW && outOrigH) {
        if (isHeicExt(ext)) {
            // decodeHeic reports oriented size via img; use img ratio when orig not set
            if (*outOrigW == 0 && !img.isNull()) { *outOrigW = img.width(); *outOrigH = img.height(); }
        }
        if (isRawExt(ext) && !img.isNull() && *outOrigW > 0 && *outOrigH > 0) {
            bool orientedSwap = ((double(img.width()) / img.height()) > 1.0) != (double(*outOrigW) / *outOrigH > 1.0);
            if (orientedSwap) std::swap(*outOrigW, *outOrigH);
        }
    }
    return img;
}

bool ImageDecoder::readDimensions(const QString &path, int &w, int &h) {
    w = 0; h = 0;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QSize sz = reader.size();
    if (sz.isValid()) {
        bool swap = (reader.transformation() == QImageIOHandler::TransformationRotate90) ||
                    (reader.transformation() == QImageIOHandler::TransformationRotate270);
        w = swap ? sz.height() : sz.width();
        h = swap ? sz.width() : sz.height();
        return true;
    }
    const QString ext = QFileInfo(path).suffix().toLower();
    if (isHeicExt(ext)) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            QByteArray bytes = f.readAll();
            heif_context *ctx = heif_context_alloc();
            if (ctx && heif_context_read_from_memory(ctx, bytes.constData(), bytes.size(), nullptr).code == heif_error_Ok) {
                heif_image_handle *handle = nullptr;
                if (heif_context_get_primary_image_handle(ctx, &handle).code == heif_error_Ok && handle) {
                    w = heif_image_handle_get_width(handle);
                    h = heif_image_handle_get_height(handle);
                    heif_image_handle_release(handle);
                    heif_context_free(ctx);
                    return w > 0 && h > 0;
                }
            }
            if (ctx) heif_context_free(ctx);
        }
    }
    return false;
}

bool ImageDecoder::isHeicExt(const QString &e) {
    return e == QLatin1String("heic") || e == QLatin1String("heif");
}

bool ImageDecoder::isRawExt(const QString &e) {
    static const QSet<QString> rawExts = {
        QStringLiteral("cr2"), QStringLiteral("cr3"), QStringLiteral("crw"),
        QStringLiteral("nef"), QStringLiteral("nrw"), QStringLiteral("arw"),
        QStringLiteral("dng"), QStringLiteral("orf"), QStringLiteral("rw2"),
        QStringLiteral("raf"), QStringLiteral("pef"), QStringLiteral("srf"),
        QStringLiteral("srw"), QStringLiteral("erf"), QStringLiteral("mrw"),
        QStringLiteral("x3f"), QStringLiteral("3fr"), QStringLiteral("iiq")
    };
    return rawExts.contains(e);
}

bool ImageDecoder::isSupportedExt(const QString &e) {
    static const QSet<QString> common = {
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"),
        QStringLiteral("webp"), QStringLiteral("bmp"), QStringLiteral("gif"),
        QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("jfif")
    };
    return common.contains(e) || isHeicExt(e) || isRawExt(e);
}

QStringList ImageDecoder::supportedExtensions() {
    return {QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("jfif"), QStringLiteral("png"),
            QStringLiteral("webp"), QStringLiteral("bmp"), QStringLiteral("gif"), QStringLiteral("tif"),
            QStringLiteral("tiff"), QStringLiteral("heic"), QStringLiteral("heif"),
            QStringLiteral("cr2"), QStringLiteral("cr3"), QStringLiteral("crw"), QStringLiteral("nef"),
            QStringLiteral("nrw"), QStringLiteral("arw"), QStringLiteral("dng"), QStringLiteral("orf"),
            QStringLiteral("rw2"), QStringLiteral("raf"), QStringLiteral("pef"), QStringLiteral("srf"),
            QStringLiteral("srw"), QStringLiteral("erf"), QStringLiteral("mrw"), QStringLiteral("x3f"),
            QStringLiteral("3fr"), QStringLiteral("iiq")};
}
