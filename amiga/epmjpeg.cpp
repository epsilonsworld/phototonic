// EPM: lossless JPEG rotation and flipping (see epmjpeg.h)

#include "epmjpeg.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QSaveFile>

#include <csetjmp>
#include <cstdio>
#include <cstdlib>

#include <exiv2/exiv2.hpp>

extern "C" {
#include "jpeglib.h"
#include "transupp.h"
}

namespace {

struct ErrorMgr {
    jpeg_error_mgr pub;
    jmp_buf jump;
    char message[JMSG_LENGTH_MAX];
};

void errorExit(j_common_ptr cinfo)
{
    ErrorMgr *err = reinterpret_cast<ErrorMgr *>(cinfo->err);
    (*cinfo->err->format_message)(cinfo, err->message);
    longjmp(err->jump, 1);
}

void outputMessage(j_common_ptr) { }   // warnings: stay quiet

int roundInt(qreal v) { return v > 0.5 ? 1 : (v < -0.5 ? -1 : 0); }

JXFORM_CODE codeFor(const QTransform &t, bool *ok)
{
    const int a = roundInt(t.m11()), b = roundInt(t.m12()), c = roundInt(t.m21()), d = roundInt(t.m22());
    *ok = true;
    if (a == 1 && b == 0 && c == 0 && d == 1)   return JXFORM_NONE;
    if (a == -1 && b == 0 && c == 0 && d == 1)  return JXFORM_FLIP_H;
    if (a == 1 && b == 0 && c == 0 && d == -1)  return JXFORM_FLIP_V;
    if (a == -1 && b == 0 && c == 0 && d == -1) return JXFORM_ROT_180;
    if (a == 0 && b == 1 && c == -1 && d == 0)  return JXFORM_ROT_90;     // clockwise
    if (a == 0 && b == -1 && c == 1 && d == 0)  return JXFORM_ROT_270;
    if (a == 0 && b == 1 && c == 1 && d == 0)   return JXFORM_TRANSPOSE;
    if (a == 0 && b == -1 && c == -1 && d == 0) return JXFORM_TRANSVERSE;
    *ok = false;
    return JXFORM_NONE;
}

bool swapsSides(JXFORM_CODE code)
{
    return code == JXFORM_ROT_90 || code == JXFORM_ROT_270 || code == JXFORM_TRANSPOSE || code == JXFORM_TRANSVERSE;
}

// Exif: orientation now "normal"; picture size and thumbnail turned the same way
void fixMetadata(const QString &path, const QTransform &t, bool swapped)
{
    try {
        auto image = Exiv2::ImageFactory::open(path.toStdString());
        image->readMetadata();
        Exiv2::ExifData &exif = image->exifData();
        Exiv2::XmpData &xmp = image->xmpData();
        bool changed = false;

        Exiv2::ExifKey orientKey("Exif.Image.Orientation");
        if (exif.findKey(orientKey) != exif.end()) {
            exif["Exif.Image.Orientation"] = uint16_t(1);
            changed = true;
        }
        if (xmp.findKey(Exiv2::XmpKey("Xmp.tiff.Orientation")) != xmp.end()) {
            xmp["Xmp.tiff.Orientation"] = "1";
            changed = true;
        }
        if (swapped) {
            auto x = exif.findKey(Exiv2::ExifKey("Exif.Photo.PixelXDimension"));
            auto y = exif.findKey(Exiv2::ExifKey("Exif.Photo.PixelYDimension"));
            if (x != exif.end() && y != exif.end()) {
                const uint32_t w = uint32_t(x->toInt64()), h = uint32_t(y->toInt64());
                exif["Exif.Photo.PixelXDimension"] = h;
                exif["Exif.Photo.PixelYDimension"] = w;
                changed = true;
            }
        }

        Exiv2::ExifThumb thumb(exif);
        Exiv2::DataBuf old = thumb.copy();
        if (old.size() > 0) {
            QImage img;
            if (img.loadFromData(old.c_data(), int(old.size()), "JPEG")) {
                img = img.transformed(t);
                QByteArray ba;
                QBuffer buf(&ba);
                buf.open(QIODevice::WriteOnly);
                if (img.save(&buf, "JPEG", 85)) {
                    thumb.setJpegThumbnail(reinterpret_cast<const Exiv2::byte *>(ba.constData()), size_t(ba.size()));
                    changed = true;
                }
            }
        }

        if (changed)
            image->writeMetadata();
    } catch (...) {
        // pictures without (readable) metadata are fine as they are
    }
}

} // namespace

bool EpmJpeg::isRightAngle(const QTransform &t)
{
    bool ok;
    codeFor(t, &ok);
    return ok;
}

bool EpmJpeg::transformFile(const QString &src, const QString &dst, const QTransform &t, QString *why)
{
    bool ok;
    const JXFORM_CODE code = codeFor(t, &ok);
    if (!ok) {
        if (why) *why = QStringLiteral("not a right-angle rotation");
        return false;
    }

    QFile in(src);
    if (!in.open(QIODevice::ReadOnly)) {
        if (why) *why = in.errorString();
        return false;
    }
    const QByteArray data = in.readAll();
    in.close();

    jpeg_decompress_struct srcinfo;
    jpeg_compress_struct dstinfo;
    ErrorMgr srcerr, dsterr;
    srcinfo.err = jpeg_std_error(&srcerr.pub);
    srcerr.pub.error_exit = errorExit;
    srcerr.pub.output_message = outputMessage;
    dstinfo.err = jpeg_std_error(&dsterr.pub);
    dsterr.pub.error_exit = errorExit;
    dsterr.pub.output_message = outputMessage;

    unsigned char *outbuf = nullptr;
    unsigned long outsize = 0;

    jpeg_create_decompress(&srcinfo);
    jpeg_create_compress(&dstinfo);

    if (setjmp(srcerr.jump) || setjmp(dsterr.jump)) {
        if (why) *why = QString::fromLatin1(srcerr.message[0] ? srcerr.message : dsterr.message);
        jpeg_destroy_compress(&dstinfo);
        jpeg_destroy_decompress(&srcinfo);
        free(outbuf);
        return false;
    }
    srcerr.message[0] = dsterr.message[0] = 0;

    jpeg_transform_info info = {};
    info.transform = code;
    info.perfect = TRUE;        // refuse rather than leave unturned blocks at the edges
    info.trim = FALSE;
    info.force_grayscale = FALSE;
    info.crop = FALSE;

    jpeg_mem_src(&srcinfo, reinterpret_cast<const unsigned char *>(data.constData()), (unsigned long)data.size());
    jcopy_markers_setup(&srcinfo, JCOPYOPT_ALL);
    jpeg_read_header(&srcinfo, TRUE);

    if (!jtransform_request_workspace(&srcinfo, &info)) {
        if (why) *why = QStringLiteral("picture size is not a multiple of the JPEG block size");
        jpeg_destroy_compress(&dstinfo);
        jpeg_destroy_decompress(&srcinfo);
        return false;
    }

    jvirt_barray_ptr *srcCoef = jpeg_read_coefficients(&srcinfo);
    jpeg_copy_critical_parameters(&srcinfo, &dstinfo);
    jvirt_barray_ptr *dstCoef = jtransform_adjust_parameters(&srcinfo, &dstinfo, srcCoef, &info);

    jpeg_mem_dest(&dstinfo, &outbuf, &outsize);
    jpeg_write_coefficients(&dstinfo, dstCoef);
    jcopy_markers_execute(&srcinfo, &dstinfo, JCOPYOPT_ALL);
    jtransform_execute_transformation(&srcinfo, &dstinfo, srcCoef, &info);

    jpeg_finish_compress(&dstinfo);
    jpeg_destroy_compress(&dstinfo);
    (void)jpeg_finish_decompress(&srcinfo);
    jpeg_destroy_decompress(&srcinfo);

    // Write to a new file first; the original is only replaced when that worked.
    const QString tmp = dst + QStringLiteral(".epmtmp");
    QFile out(tmp);
    bool written = out.open(QIODevice::WriteOnly) && out.write(reinterpret_cast<const char *>(outbuf), qint64(outsize)) == qint64(outsize);
    out.close();
    free(outbuf);
    if (!written) {
        if (why) *why = out.errorString();
        QFile::remove(tmp);
        return false;
    }

    fixMetadata(tmp, t, swapsSides(code));

    if (QFileInfo::exists(dst) && !QFile::remove(dst)) {
        if (why) *why = QStringLiteral("could not replace the original file");
        QFile::remove(tmp);
        return false;
    }
    if (!QFile::rename(tmp, dst)) {
        if (why) *why = QStringLiteral("could not rename the new file");
        return false;
    }
    return true;
}
