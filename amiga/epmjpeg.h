// EPM: lossless JPEG rotation and flipping (jpegtran's method, libjpeg-turbo transupp)
#ifndef EPMJPEG_H
#define EPMJPEG_H

#include <QString>
#include <QTransform>

namespace EpmJpeg {
    // Applies t (a multiple of 90 degrees, optionally mirrored) to the JPEG src and writes dst
    // (dst may equal src; the file is only replaced once the new one is complete).
    // The image data are moved, not decoded and encoded again, so no quality is lost.
    // Exif orientation is set to "normal", the Exif picture size and thumbnail are updated.
    // Returns false (and writes nothing) when this can't be done without loss, e.g. when the
    // picture's width or height is not a multiple of the JPEG block size; *why says why.
    bool transformFile(const QString &src, const QString &dst, const QTransform &t, QString *why = nullptr);

    // true if t is one of the eight right-angle rotations/mirrorings
    bool isRightAngle(const QTransform &t);
}

#endif
