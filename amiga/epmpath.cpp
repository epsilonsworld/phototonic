// EPM: AmigaDOS-style paths and volumes for display (see epmpath.h)

#include "epmpath.h"

#include <QDir>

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
