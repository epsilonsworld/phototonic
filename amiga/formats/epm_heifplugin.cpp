// EPM: HEIC/HEIF reader for Qt (AmigaOS), using libheif + libde265.
// The picture is returned already turned the way it should be shown (libheif applies the
// file's irot/imir boxes), so Phototonic must not turn it again from the Exif orientation.
#include <QImageIOPlugin>
#include <QImageIOHandler>
#include <QImage>
#include <QIODevice>
#include <QVariant>
#include <QColorSpace>

#include <libheif/heif.h>

#include <QFile>
#include <cstdio>
static QString fileNameOf(QIODevice *d)
{
    QFile *f = qobject_cast<QFile *>(d);
    return f ? f->fileName() : QStringLiteral("(stream)");
}

static bool heifSignature(const QByteArray &h)
{
    // ISO BMFF: "ftyp" at offset 4, then a brand
    if (h.size() < 12 || h.mid(4, 4) != "ftyp")
        return false;
    const QByteArray brand = h.mid(8, 4);
    return brand == "heic" || brand == "heix" || brand == "hevc" || brand == "hevx" || brand == "heim"
        || brand == "heis" || brand == "mif1" || brand == "msf1";
}

class EpmHeifHandler : public QImageIOHandler
{
public:
    bool canRead() const override
    {
        if (device() && heifSignature(device()->peek(12))) {
            setFormat("heic");
            return true;
        }
        return false;
    }

    bool read(QImage *out) override
    {
        const QByteArray data = device()->readAll();
        if (data.isEmpty())
            return false;
        heif_context *ctx = heif_context_alloc();
        // EPM: no decoding threads - libheif starts them with std::thread (native AmigaOS processes
        // outside clib4), and freeing their memory when they ended crashed in clib4 on the X1000.
        heif_context_set_max_decoding_threads(ctx, 0);
        bool ok = false;
        heif_image_handle *handle = nullptr;
        heif_image *img = nullptr;
        heif_error err = heif_context_read_from_memory_without_copy(ctx, data.constData(), size_t(data.size()), nullptr);
        if (err.code == heif_error_Ok)
            err = heif_context_get_primary_image_handle(ctx, &handle);
        if (err.code != heif_error_Ok)
            fprintf(stderr, "EPM HEIC: cannot open %s: %s (%d/%d)\n", qPrintable(fileNameOf(device())), err.message, int(err.code), int(err.subcode));
        // EPM: for a thumbnail, decode the small preview picture stored in the file (iPhone
        // photos carry one) when it is at least as big as asked for: decoding the full
        // 12-megapixel photo for a thumbnail took several seconds per file.
        if (err.code == heif_error_Ok && m_scaled.isValid()) {
            heif_item_id ids[4];
            const int n = heif_image_handle_get_list_of_thumbnail_IDs(handle, ids, 4);
            for (int i = 0; i < n; ++i) {
                heif_image_handle *th = nullptr;
                if (heif_image_handle_get_thumbnail(handle, ids[i], &th).code != heif_error_Ok)
                    continue;
                int tw = heif_image_handle_get_width(th), tht = heif_image_handle_get_height(th);
                // the stored size is before rotation; compare both ways round
                const bool fits = (tw >= m_scaled.width() && tht >= m_scaled.height())
                               || (tht >= m_scaled.width() && tw >= m_scaled.height());
                if (fits) {
                    heif_image_handle_release(handle);
                    handle = th;
                    break;
                }
                heif_image_handle_release(th);
            }
        }
        if (err.code == heif_error_Ok) {
            const bool alpha = heif_image_handle_has_alpha_channel(handle);
            heif_decoding_options *opt = heif_decoding_options_alloc();
            err = heif_decode_image(handle, &img, heif_colorspace_RGB,
                                    alpha ? heif_chroma_interleaved_RGBA : heif_chroma_interleaved_RGB, opt);
            if (err.code != heif_error_Ok)
                fprintf(stderr, "EPM HEIC: cannot decode %s: %s (%d/%d)\n", qPrintable(fileNameOf(device())), err.message, int(err.code), int(err.subcode));
            if (err.code == heif_error_Ok) {
                const int w = heif_image_get_width(img, heif_channel_interleaved);
                const int h = heif_image_get_height(img, heif_channel_interleaved);
                int stride = 0;
                const uint8_t *src = heif_image_get_plane_readonly(img, heif_channel_interleaved, &stride);
                if (src && w > 0 && h > 0) {
                    // 32-bit pixels: Qt's scaling of 24-bit RGB is wrong on this big-endian port
                    // (thumbnails came out garbled)
                    QImage result(w, h, alpha ? QImage::Format_ARGB32 : QImage::Format_RGB32);
                    if (!result.isNull()) {
                        for (int y = 0; y < h; ++y) {
                            const uint8_t *s = src + qsizetype(y) * stride;
                            QRgb *d = reinterpret_cast<QRgb *>(result.scanLine(y));
                            if (alpha)
                                for (int x = 0; x < w; ++x, s += 4)
                                    d[x] = qRgba(s[0], s[1], s[2], s[3]);
                            else
                                for (int x = 0; x < w; ++x, s += 3)
                                    d[x] = qRgb(s[0], s[1], s[2]);
                        }
                        // colour profile, if the file has an ICC profile
                        const size_t iccSize = heif_image_handle_get_raw_color_profile_size(handle);
                        if (iccSize > 0) {
                            QByteArray icc(int(iccSize), Qt::Uninitialized);
                            if (heif_image_handle_get_raw_color_profile(handle, icc.data()).code == heif_error_Ok)
                                result.setColorSpace(QColorSpace::fromIccProfile(icc));
                        }
                        if (m_scaled.isValid() && result.size() != m_scaled)
                            result = result.scaled(m_scaled, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                        *out = result;
                        ok = true;
                    }
                }
                heif_image_release(img);
            }
            heif_decoding_options_free(opt);
            heif_image_handle_release(handle);
        }
        heif_context_free(ctx);
        return ok;
    }

    bool supportsOption(ImageOption option) const override
    {
        return option == Size || option == ImageTransformation || option == ScaledSize;
    }

    void setOption(ImageOption option, const QVariant &value) override
    {
        if (option == ScaledSize)
            m_scaled = value.toSize();
    }

    QVariant option(ImageOption option) const override
    {
        if (option == ImageTransformation)
            return int(QImageIOHandler::TransformationNone);   // already applied
        if (option == Size && device()) {
            const QByteArray data = device()->peek(device()->size() > 0 ? int(qMin<qint64>(device()->size(), 64 * 1024 * 1024)) : 0);
            QSize s;
            heif_context *ctx = heif_context_alloc();
            // EPM: no decoding threads - libheif starts them with std::thread (native AmigaOS processes
            // outside clib4), and freeing their memory when they ended crashed in clib4 on the X1000.
            heif_context_set_max_decoding_threads(ctx, 0);
            heif_image_handle *handle = nullptr;
            if (heif_context_read_from_memory_without_copy(ctx, data.constData(), size_t(data.size()), nullptr).code == heif_error_Ok
                && heif_context_get_primary_image_handle(ctx, &handle).code == heif_error_Ok) {
                s = QSize(heif_image_handle_get_width(handle), heif_image_handle_get_height(handle));
                heif_image_handle_release(handle);
            }
            heif_context_free(ctx);
            return s;
        }
        return QVariant();
    }

private:
    QSize m_scaled;
};

class EpmHeifPlugin : public QImageIOPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QImageIOHandlerFactoryInterface" FILE "heif.json")
public:
    Capabilities capabilities(QIODevice *device, const QByteArray &format) const override
    {
        if (format == "heic" || format == "heif")
            return CanRead;
        if (!format.isEmpty() || !device || !device->isOpen())
            return {};
        return heifSignature(device->peek(12)) ? CanRead : Capabilities();
    }
    QImageIOHandler *create(QIODevice *device, const QByteArray &format) const override
    {
        EpmHeifHandler *h = new EpmHeifHandler;
        h->setDevice(device);
        h->setFormat(format.isEmpty() ? QByteArray("heic") : format);
        return h;
    }
};

#include "epm_heifplugin.moc"
