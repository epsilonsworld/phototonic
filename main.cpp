/*
 *  Copyright (C) 2013-2015 Ofer Kashayov <oferkv@live.com>
 *  This file is part of Phototonic Image Viewer.
 *
 *  Phototonic is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  Phototonic is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with Phototonic.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "Phototonic.h"
#include <QApplication>
#ifdef __amigaos4__
#include <unistd.h>   // clib4: enableUnixPaths()
#include <proto/dos.h>
#include <QFontDatabase>
#include <QFont>
#include <QProxyStyle>
#include <QStyleOption>
// Selected icons are normally tinted with the highlight colour, which makes a selected
// photo thumbnail look discoloured. Keep the photo's own colours; the view still
// draws its selection highlight around/behind it.
class NoIconTintStyle : public QProxyStyle {
public:
    QPixmap generatedIconPixmap(QIcon::Mode mode, const QPixmap &pixmap, const QStyleOption *opt) const override {
        if (mode == QIcon::Selected || mode == QIcon::Active)
            return pixmap;
        return QProxyStyle::generatedIconPixmap(mode, pixmap, opt);
    }
};
#endif
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileSystemWatcher>
#include <QLibraryInfo>
#include <QTranslator>

#include <signal.h>


static QString singletonPath = QDir::tempPath() + QDir::separator() + ".singleton.Phototonic.";

#ifndef Q_OS_WIN
static void sighandler(int signum) {
    switch(signum) {
        case SIGABRT:
        case SIGINT:
        case SIGSEGV:
        case SIGTERM:
            QFile::remove(singletonPath);
            break;
        default:
            break;
    }
    raise(signum);
}
#endif

#ifdef __amigaos4__
// AmigaOS 4: ask for a large stack (Qt needs it) and give the program a version string
static const char __attribute__((used)) amiga_stack_cookie[] = "$STACK:2000000";
static const char __attribute__((used)) amiga_version[] = "$VER: Phototonic 3.3 AmigaOS4 port (13.12.2026) EPM test build";
#endif

#ifdef __amigaos4__
#include <QPluginLoader>
#include <QJsonObject>
#include <qpa/qplatformintegrationplugin.h>
#include <cstdio>
// EPM diagnostic: set EPM_DIAG=1 to print how the static Qt platform plugin is found,
// EPM_DIAG=2 to also try creating it. Remove once the A1222 start-up problem is solved.
static void epmDiag()
{
    const QByteArray level = qgetenv("EPM_DIAG");
    if (level.isEmpty()) return;
    const QList<QStaticPlugin> plugins = QPluginLoader::staticPlugins();
    fprintf(stderr, "EPM_DIAG: %d static plugins\n", (int)plugins.size());
    for (const QStaticPlugin &p : plugins) {
        const QJsonObject md = p.metaData();
        const QByteArray iid = md.value(QLatin1String("IID")).toString().toLatin1();
        const QByteArray cls = md.value(QLatin1String("className")).toString().toLatin1();
        fprintf(stderr, "EPM_DIAG: plugin %s (%s)\n", cls.constData(), iid.constData());
        if (!iid.contains("QPlatformIntegrationFactoryInterface")) continue;
        QObject *o = p.instance();
        fprintf(stderr, "EPM_DIAG:   instance=%p class=%s\n", (void *)o,
                o ? o->metaObject()->className() : "(null)");
        QPlatformIntegrationPlugin *f = qobject_cast<QPlatformIntegrationPlugin *>(o);
        fprintf(stderr, "EPM_DIAG:   qobject_cast=%p\n", (void *)f);
        if (f && level == "2") {
            QPlatformIntegration *pi = f->create(QStringLiteral("amiga"), QStringList());
            fprintf(stderr, "EPM_DIAG:   create(amiga)=%p\n", (void *)pi);
        }
    }
    fprintf(stderr, "EPM_DIAG: done, starting QApplication\n");
}
#endif

#ifdef __amigaos4__
#include "amiga/epmpath.h"
#include "amiga/epmsystem.h"
#include <QtPlugin>
Q_IMPORT_PLUGIN(QTiffPlugin)
Q_IMPORT_PLUGIN(QWebpPlugin)
Q_IMPORT_PLUGIN(EpmHeifPlugin)
Q_IMPORT_PLUGIN(EpmIffPlugin)
Q_IMPORT_PLUGIN(EpmDatatypesPlugin)
#include <proto/dos.h>
#include <cstdlib>
static bool s_epmMadeQtAssign = false;
static void epmRemoveQtAssign()
{
    if (s_epmMadeQtAssign)
        IDOS->AssignLock("qt6-amiga", ZERO);
}
static void epmEnsureQtAssign()
{
    struct DosList *dl = IDOS->LockDosList(LDF_ASSIGNS | LDF_VOLUMES | LDF_DEVICES | LDF_READ);
    const bool exists = IDOS->FindDosEntry(dl, "qt6-amiga", LDF_ASSIGNS | LDF_VOLUMES | LDF_DEVICES) != nullptr;
    IDOS->UnLockDosList(LDF_ASSIGNS | LDF_VOLUMES | LDF_DEVICES | LDF_READ);
    if (exists)
        return;
    BPTR dir = IDOS->Lock("PROGDIR:", SHARED_LOCK);
    if (!dir)
        return;
    if (IDOS->AssignLock("qt6-amiga", dir)) {   // the assign now owns the lock
        s_epmMadeQtAssign = true;
        atexit(epmRemoveQtAssign);
    } else {
        IDOS->UnLock(dir);
    }
}
#endif

#ifdef __amigaos4__
// EPM: Phototonic and Qt print their diagnostics ("meek!", "Invalid file", metadata errors
// for a file that was just moved) to the Shell; keep them out of it unless EPM_DEBUG is set.
// Critical and fatal messages always show.
static QtMessageHandler s_epmPrevHandler = nullptr;
static bool s_epmDebug = false;
static void epmMessageHandler(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    if (!s_epmDebug && (type == QtDebugMsg || type == QtInfoMsg || type == QtWarningMsg))
        return;
    if (s_epmPrevHandler)
        s_epmPrevHandler(type, ctx, msg);
}
#endif

int main(int argc, char *argv[]) {
#ifdef __amigaos4__
    s_epmDebug = !qgetenv("EPM_DEBUG").isEmpty();
    s_epmPrevHandler = qInstallMessageHandler(epmMessageHandler);
    epmDiag();
    // The Qt port uses Unix-style paths ("/Volume/Dir"); without this clib4 treats "/" as
    // AmigaDOS "parent directory", so drives, folders and the font directory can't be opened.
    enableUnixPaths();
    // No "Please insert volume" requesters when Qt probes paths that don't exist;
    // the call simply fails instead (Phototonic shows its own error messages).
    if (qgetenv("EPM_NOPROCWIN").isEmpty())   // EPM_NOPROCWIN=1 keeps requesters (diagnostic)
        IDOS->SetProcWindow((APTR)-1);
    // EPM: give Qt real places for its cache and temporary files. Without a home: assign
    // the thumbnail cache ($HOME/.cache/thumbnails) could never be written, so every
    // folder visit decoded every photo again. Cache lives next to the program.
    if (qgetenv("XDG_CACHE_HOME").isEmpty())
        qputenv("XDG_CACHE_HOME", "/PROGDIR/Cache");
    if (qgetenv("TMPDIR").isEmpty())
        qputenv("TMPDIR", "/T");
    // singletonPath was worked out before main(), before Unix paths and TMPDIR were set
    // (it came out as "T:/.singleton...", the drawer above T:): work it out again now.
    singletonPath = QDir::tempPath() + QDir::separator() + ".singleton.Phototonic.";
#endif
#ifdef __amigaos4__
    // EPM: Qt looks for its files under its build prefix "/qt6-amiga" (qt6-amiga:). If that
    // assign doesn't exist, point it at the program's drawer for as long as we run, so users
    // no longer have to type "assign qt6-amiga: """ first. An existing assign is left alone.
    epmEnsureQtAssign();
#endif
    QApplication QApp(argc, argv);
#ifdef __amigaos4__
    QApplication::setStyle(new NoIconTintStyle);
    // AmigaOS: Qt finds no system TrueType fonts, so use the DejaVu fonts built into the program
    {
        int id = QFontDatabase::addApplicationFont(":/amigafonts/DejaVuSans.ttf");
        QFontDatabase::addApplicationFont(":/amigafonts/DejaVuSans-Bold.ttf");
        if (id >= 0) {
            const QStringList fams = QFontDatabase::applicationFontFamilies(id);
            if (!fams.isEmpty()) {
                QFont f(fams.first());
                f.setPointSize(10);
                QApplication::setFont(f);
            }
        }
    }
#endif
    QLocale locale = QLocale::system();
    QCoreApplication::setApplicationVersion(VERSION);

    QCommandLineParser parser;
    parser.setApplicationDescription(VERSION " image viewer.");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QCoreApplication::translate("main", "files or directory"),
                                 QCoreApplication::translate("main", "files or directory to open, \"-\" to read them from stdin."),
                                 QCoreApplication::translate("main", "[FILE...] | [DIRECTORY] | [-]"));

    QCommandLineOption langOption(QStringList() << "l" << "lang",
                                             QCoreApplication::translate("main", "start with a specific translation"),
                                             QCoreApplication::translate("main", "language"));
    parser.addOption(langOption);

    QCommandLineOption targetDirectoryOption(QStringList() << "o" << "output-directory",
            QCoreApplication::translate("main", "Copy all modified images into <directory>."),
            QCoreApplication::translate("main", "directory"));
    parser.addOption(targetDirectoryOption);

    QCommandLineOption singletonOption(QStringList() << "s" << "single",
            QCoreApplication::translate("main", "Run a single instance of Phototonic or open files in such already running."));
    parser.addOption(singletonOption);

    QCommandLineOption filterOption(QStringList() << "f" << "filter",
            QCoreApplication::translate("main", "Apply <filter> to the directory and print matches."),
            QCoreApplication::translate("main", "filter"));
    parser.addOption(filterOption);

    parser.process(QApp);

    Phototonic *futuretonic = nullptr;
    bool isSingleton = false;
    if (parser.isSet(singletonOption)) {
        QStringList singletons = QDir::temp().entryList(QStringList() << ".singleton.Phototonic.*", QDir::Files|QDir::Hidden|QDir::Writable);
#ifndef Q_OS_WIN
        for (QStringList::iterator it = singletons.begin(); it != singletons.end();) {
            bool ok;
            qint64 pid = it->section('.', -1).toLongLong(&ok, 10);
            if (!ok || kill(pid, 0)) {
                qWarning() << "removing stale" << *it;
                QFile::remove(QDir::tempPath() + QDir::separator() + *it);
                it = singletons.erase(it);
            } else {
                ++it;
            }
        }
#endif
        if (!singletons.isEmpty()) { // slave mode
            QFile singleton(QDir::tempPath() + QDir::separator() + singletons.first());
            if (singleton.open(QIODevice::WriteOnly | QIODevice::Text)) {
                QStringList args = parser.positionalArguments();
                singleton.write(args.size() ? args.at(0).toUtf8() : "activate");
                singleton.close();
                return 0;
            }
            return 1;
        }
        singletonPath += QString::number(QCoreApplication::applicationPid());
        QFile singleton(singletonPath);
        if (singleton.open(QIODevice::WriteOnly)) { // master mode
            singleton.close(); // created file
            isSingleton = true;
            QFileSystemWatcher *watcher = new QFileSystemWatcher(QStringList() << singletonPath, &QApp);
            QObject::connect(watcher, &QFileSystemWatcher::fileChanged, [=,&futuretonic]() {
                watcher->blockSignals(true);
                QFile singleton(singletonPath);
                QString newPath;
                if (singleton.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    newPath = QString::fromUtf8(singleton.readLine(4096));
                    singleton.close();
                }
                singleton.resize(0);
                if (newPath == "activate")
                    futuretonic->activateWindow();
                else if (!newPath.isEmpty())
                    futuretonic->setCurrentFileOrDirectory(newPath);
                watcher->blockSignals(false);
            });
#ifndef Q_OS_WIN
            struct sigaction sa;
            sa.sa_handler = sighandler;
            sigemptyset(&sa.sa_mask);
            sa.sa_flags = SA_RESTART|SA_RESETHAND;
            for (int signum : {SIGABRT,SIGINT,SIGSEGV,SIGTERM}) {
                if (sigaction(signum, &sa, NULL) == -1)
                    qDebug() << "no signal handling for" << signum;
            }
#endif
        } else {
            qDebug() << "MEH, cannot read or write singleton file";
        }
    }

    if (parser.isSet(langOption))
        locale = QLocale(parser.value(langOption));

    QTranslator qTranslator;
    if (qTranslator.load(locale, "qt", "_", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        QApp.installTranslator(&qTranslator);

    QTranslator qTranslatorPhototonic;
    if (qTranslatorPhototonic.load(locale, "phototonic", "_", QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        QApp.installTranslator(&qTranslatorPhototonic);
    } else if (qTranslatorPhototonic.load(locale, "phototonic", "_", ":/translations")) {
        QApp.installTranslator(&qTranslatorPhototonic);
    } else if (!locale.name().startsWith(QLatin1String("en")) && locale.name() != QLatin1String("C")) {   // EPM: English needs none
        qWarning("No translation module found for your locale.\nPlace a phototonic_%s.tm or phototonic_%s.tm module into %s",
                    qUtf8Printable(locale.bcp47Name()),
                    qUtf8Printable(locale.name()),
                    qUtf8Printable(QLibraryInfo::path(QLibraryInfo::TranslationsPath)));
    }

    Phototonic phototonic(parser.positionalArguments(), 0, parser.value(filterOption));
    futuretonic = &phototonic;
    if (parser.isSet(targetDirectoryOption))
        phototonic.setSaveDirectory(parser.value(targetDirectoryOption));
    phototonic.show();
#ifdef __amigaos4__
    if (EpmSystem::traceOn()) EpmSystem::trace("main: event loop starts");
#endif
    int result = QApp.exec();
#ifdef __amigaos4__
    if (EpmSystem::traceOn()) {
        EpmSystem::trace("main: event loop ended (%d), cleaning up", result);
        atexit([]() { EpmSystem::trace("exit: C library shutting down"); });
    }
#endif
    if (isSingleton)
        QFile::remove(singletonPath);
    return result;
}
