#include "ExifReader.h"
#include <QFile>
#include <QDate>
#include <QTime>
#include <QDateTime>
#include <QImage>
#include <QTransform>

namespace {
struct TiffCtx {
    const uchar *base;
    qsizetype size;
    bool le;
    bool ok(bool cond) const { return cond; }
    bool range(qsizetype off, qsizetype len) const {
        return off >= 0 && len >= 0 && off + len <= size && off + len >= off;
    }
    quint16 u16(qsizetype off) const {
        if (!range(off, 2)) return 0;
        if (le) return quint16(base[off]) | (quint16(base[off + 1]) << 8);
        return (quint16(base[off]) << 8) | quint16(base[off + 1]);
    }
    quint32 u32(qsizetype off) const {
        if (!range(off, 4)) return 0;
        if (le) return quint32(base[off]) | (quint32(base[off + 1]) << 8) |
                       (quint32(base[off + 2]) << 16) | (quint32(base[off + 3]) << 24);
        return (quint32(base[off]) << 24) | (quint32(base[off + 1]) << 16) |
               (quint32(base[off + 2]) << 8) | quint32(base[off + 3]);
    }
};

int typeSize(int type) {
    switch (type) {
    case 1: case 2: case 6: case 7: return 1;
    case 3: case 8: return 2;
    case 4: case 9: case 11: return 4;
    case 5: case 10: return 8;
    default: return 0;
    }
}

void parseIfd(TiffCtx &ctx, quint32 ifdOff, ExifInfo &out, int depth);

QString readAscii(TiffCtx &ctx, qsizetype valuePos, quint32 offsetVal, quint32 count) {
    if (count == 0 || count > 4096) return QString();
    qsizetype pos = (count <= 4) ? valuePos : qsizetype(offsetVal);
    if (!ctx.range(pos, count)) return QString();
    int len = 0;
    while (len < int(count) && ctx.base[pos + len] != 0) ++len;
    return QString::fromLatin1(reinterpret_cast<const char *>(ctx.base + pos), len).trimmed();
}

double readNumber(TiffCtx &ctx, int type, qsizetype valuePos, quint32 offsetVal) {
    qsizetype pos = valuePos;
    const int sz = typeSize(type);
    if (sz == 0) return 0;
    if (sz * 1 > 4) pos = qsizetype(offsetVal);
    if (!ctx.range(pos, sz)) return 0;
    if (type == 3) return ctx.u16(pos);
    if (type == 4) return double(ctx.u32(pos));
    if (type == 5 || type == 10) {
        if (!ctx.range(pos, 8)) return 0;
        double num = double(ctx.u32(pos));
        double den = double(ctx.u32(pos + 4));
        return den != 0.0 ? num / den : 0.0;
    }
    return 0;
}

double readRationalAt(TiffCtx &ctx, quint32 off) {
    if (!ctx.range(qsizetype(off), 8)) return 0;
    double num = ctx.u32(qsizetype(off));
    double den = ctx.u32(qsizetype(off) + 4);
    return den != 0.0 ? num / den : 0.0;
}

QDateTime parseExifDate(const QString &s) {
    // "2024:05:01 13:45:12" optionally with subseconds offset
    QString t = s.trimmed();
    if (t.length() < 19 || t.at(4) != QLatin1Char(':')) return QDateTime();
    QString norm = t.left(19);
    norm[4] = QLatin1Char('-');
    norm[7] = QLatin1Char('-');
    QDateTime dt = QDateTime::fromString(norm, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (!dt.isValid()) return QDateTime();
    dt.setTimeSpec(Qt::LocalTime);
    return dt;
}

void parseGpsIfd(TiffCtx &ctx, quint32 ifdOff, ExifInfo &out) {
    if (!ctx.range(qsizetype(ifdOff), 2)) return;
    const quint16 n = ctx.u16(qsizetype(ifdOff));
    if (n > 1024) return;
    int latIdx = -1, lonIdx = -1;
    quint32 latOff = 0, lonOff = 0;
    QString latRef, lonRef;
    for (int i = 0; i < n; ++i) {
        qsizetype e = qsizetype(ifdOff) + 2 + qsizetype(i) * 12;
        if (!ctx.range(e, 12)) break;
        const quint16 tag = ctx.u16(e);
        const quint16 type = ctx.u16(e + 2);
        const quint32 count = ctx.u32(e + 4);
        const quint32 valOff = ctx.u32(e + 8);
        if (tag == 1) latRef = readAscii(ctx, e + 8, valOff, count);
        else if (tag == 2) { latIdx = 1; latOff = valOff; }
        else if (tag == 3) lonRef = readAscii(ctx, e + 8, valOff, count);
        else if (tag == 4) { lonIdx = 1; lonOff = valOff; }
    }
    (void)typeSize;
    if (latIdx != -1 && lonIdx != -1) {
        double lat = readRationalAt(ctx, latOff) + 0.0;
        double d1 = readRationalAt(ctx, latOff), m1 = readRationalAt(ctx, latOff + 8), s1 = readRationalAt(ctx, latOff + 16);
        double d2 = readRationalAt(ctx, lonOff), m2 = readRationalAt(ctx, lonOff + 8), s2 = readRationalAt(ctx, lonOff + 16);
        lat = d1 + m1 / 60.0 + s1 / 3600.0;
        double lon = d2 + m2 / 60.0 + s2 / 3600.0;
        if (latRef.startsWith(QLatin1Char('S'), Qt::CaseInsensitive)) lat = -lat;
        if (lonRef.startsWith(QLatin1Char('W'), Qt::CaseInsensitive)) lon = -lon;
        if (lat != 0 || lon != 0) { out.gpsLat = lat; out.gpsLon = lon; out.hasGps = true; }
    }
}

void parseIfd(TiffCtx &ctx, quint32 ifdOff, ExifInfo &out, int depth) {
    if (depth > 4 || !ctx.range(qsizetype(ifdOff), 2)) return;
    const quint16 n = ctx.u16(qsizetype(ifdOff));
    if (n > 2048) return;
    quint32 exifIfd = 0, gpsIfd = 0;
    for (int i = 0; i < n; ++i) {
        qsizetype e = qsizetype(ifdOff) + 2 + qsizetype(i) * 12;
        if (!ctx.range(e, 12)) break;
        const quint16 tag = ctx.u16(e);
        const quint16 type = ctx.u16(e + 2);
        const quint32 count = ctx.u32(e + 4);
        const quint32 valOff = ctx.u32(e + 8);
        switch (tag) {
        case 0x010F: out.make = readAscii(ctx, e + 8, valOff, count); break;
        case 0x0110: out.model = readAscii(ctx, e + 8, valOff, count); break;
        case 0x0112: out.orientation = int(readNumber(ctx, type, e + 8, valOff)); break;
        case 0x0100: out.width = int(readNumber(ctx, type, e + 8, valOff)); break;
        case 0x0101: out.height = int(readNumber(ctx, type, e + 8, valOff)); break;
        case 0x8769: exifIfd = valOff; break;
        case 0x8825: gpsIfd = valOff; break;
        case 0x9003: case 0x9004: case 0x0132: {
            if (!out.hasDate || tag == 0x9003) {
                QDateTime dt = parseExifDate(readAscii(ctx, e + 8, valOff, count));
                if (dt.isValid()) { out.dateTimeMs = dt.toMSecsSinceEpoch(); out.hasDate = true; }
            }
            break;
        }
        case 0x920A: out.focal = readNumber(ctx, type, e + 8, valOff); break;
        case 0x829D: out.aperture = readNumber(ctx, type, e + 8, valOff); break;
        case 0x8827: out.iso = int(readNumber(ctx, type, e + 8, valOff)); break;
        case 0xA002: out.width = int(readNumber(ctx, type, e + 8, valOff)); break;
        case 0xA003: out.height = int(readNumber(ctx, type, e + 8, valOff)); break;
        case 0xA434: out.lens = readAscii(ctx, e + 8, valOff, count); break;
        case 0x829A: {
            double s = readNumber(ctx, type, e + 8, valOff);
            if (s > 0) {
                if (s < 1.0) {
                    int den = qRound(1.0 / s);
                    out.shutter = QStringLiteral("1/%1s").arg(den);
                } else {
                    out.shutter = QString::number(s, 'f', 1) + QStringLiteral("s");
                }
            }
            break;
        }
        default: break;
        }
    }
    if (out.orientation < 1 || out.orientation > 8) out.orientation = 1;
    if (exifIfd) parseIfd(ctx, exifIfd, out, depth + 1);
    if (gpsIfd) parseGpsIfd(ctx, gpsIfd, out);
}
} // namespace

ExifInfo ExifReader::parseTiff(const uchar *data, qsizetype size) {
    ExifInfo out;
    if (!data || size < 8) return out;
    TiffCtx ctx{data, size, true};
    if (data[0] == 'I' && data[1] == 'I') ctx.le = true;
    else if (data[0] == 'M' && data[1] == 'M') ctx.le = false;
    else return out;
    if (ctx.u16(2) != 42) return out;
    parseIfd(ctx, ctx.u32(4), out, 0);
    return out;
}

ExifInfo ExifReader::parseExifBlob(const QByteArray &blob) {
    if (blob.size() < 8) return ExifInfo();
    const uchar *p = reinterpret_cast<const uchar *>(blob.constData());
    if ((p[0] == 'I' && p[1] == 'I') || (p[0] == 'M' && p[1] == 'M'))
        return parseTiff(p, blob.size());
    if ((blob.size() >= 6 && memcmp(blob.constData(), "Exif\0\0", 6) == 0) && blob.size() > 14)
        return parseTiff(p + 6, blob.size() - 6);
    // HEIF Exif item: first 4 bytes big-endian offset to TIFF header from end of offset field
    if (blob.size() > 12) {
        quint32 off = (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | quint32(p[3]);
        qsizetype tiffPos = 4 + qsizetype(off);
        if (tiffPos >= 4 && tiffPos + 8 <= blob.size())
            return parseTiff(p + tiffPos, blob.size() - tiffPos);
    }
    return ExifInfo();
}

ExifInfo ExifReader::parseJpegBytes(const QByteArray &data) {
    ExifInfo out;
    const int sz = data.size();
    if (sz < 4 || uchar(data[0]) != 0xFF || uchar(data[1]) != 0xD8) return out;
    const uchar *p = reinterpret_cast<const uchar *>(data.constData());
    int pos = 2;
    while (pos + 4 < sz) {
        if (p[pos] != 0xFF) { ++pos; continue; }
        int marker = p[pos + 1];
        while (marker == 0xFF && pos + 2 < sz) { ++pos; marker = p[pos + 1]; }
        if (marker == 0xDA || marker == 0xD9) break; // start of scan or EOI
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) { pos += 2; continue; }
        int segLen = (int(p[pos + 2]) << 8) | int(p[pos + 3]);
        if (segLen < 2 || pos + 2 + segLen > sz) break;
        if (marker == 0xE1 && segLen >= 8 && memcmp(p + pos + 4, "Exif\0\0", 6) == 0) {
            out = parseTiff(p + pos + 10, segLen - 8);
            return out;
        }
        // SOF0/SOF1/SOF2 fallback for pixel dimensions
        if (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC && segLen >= 7) {
            out.height = (int(p[pos + 5]) << 8) | int(p[pos + 6]);
            out.width = (int(p[pos + 7]) << 8) | int(p[pos + 8]);
        }
        pos += 2 + segLen;
    }
    return out;
}

ExifInfo ExifReader::readFromFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return ExifInfo();
    const QByteArray head = f.read(512 * 1024);
    if (head.size() >= 8) {
        const uchar *p = reinterpret_cast<const uchar *>(head.constData());
        if ((p[0] == 'I' && p[1] == 'I') || (p[0] == 'M' && p[1] == 'M'))
            return parseTiff(p, head.size());
    }
    ExifInfo out = parseJpegBytes(head);
    if (out.hasDate) return out;
    // Some RAW files store Exif in TIFF IFDs not found as JPEG APP1; try TIFF parse anyway for maker notes
    return out;
}

QImage ExifReader::applyOrientation(const QImage &img, int orientation) {
    if (img.isNull() || orientation <= 1 || orientation > 8) return img;
    QTransform t;
    switch (orientation) {
    case 2: t.scale(-1, 1); break;
    case 3: t.rotate(180); break;
    case 4: t.scale(1, -1); break;
    case 5: t.rotate(90); t.scale(-1, 1); break;
    case 6: t.rotate(90); break;
    case 7: t.rotate(270); t.scale(-1, 1); break;
    case 8: t.rotate(270); break;
    }
    return img.transformed(t, Qt::SmoothTransformation);
}
