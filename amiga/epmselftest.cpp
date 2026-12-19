// EPM: self-test of Phototonic's features on AmigaOS, on real code paths.
// Started with  setenv EPM_SELFTEST RAM:selftest.txt  and a drawer of test pictures as the
// first argument; writes PASS/FAIL/INFO lines to that file and to the Shell, then quits.
// Expected test drawer (made by tools/mkselftest.py):
//   red.png blue.png green.png dark.png bright.png gray.png photo.jpg (Exif, embedded thumb)
//   dupA.jpg dupB.jpg (identical) anim.gif (3 frames) pic.bmp pic.tif pic.webp sample.heic
//   ham.iff  Sub/sub.png
#ifdef __amigaos4__
#include <QDockWidget>
#include "Phototonic.h"
#include "ThumbsViewer.h"
#include "ImageViewer.h"
#include "MetadataCache.h"
#include "Settings.h"
#include "amiga/epmsystem.h"
#include "amiga/epmpath.h"
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMovie>
#include <QTextStream>
#include <QTimer>
#include <QTemporaryFile>
#include <cstdio>
#include <functional>
#include <memory>

namespace {
QFile *s_report = nullptr;
int s_pass = 0, s_fail = 0;

void out(const QString &line)
{
    fprintf(stdout, "%s\n", qPrintable(line));
    fflush(stdout);
    if (s_report) {
        s_report->write(line.toUtf8() + "\n");
        s_report->flush();
    }
}
void check(bool ok, const QString &name, const QString &detail = QString())
{
    ok ? ++s_pass : ++s_fail;
    out(QString(ok ? "PASS " : "FAIL ") + name + (detail.isEmpty() ? QString() : ": " + detail));
}
void wait(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}
bool waitIdle(ThumbsViewer *tv, int maxMs)
{
    QElapsedTimer t;
    t.start();
    wait(500);
    while (tv->isBusy() && t.elapsed() < maxMs)
        wait(250);
    wait(500);
    return !tv->isBusy();
}
QStringList visibleNames(ThumbsViewer *tv)
{
    QStringList l;
    for (int i = 0; i < tv->model()->rowCount(); ++i)
        if (!tv->isRowHidden(i))
            l << QFileInfo(tv->fullPathOf(i)).fileName();
    l.sort(Qt::CaseInsensitive);
    return l;
}
} // namespace

void Phototonic::epmSelfTest()
{
    const QString reportPath = EpmPath::fromAmiga(QString::fromLocal8Bit(qgetenv("EPM_SELFTEST")));
    QFile *report = new QFile(reportPath);
    if (report->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        s_report = report;
    else
        delete report;
    const QString dir = Settings::currentDirectory;
    out("EPM self-test of " + EpmPath::toAmiga(dir));
    QElapsedTimer total;
    total.start();

    // ---- 1. formats
    {
        const QStringList want = { "red.png", "photo.jpg", "anim.gif", "pic.bmp", "pic.tif", "pic.webp", "sample.heic", "ham.iff" };
        for (const QString &f : want) {
            const QString path = dir + "/" + f;
            QImageReader r(path);
            QElapsedTimer t; t.start();
            const QImage img = r.read();
            check(!img.isNull(), "read " + f, img.isNull()
                  ? r.errorString()
                  : QString("%1x%2 format %3, %4 ms").arg(img.width()).arg(img.height()).arg(QString::fromLatin1(r.format())).arg(t.elapsed()));
        }
        QImageReader gif(dir + "/anim.gif");
        const int frames = gif.imageCount();
        QStringList colours;
        for (int i = 0; i < 3; ++i) {
            const QImage f = gif.read();
            const QRgb c = f.isNull() ? 0 : f.pixel(f.width() / 2, f.height() / 2);
            colours << (f.isNull() ? QString("none") : QString("%1,%2,%3").arg(qRed(c)).arg(qGreen(c)).arg(qBlue(c)));
        }
        const bool rgb = colours.value(0).startsWith("255,0,") && colours.value(1).startsWith("0,255,") && colours.value(2).endsWith(",255");
        check(frames == 3 && rgb, "animated GIF frames", QString("%1 frames: %2").arg(frames).arg(colours.join(" / ")));
        QMovie movie(dir + "/anim.gif");
        check(movie.isValid() && movie.frameCount() == 3, "animated GIF as a movie", QString("%1 frames").arg(movie.frameCount()));
    }

    // ---- Qt paths in Phototonic's Unix-path mode (Qt changes from the LibreOffice probe)
    {
        QStringList drives;
        bool unixForm = true;
        for (const QFileInfo &d : QDir::drives()) {
            drives << d.filePath();
            if (!d.filePath().startsWith('/') || d.filePath().contains(':'))
                unixForm = false;
        }
        check(unixForm && drives.size() >= 2, "drive list in Unix form", drives.mid(0, 4).join(", "));
        const QString home = QDir::homePath(), temp = QDir::tempPath();
        check(home.startsWith('/') && QDir(home).exists() && temp.startsWith('/') && QDir(temp).exists(),
              "home and temp folders", home + " , " + temp);
        QTemporaryFile tf;
        const bool made = tf.open() && tf.write("x", 1) == 1;
        check(made && tf.fileName().startsWith(temp), "temporary file in the temp folder", tf.fileName());
        check(QFileInfo("RAM:x").isAbsolute() && QFileInfo("/RAM/x").isAbsolute() && !QFileInfo("x/y").isAbsolute(),
              "Amiga and Unix paths are absolute", "");
    }

    // ---- dates (Qt on AmigaOS)
    {
        const QDateTime p = QDateTime::fromString("2024:05:06 07:08:09", "yyyy:MM:dd hh:mm:ss");
        const qint64 secs = p.toSecsSinceEpoch();
        const QDateTime back = QDateTime::fromSecsSinceEpoch(secs);
        check(p.isValid() && p.time() == QTime(7, 8, 9), "date parse keeps the time", p.toString(Qt::ISODate));
        check(back == p, "date round trip through seconds", back.toString(Qt::ISODate) + QString(" (%1 s)").arg(secs));
        const QDateTime now = QDateTime::currentDateTime();
        out("INFO now " + now.toString(Qt::ISODate) + ", UTC offset " + QString::number(now.offsetFromUtc()) + " s");
    }

    // ---- 2. Exif read, embedded thumbnail, Exif write, IPTC tag
    {
        const QString photo = dir + "/photo.jpg";
        Metadata::DataTriple exif;
        Metadata::data(photo, &exif);
        const QString model = exif.value("Model").first;
        check(model.contains("EPMTestCam"), "Exif read (camera model)", model.isEmpty() ? QString("%1 Exif entries, no model").arg(exif.size()) : model);
        const qint64 dto = Metadata::dateTimeOriginal(photo);
        check(QDateTime::fromSecsSinceEpoch(dto) == QDateTime(QDate(2024, 5, 6), QTime(7, 8, 9)), "Exif read (date taken)", QDateTime::fromSecsSinceEpoch(dto).toString(Qt::ISODate));
        const QImage thumb = Metadata::thumbnail(photo);
        check(!thumb.isNull(), "embedded Exif thumbnail", thumb.isNull() ? QString("none") : QString("%1x%2").arg(thumb.width()).arg(thumb.height()));

        const QString work = dir + "/work.jpg";
        QFile::remove(work);
        check(QFile::copy(photo, work), "copy photo for writing");
        // like Image Info's "Save EXIF changes": the whole set, with one value edited
        Metadata::DataTriple cur;
        Metadata::data(work, &cur);
        Metadata::DataPair ex, iptc, xmp;
        for (auto it = cur.cbegin(); it != cur.cend(); ++it)
            ex.insert(it.key(), it.key() == "Model" ? QString("EPMTestCam2") : it.value().first);
        check(Metadata::setData(work, ex, iptc, xmp), "Exif write (setData)");
        Metadata::forget(work);
        Metadata::DataTriple back;
        Metadata::data(work, &back);
        const QString model2 = back.value("Model").first;
        check(model2 == "EPMTestCam2" && back.size() == cur.size(), "Exif write read back", QString("model '%1', %2 of %3 entries").arg(model2).arg(back.size()).arg(cur.size()));

        Metadata::cache(work);
        const bool added = Metadata::addTag(work, "epmtag");
        const bool written = Metadata::write(work);
        Metadata::forget(work);
        Metadata::cache(work);
        const bool hasTag = Metadata::tags(work).contains("epmtag");
        check(added && written && hasTag, "IPTC tag add/write/read back", QString("add %1 write %2 read %3").arg(added).arg(written).arg(hasTag));
        QImageReader wr(work);
        check(!wr.read().isNull(), "written JPEG still reads");
    }

    // ---- 3. custom action (Open With) and ! commands
    {
        QFile::remove("/RAM/epmst-action.txt");
        check(EpmSystem::runAsync("Echo >RAM:epmst-action.txt \"custom action ran\""), "custom action starts");
        QElapsedTimer t; t.start();
        while (!QFile::exists("/RAM/epmst-action.txt") && t.elapsed() < 10000)
            wait(200);
        check(QFile::exists("/RAM/epmst-action.txt"), "custom action ran (file written)");
        const QString find = Settings::bangs.value("find");
        QString cmd = find;
        cmd.replace("%s", EpmPath::toAmiga(dir));
        const QStringList found = EpmSystem::runCapture(cmd);
        check(found.size() >= 10, "!find command lists pictures", QString("%1 files, e.g. %2").arg(found.size()).arg(found.value(0)));
    }

    // ---- 4-6. folder loading, filters, sub-drawers, duplicates, viewer, rename.
    // Run as timed steps from the event loop (no nested event loops while thumbnails load:
    // the loader has its own, and waiting inside it hung).
    struct Step { std::function<void()> start; std::function<void()> finish; };
    auto steps = std::make_shared<QList<Step>>();
    auto topCount = std::make_shared<int>(0);
    auto before = std::make_shared<QImage>();

    steps->append({ [this, dir]() { goTo(dir); }, [this, topCount]() {
        *topCount = thumbsViewer->model()->rowCount();
        check(*topCount >= 15, "folder loads", QString("%1 pictures").arg(*topCount));
        struct F { const char *filter; const char *expect; };
        const F filters[] = { { "/red", "red.png" }, { "/blue", "blue.png" }, { "/green", "green.png" },
                              { "/dark", "dark.png" }, { "/bright", "bright.png" }, { "/gray", "gray.png" } };
        for (const F &f : filters) {
            QString error;
            const bool ok = thumbsViewer->setFilter(f.filter, &error);
            thumbsViewer->filterRows();
            const QStringList v = visibleNames(thumbsViewer);
            check(ok && v.contains(f.expect) && v.size() < *topCount, QString("colour filter \"%1\"").arg(f.filter), ok ? v.join(", ") : error.trimmed());
        }
        {
            QString error;
            const bool ok = thumbsViewer->setFilter("/!warm", &error);
            thumbsViewer->filterRows();
            const QStringList v = visibleNames(thumbsViewer);
            check(ok && !v.contains("red.png") && v.contains("blue.png"), "inverted colour filter \"/!warm\"",
                  QString("%1 shown, red.png %2").arg(v.size()).arg(v.contains("red.png") ? "shown" : "hidden"));
        }
        {
            QString error;
            const bool ok = thumbsViewer->setFilter("/:epmtag", &error);
            thumbsViewer->filterRows();
            const QStringList v = visibleNames(thumbsViewer);
            check(ok && v == QStringList{ "work.jpg" }, "tag filter \"/:epmtag\"", v.join(", "));
        }
        thumbsViewer->setFilter(QString());
        thumbsViewer->filterRows();
        for (const bool invert : { false, true }) {   // the Tags dock's filter
            thumbsViewer->setTagFilters({ "epmtag" }, {}, invert);
            thumbsViewer->filterRows();
            const QStringList v = visibleNames(thumbsViewer);
            check(invert ? (!v.contains("work.jpg") && v.contains("red.png")) : v == QStringList{ "work.jpg" },
                  invert ? "tag dock filter, inverted" : "tag dock filter", invert ? QString("%1 shown").arg(v.size()) : v.join(", "));
        }
        thumbsViewer->setTagFilters({}, {}, false);
        thumbsViewer->filterRows();
    } });
    steps->append({ [this]() { m_includeSubDirsAction->setChecked(true); setIncludeSubDirs(); }, [this, topCount]() {
        const QStringList v = visibleNames(thumbsViewer);
        check(v.contains("sub.png"), "include sub-drawers", QString("%1 pictures (top level %2)").arg(v.size()).arg(*topCount));
    } });
    steps->append({ [this]() { m_includeSubDirsAction->setChecked(false); setIncludeSubDirs(); }, []() {} });
    steps->append({ [this]() { m_findDupesAction->trigger(); }, [this]() {
        const QStringList v = visibleNames(thumbsViewer);
        check(m_findDupesAction->isChecked() && v.contains("dupA.jpg") && v.contains("dupB.jpg") && !v.contains("ham.iff") && !v.contains("sample.heic"),
              "find duplicates", v.join(", "));
    } });
    steps->append({ [this]() { m_findDupesAction->trigger(); }, []() {} });
    steps->append({ []() {}, [this]() {   // date taken is read on demand when sorting by it
        QAbstractItemModel *m = thumbsViewer->model();
        int unset = 0;
        for (int i = 0; i < m->rowCount(); ++i)
            if (!m->data(m->index(i, 0), ThumbsViewer::DateTimeOriginal).isValid())
                ++unset;
        thumbsViewer->scanForSort(ThumbsViewer::DateTimeOriginal);
        QString got;
        for (int i = 0; i < m->rowCount(); ++i)
            if (m->data(m->index(i, 0), ThumbsViewer::FileNameRole).toString().endsWith("/work.jpg"))
                got = QDateTime::fromSecsSinceEpoch(m->data(m->index(i, 0), ThumbsViewer::DateTimeOriginal).toLongLong()).toString(Qt::ISODate);
        check(unset > 0 && got == "2024-05-06T07:08:09", "date taken read when sorting by it",
              QString("%1 not read while listing; work.jpg %2").arg(unset).arg(got));
    } });
    steps->append({ [this, dir]() { imageViewer->loadImage(dir + "/gray.png"); }, [this, before]() {
        *before = imageViewer->viewerImage.copy();
        Settings::colorsActive = true;
        Settings::brightVal = 150;
        imageViewer->refresh();
    } });
    steps->append({ []() {}, [this, before]() {
        const QImage after = imageViewer->viewerImage;
        const QRgb b = before->isNull() ? 0 : before->pixel(before->width() / 2, before->height() / 2);
        const QRgb a = after.isNull() ? 0 : after.pixel(after.width() / 2, after.height() / 2);
        check(!before->isNull() && qGray(a) > qGray(b), "colour adjustment (brightness)", QString("grey %1 -> %2").arg(qGray(b)).arg(qGray(a)));
        Settings::brightVal = 100;
        Settings::colorsActive = false;
        imageViewer->refresh();
    } });
    steps->append({ []() {}, [dir]() {
        const QString d = EpmPath::safeName(QDateTime(QDate(2024, 5, 6), QTime(7, 8, 9)).toString(Qt::ISODate));
        check(!d.contains(':'), "rename %date has no colon", d);
        const QString from = dir + "/work.jpg", to = dir + "/photo_" + d + ".jpg";
        QFile::remove(to);
        check(QFile::rename(from, to) && QFile::exists(to), "rename to a %date name", QFileInfo(to).fileName());
    } });
    // the viewer moves into the Preview panel and back (on the A1222 with OpenGL this crashed
    // in ogles2.library in test 23)
    steps->append({ [this]() { imagePreviewDock->setVisible(true); }, [this]() {
        check(imagePreviewDock->isVisible() && imagePreviewDock->widget() == imageViewer,
              "picture moves into the Preview panel", imagePreviewDock->isVisible() ? "shown" : "not shown");
    } });
    steps->append({ [this]() { imagePreviewDock->setVisible(false); }, [this]() {
        check(!imagePreviewDock->isVisible(), "Preview panel closes again", "");
    } });

    // runner: start a step, wait until the thumbnails are idle for 2 s (at most 10 min), finish it
    auto index = std::make_shared<int>(-1);
    auto idleSince = std::make_shared<QElapsedTimer>();
    auto stepTime = std::make_shared<QElapsedTimer>();
    QTimer *poll = new QTimer(this);
    poll->setInterval(250);
    connect(poll, &QTimer::timeout, this, [=]() {
        if (*index >= 0) {
            if (thumbsViewer->isBusy()) {
                idleSince->invalidate();
                if (stepTime->elapsed() < 600000)
                    return;
                out(QString("INFO step %1 still loading after 10 minutes").arg(*index + 1));
            } else {
                if (!idleSince->isValid())
                    idleSince->start();
                if (idleSince->elapsed() < 2000)
                    return;
            }
            steps->at(*index).finish();
        }
        ++*index;
        if (*index >= steps->size()) {
            poll->stop();
            out(QString("%1 passed, %2 failed, %3 s").arg(s_pass).arg(s_fail).arg(total.elapsed() / 1000));
            if (s_report) { s_report->close(); delete s_report; s_report = nullptr; }
            QTimer::singleShot(0, qApp, &QApplication::quit);
            return;
        }
        idleSince->invalidate();
        stepTime->start();
        steps->at(*index).start();
    });
    poll->start();
}
#endif
