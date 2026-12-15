// EPM: AmigaDOS-style paths and volumes for display.
// Phototonic (Qt, clib4) works with Unix-style paths internally ("/Work/Photos"); the user sees
// and types AmigaDOS paths ("Work:Photos"). Assigns typed by the user (SYS:, RAM:, Photos:) are
// resolved to the volume through AmigaDOS.
#ifndef EPMPATH_H
#define EPMPATH_H

#include <QString>
#include <QFileSystemModel>
#include <QIcon>

namespace EpmPath {
    QString toAmiga(const QString &unixPath);           // "/Work/Photos" -> "Work:Photos"
    QString fromAmiga(const QString &text, bool resolve = true);   // "Work:Photos" -> "/Work/Photos"
    bool isVolume(const QString &unixPath);             // "/Work" (one level below the root)
    // Moves a file or drawer into the Trashcan drawer at the top of its own volume
    // (created if missing, with a trashcan icon if ENV:Sys/def_Trashcan.info exists).
    bool moveToTrash(const QString &unixPath);
    // A file name made safe for AmigaDOS: ':' (volume separator) becomes '.'
    // ("2024-05-06T07:08:09" -> "2024-05-06T07.08.09"), '/' becomes '-'.
    QString safeName(QString name);
}

// Shows volumes as "Name:" with a drive icon
class EpmFileSystemModel : public QFileSystemModel
{
public:
    explicit EpmFileSystemModel(QObject *parent = nullptr);
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

private:
    QIcon m_driveIcon;
};

#endif
