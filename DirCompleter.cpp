/*
 *  Copyright (C) 2015 Thomas Lübking <thomas.luebking@gmail.com>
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

#include <QFileSystemModel>
#include "DirCompleter.h"
#ifdef __amigaos4__
#include "amiga/epmpath.h"
#endif

DirCompleter::DirCompleter(QObject *parent, QFileSystemModel *model) : QCompleter(parent)
{
    setModel(model);
}

QString DirCompleter::pathFromIndex(const QModelIndex &index) const
{
#ifdef __amigaos4__
    const QString p = EpmPath::toAmiga(QCompleter::pathFromIndex(index));
    return p.endsWith(':') ? p : p + "/";
#else
    return QCompleter::pathFromIndex(index) + "/";
#endif
}

QStringList DirCompleter::splitPath(const QString &path) const
{
    if (path.startsWith("~")) {
        return QCompleter::splitPath(QString(path).replace(0, 1, QDir::homePath()));
    }
#ifdef __amigaos4__
    if (path.contains(':'))
        return QCompleter::splitPath(EpmPath::fromAmiga(path, false) + (path.endsWith('/') || path.endsWith(':') ? "/" : ""));
#endif
    return QCompleter::splitPath(path);
}
