// EPM: AmigaDOS-style paths and volumes for display (see epmpath.h)

#include "epmpath.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <proto/exec.h>
#include <proto/wb.h>
#include <workbench/workbench.h>

#include <proto/dos.h>

QString EpmPath::toAmiga(const QString &unixPath)
{
    if (!unixPath.startsWith(QLatin1Char('/')) || unixPath == QLatin1String("/"))
        return unixPath;
    const int slash = unixPath.indexOf(QLatin1Char('/'), 1);
    if (slash < 0)
        return unixPath.mid(1) + QLatin1Char(':');
    QString rest = unixPath.mid(slash + 1);
    while (rest.endsWith(QLatin1Char('/')))
        rest.chop(1);
    return unixPath.mid(1, slash - 1) + QLatin1Char(':') + rest;
}

QString EpmPath::fromAmiga(const QString &input, bool resolve)
{
    QString text = input.trimmed();
    const int colon = text.indexOf(QLatin1Char(':'));
    if (colon <= 0 || text.startsWith(QLatin1Char('/')))
        return input;   // already a Unix-style path (or not a path at all)

    if (resolve) {
        // Let AmigaDOS resolve assigns and device names to the volume ("SYS:" -> "Workbench:")
        BPTR lock = IDOS->Lock(text.toLatin1().constData(), SHARED_LOCK);
        if (lock) {
            char buf[1024];
            if (IDOS->NameFromLock(lock, buf, sizeof(buf)))
                text = QString::fromLatin1(buf);
            IDOS->UnLock(lock);
        }
    }

    const int c = text.indexOf(QLatin1Char(':'));
    QString rest = text.mid(c + 1);
    while (rest.endsWith(QLatin1Char('/')))
        rest.chop(1);
    return QLatin1Char('/') + text.left(c) + (rest.isEmpty() ? QString() : QLatin1Char('/') + rest);
}

bool EpmPath::isVolume(const QString &unixPath)
{
    return unixPath.size() > 1 && unixPath.startsWith(QLatin1Char('/'))
           && unixPath.indexOf(QLatin1Char('/'), 1) < 0;
}

EpmFileSystemModel::EpmFileSystemModel(QObject *parent) : QFileSystemModel(parent)
{
    m_driveIcon = QIcon(QStringLiteral(":/images/drive.png"));
}

QVariant EpmFileSystemModel::data(const QModelIndex &index, int role) const
{
    if (index.isValid() && index.column() == 0 && (role == Qt::DisplayRole || role == Qt::DecorationRole)) {
        const QString path = filePath(index);
        if (EpmPath::isVolume(path)) {
            if (role == Qt::DisplayRole)
                return path.mid(1) + QLatin1Char(':');
            return m_driveIcon;
        }
    }
    return QFileSystemModel::data(index, role);
}

static void epmTellWorkbench(const QString &unixDir, const QString &name, LONG action)
{
    struct Library *wbBase = IExec->OpenLibrary("workbench.library", 44);
    if (!wbBase)
        return;
    struct WorkbenchIFace *iwb = (struct WorkbenchIFace *)IExec->GetInterface(wbBase, "main", 1, nullptr);
    if (iwb) {
        BPTR lock = IDOS->Lock(EpmPath::toAmiga(unixDir).toLatin1().constData(), SHARED_LOCK);
        if (lock) {
            iwb->UpdateWorkbench(name.toLatin1().constData(), lock, action);
            IDOS->UnLock(lock);
        }
        IExec->DropInterface((struct Interface *)iwb);
    }
    IExec->CloseLibrary(wbBase);
}

bool EpmPath::moveToTrash(const QString &unixPath)
{
    const QFileInfo src(unixPath);
    if (!src.exists() || !unixPath.startsWith(QLatin1Char('/')))
        return false;
    const int slash = unixPath.indexOf(QLatin1Char('/'), 1);
    if (slash < 0)
        return false;                                  // a whole volume can't go to the Trashcan
    const QString volume = unixPath.left(slash);       // "/Work"
    const QString trash = volume + QStringLiteral("/Trashcan");
    if (src.absoluteFilePath().startsWith(trash + QLatin1Char('/')) || src.absoluteFilePath() == trash)
        return false;                                  // already in it

    if (!QFileInfo(trash).isDir()) {
        if (!QDir().mkdir(trash))
            return false;
        QFile::copy(QStringLiteral("/ENV/Sys/def_Trashcan.info"), trash + QStringLiteral(".info"));
        epmTellWorkbench(volume, QStringLiteral("Trashcan"), UPDATEWB_ObjectAdded);
    }

    QString name = src.fileName();
    QString dest = trash + QLatin1Char('/') + name;
    for (int n = 1; QFileInfo::exists(dest) && n < 10000; n++) {
        name = src.fileName() + QStringLiteral(".%1").arg(n);
        dest = trash + QLatin1Char('/') + name;
    }
    // Same volume, so this is a rename (no copying); the icon goes with it if there is one
    if (!QFile::rename(src.absoluteFilePath(), dest))
        return false;
    const QString info = src.absoluteFilePath() + QStringLiteral(".info");
    if (QFileInfo::exists(info))
        QFile::rename(info, dest + QStringLiteral(".info"));
    epmTellWorkbench(src.absolutePath(), src.fileName(), UPDATEWB_ObjectRemoved);
    epmTellWorkbench(trash, name, UPDATEWB_ObjectAdded);
    return true;
}

QString EpmPath::safeName(QString name)
{
    name.replace(QLatin1Char(':'), QLatin1Char('.'));
    name.replace(QLatin1Char('/'), QLatin1Char('-'));
    return name;
}
