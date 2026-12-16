// EPM: Amiga picture formats for Qt (AmigaOS 4)
//  - EpmIffPlugin: built-in IFF reader: ILBM (1-8 planes with CMAP, EHB, HAM6, HAM8, 24/32-bit
//    "deep" ILBM, ByteRun1-compressed or not, optional mask plane) and PBM (chunky, DPaint).
//  - EpmDatatypesPlugin: anything else no other reader understands is handed to the installed
//    AmigaOS picture datatypes (as MultiView does), so formats the user has datatypes for work too.
#include <QImageIOPlugin>
#include <QImageIOHandler>
#include <QImage>
#include <QIODevice>
#include <QFile>
#include <QFileInfo>
#include <QVariant>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/datatypes.h>
#include <datatypes/pictureclass.h>
#include <intuition/classusr.h>

#include <cstring>

namespace {

inline quint32 be32(const uchar *p) { return quint32(p[0]) << 24 | quint32(p[1]) << 16 | quint32(p[2]) << 8 | p[3]; }
inline quint16 be16(const uchar *p) { return quint16(p[0] << 8 | p[1]); }

// Test switch: "setenv EPM_DTTEST 1" sends IFF pictures through datatypes instead of the built-in reader
bool dtTest() { static const bool on = qEnvironmentVariableIsSet("EPM_DTTEST"); return on; }

bool unpackRow(const uchar *&src, const uchar *end, uchar *dst, int bytes)
{
    while (bytes > 0) {
        if (src >= end)
            return false;
        const signed char n = (signed char)*src++;
        if (n >= 0) {
            const int count = n + 1;
            if (count > bytes || src + count > end)
                return false;
            memcpy(dst, src, count);
            src += count; dst += count; bytes -= count;
        } else if (n != -128) {
            const int count = -n + 1;
            if (count > bytes || src >= end)
                return false;
            memset(dst, *src++, count);
            dst += count; bytes -= count;
        }
    }
    return true;
}

struct IffInfo {
    bool pbm = false;
    int w = 0, h = 0, planes = 0, masking = 0, compression = 0;
    QByteArray cmap, body;
    quint32 camg = 0;
};

// Walks the FORM; with wantBody false it stops after BMHD (for the size and quick checks)
bool parseIff(const QByteArray &data, IffInfo *info, bool wantBody)
{
    const uchar *d = (const uchar *)data.constData();
    if (data.size() < 12 || memcmp(d, "FORM", 4) != 0)
        return false;
    if (memcmp(d + 8, "ILBM", 4) == 0)
        info->pbm = false;
    else if (memcmp(d + 8, "PBM ", 4) == 0)
        info->pbm = true;
    else
        return false;
    qsizetype pos = 12;
    const qsizetype end = qMin<qsizetype>(data.size(), qsizetype(be32(d + 4)) + 8);
    bool haveHeader = false;
    while (pos + 8 <= end) {
        const uchar *ck = d + pos;
        const qsizetype len = be32(ck + 4);
        const qsizetype bodyStart = pos + 8;
        const qsizetype avail = qMin<qsizetype>(len, end - bodyStart);
        if (avail < 0)
            break;
        if (memcmp(ck, "BMHD", 4) == 0 && avail >= 20) {
            const uchar *b = d + bodyStart;
            info->w = be16(b); info->h = be16(b + 2);
            info->planes = b[8]; info->masking = b[9]; info->compression = b[10];
            haveHeader = true;
            if (!wantBody)
                return info->w > 0 && info->h > 0;
        } else if (memcmp(ck, "CMAP", 4) == 0) {
            info->cmap = data.mid(bodyStart, avail);
        } else if (memcmp(ck, "CAMG", 4) == 0 && avail >= 4) {
            info->camg = be32(d + bodyStart);
        } else if (memcmp(ck, "BODY", 4) == 0) {
            info->body = data.mid(bodyStart, avail);
            break;
        }
        pos = bodyStart + len + (len & 1);
    }
    return haveHeader && info->w > 0 && info->h > 0 && (!wantBody || !info->body.isEmpty());
}

QImage decodeIff(const IffInfo &f)
{
    const int w = f.w, h = f.h, nPlanes = f.planes;
    if (f.compression > 1)
        return QImage();
    if (!f.pbm && (nPlanes < 1 || (nPlanes > 8 && nPlanes != 24 && nPlanes != 32)))
        return QImage();
    if (f.pbm && nPlanes != 8)
        return QImage();

    QList<QRgb> pal;
    for (int i = 0; i + 2 < f.cmap.size(); i += 3)
        pal << qRgb(uchar(f.cmap[i]), uchar(f.cmap[i + 1]), uchar(f.cmap[i + 2]));
    // Old 4-bit-per-gun palettes (low nibble 0 everywhere): scale them up
    bool fourBit = !pal.isEmpty();
    for (int i = 0; i < f.cmap.size() && fourBit; i++)
        fourBit = (uchar(f.cmap[i]) & 0x0f) == 0;
    if (fourBit)
        for (QRgb &c : pal)
            c = qRgb(qRed(c) | qRed(c) >> 4, qGreen(c) | qGreen(c) >> 4, qBlue(c) | qBlue(c) >> 4);

    const bool ham = !f.pbm && (f.camg & 0x800) && (nPlanes == 6 || nPlanes == 8);
    const bool ehb = !f.pbm && (((f.camg & 0x80) && nPlanes == 6) || (nPlanes == 6 && !ham && pal.size() == 32));
    if (ehb) {
        const int base = int(qMin<qsizetype>(pal.size(), 32));
        for (int i = 0; i < base; i++)
            pal << qRgb(qRed(pal[i]) / 2, qGreen(pal[i]) / 2, qBlue(pal[i]) / 2);
    }

    QImage img(w, h, nPlanes == 32 ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    if (img.isNull())
        return img;
    img.fill(Qt::black);
    const uchar *src = (const uchar *)f.body.constData();
    const uchar *end = src + f.body.size();

    if (f.pbm) {   // chunky: one byte per pixel, rows padded to even length
        const int rowBytes = w + (w & 1);
        QByteArray row(rowBytes, 0);
        for (int y = 0; y < h; y++) {
            uchar *r = (uchar *)row.data();
            if (f.compression == 1) {
                if (!unpackRow(src, end, r, rowBytes)) break;
            } else {
                if (src + rowBytes > end) break;
                memcpy(r, src, rowBytes); src += rowBytes;
            }
            QRgb *out = (QRgb *)img.scanLine(y);
            for (int x = 0; x < w; x++)
                out[x] = r[x] < pal.size() ? pal[r[x]] : qRgb(r[x], r[x], r[x]);
        }
        return img;
    }

    const int rowBytes = ((w + 15) >> 4) << 1;
    const int bodyPlanes = nPlanes + (f.masking == 1 ? 1 : 0);
    QByteArray rowBuf(rowBytes * bodyPlanes, 0);
    for (int y = 0; y < h; y++) {
        uchar *row = (uchar *)rowBuf.data();
        bool ok = true;
        for (int p = 0; p < bodyPlanes && ok; p++) {
            if (f.compression == 1)
                ok = unpackRow(src, end, row + p * rowBytes, rowBytes);
            else if ((ok = (src + rowBytes <= end))) {
                memcpy(row + p * rowBytes, src, rowBytes);
                src += rowBytes;
            }
        }
        if (!ok)
            break;   // keep what was decoded
        QRgb *out = (QRgb *)img.scanLine(y);
        QRgb hamColor = pal.isEmpty() ? qRgb(0, 0, 0) : pal[0];
        for (int x = 0; x < w; x++) {
            const int byte = x >> 3, bit = 7 - (x & 7);
            quint32 v = 0;
            for (int p = 0; p < nPlanes; p++)
                v |= quint32((row[p * rowBytes + byte] >> bit) & 1) << p;
            if (nPlanes == 24) {
                out[x] = qRgb(v & 0xff, (v >> 8) & 0xff, (v >> 16) & 0xff);
            } else if (nPlanes == 32) {
                out[x] = qRgba(v & 0xff, (v >> 8) & 0xff, (v >> 16) & 0xff, (v >> 24) & 0xff);
            } else if (ham) {
                const int dataBits = nPlanes - 2;
                const quint32 ctl = v >> dataBits, val = v & ((1u << dataBits) - 1);
                const int c8 = dataBits == 4 ? int(val * 17) : int((val << 2) | (val >> 4));
                if (ctl == 0)
                    hamColor = int(val) < pal.size() ? pal[int(val)] : qRgb(0, 0, 0);
                else if (ctl == 1)
                    hamColor = qRgb(qRed(hamColor), qGreen(hamColor), c8);
                else if (ctl == 2)
                    hamColor = qRgb(c8, qGreen(hamColor), qBlue(hamColor));
                else
                    hamColor = qRgb(qRed(hamColor), c8, qBlue(hamColor));
                out[x] = hamColor;
            } else if (int(v) < pal.size()) {
                out[x] = pal[int(v)];
            } else {
                const int g = int(v * 255 / ((1u << nPlanes) - 1));
                out[x] = qRgb(g, g, g);
            }
        }
    }
    return img;
}

bool iffSignature(const QByteArray &h)
{
    return h.size() >= 12 && h.startsWith("FORM") && (h.mid(8, 4) == "ILBM" || h.mid(8, 4) == "PBM ");
}

class EpmIffHandler : public QImageIOHandler
{
public:
    bool canRead() const override
    {
        if (device() && !dtTest() && iffSignature(device()->peek(12))) {
            setFormat("iff");
            return true;
        }
        return false;
    }
    bool read(QImage *out) override
    {
        IffInfo info;
        if (!parseIff(device()->readAll(), &info, true))
            return false;
        *out = decodeIff(info);
        return !out->isNull();
    }
    bool supportsOption(ImageOption o) const override { return o == Size; }
    QVariant option(ImageOption o) const override
    {
        if (o == Size && device()) {
            IffInfo info;
            if (parseIff(device()->peek(4096), &info, false))
                return QSize(info.w, info.h);
        }
        return QVariant();
    }
};

// ---- datatypes -------------------------------------------------------------------------------

QString deviceFileName(QIODevice *dev)
{
    if (QFile *f = qobject_cast<QFile *>(dev))
        return f->fileName();
    if (dev)   // EPM: EpmDosFile (amiga/epmdosfile.h)
        return dev->property("epmFileName").toString();
    return QString();
}

QByteArray amigaName(const QString &qtPath)
{
    QString p = QFileInfo(qtPath).absoluteFilePath();
    if (p.startsWith(QLatin1Char('/'))) {
        const int slash = p.indexOf(QLatin1Char('/'), 1);
        p = slash < 0 ? QString(p.mid(1) + QLatin1Char(':'))
                      : QString(p.mid(1, slash - 1) + QLatin1Char(':') + p.mid(slash + 1));
    }
    return p.toLocal8Bit();
}

// Formats Qt or the plugins above read themselves: never hand these to datatypes
bool knownSignature(const QByteArray &h)
{
    const uchar *b = (const uchar *)h.constData();
    if (h.size() < 12) return true;
    if (b[0] == 0xff && b[1] == 0xd8) return true;                   // JPEG
    if (h.startsWith("\x89PNG")) return true;
    if (h.startsWith("GIF8")) return true;
    if (h.startsWith("BM")) return true;
    if (h.startsWith("II*") || h.startsWith("MM\0*")) return true;   // TIFF
    if (h.startsWith("RIFF") && h.mid(8, 4) == "WEBP") return true;
    if (h.mid(4, 4) == "ftyp") return true;                          // HEIC/AVIF/MP4
    if (iffSignature(h)) return !dtTest();
    return false;
}

// True if datatypes.library recognises the file as a picture
bool isDatatypesPicture(const QString &file)
{
    if (file.isEmpty())
        return false;
    BPTR lock = IDOS->Lock(amigaName(file).constData(), SHARED_LOCK);
    if (!lock)
        return false;
    bool pic = false;
    if (struct DataType *dt = IDataTypes->ObtainDataTypeA(DTST_FILE, (APTR)lock, nullptr)) {
        pic = dt->dtn_Header->dth_GroupID == GID_PICTURE;
        IDataTypes->ReleaseDataType(dt);
    }
    IDOS->UnLock(lock);
    return pic;
}

class EpmDatatypesHandler : public QImageIOHandler
{
public:
    bool canRead() const override
    {
        if (!device() || knownSignature(device()->peek(16)))
            return false;
        if (isDatatypesPicture(deviceFileName(device()))) {
            setFormat("amigadt");
            return true;
        }
        return false;
    }
    bool read(QImage *out) override
    {
        const QByteArray name = amigaName(deviceFileName(device()));
        Object *o = IDataTypes->NewDTObject((CONST_STRPTR)name.constData(),
                                            DTA_GroupID, GID_PICTURE,
                                            PDTA_DestMode, PMODE_V43,
                                            PDTA_Remap, FALSE,
                                            TAG_END);
        if (!o)
            return false;
        struct BitMapHeader *bmh = nullptr;
        IDataTypes->GetDTAttrs(o, PDTA_BitMapHeader, &bmh, TAG_END);
        bool ok = false;
        if (bmh && bmh->bmh_Width && bmh->bmh_Height) {
            QImage img(bmh->bmh_Width, bmh->bmh_Height, QImage::Format_ARGB32);
            if (!img.isNull()) {
                // ARGB, big-endian bytes = Qt's ARGB32 on this CPU
                struct pdtBlitPixelArray msg = { PDTM_READPIXELARRAY, img.bits(), PBPAFMT_ARGB,
                                                 ULONG(img.bytesPerLine()), 0, 0,
                                                 ULONG(img.width()), ULONG(img.height()) };
                if (IIntuition->IDoMethodA(o, (Msg)&msg)) {
                    // most picture datatypes leave alpha at 0 when there is none
                    bool anyAlpha = false;
                    for (int y = 0; y < img.height() && !anyAlpha; y++) {
                        const QRgb *l = (const QRgb *)img.constScanLine(y);
                        for (int x = 0; x < img.width(); x++)
                            if (qAlpha(l[x])) { anyAlpha = true; break; }
                    }
                    *out = anyAlpha ? img : img.convertToFormat(QImage::Format_RGB32);
                    ok = true;
                }
            }
        }
        IDataTypes->DisposeDTObject(o);
        return ok;
    }
};

} // namespace

class EpmIffPlugin : public QImageIOPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QImageIOHandlerFactoryInterface" FILE "iff.json")
public:
    Capabilities capabilities(QIODevice *device, const QByteArray &format) const override
    {
        if (format == "iff" || format == "ilbm" || format == "lbm")
            return CanRead;
        if (!format.isEmpty() || !device || !device->isOpen())
            return {};
        return !dtTest() && iffSignature(device->peek(12)) ? CanRead : Capabilities();
    }
    QImageIOHandler *create(QIODevice *device, const QByteArray &format) const override
    {
        auto *h = new EpmIffHandler;
        h->setDevice(device);
        h->setFormat(format.isEmpty() ? QByteArray("iff") : format);
        return h;
    }
};

class EpmDatatypesPlugin : public QImageIOPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QImageIOHandlerFactoryInterface" FILE "amigadt.json")
public:
    Capabilities capabilities(QIODevice *device, const QByteArray &format) const override
    {
        if (format == "amigadt")
            return CanRead;
        if (!format.isEmpty() || !device || !device->isOpen())
            return {};
        if (knownSignature(device->peek(16)))
            return {};
        return isDatatypesPicture(deviceFileName(device)) ? CanRead : Capabilities();
    }
    QImageIOHandler *create(QIODevice *device, const QByteArray &format) const override
    {
        auto *h = new EpmDatatypesHandler;
        h->setDevice(device);
        h->setFormat(format.isEmpty() ? QByteArray("amigadt") : format);
        return h;
    }
};

#include "epm_amigaplugin.moc"
