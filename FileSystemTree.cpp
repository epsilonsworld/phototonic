#include <QScrollBar>
#include <QTimer>
/*
 *  Copyright (C) 2013-2014 Ofer Kashayov <oferkv@live.com>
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

#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <cstdio>
#include <cstdlib>
#define EPMDBG(...) do{ if(getenv("EPM_DRAGDBG")) { fprintf(stderr,__VA_ARGS__); fflush(stderr);} }while(0)
#include <QFileSystemModel>
#include <QMimeData>
#include "FileSystemTree.h"

FileSystemTree::FileSystemTree(QWidget *parent) : QTreeView(parent) {
    setAcceptDrops(true);
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::InternalMove);

    setHeaderHidden(true);

    connect(this, SIGNAL(expanded(const QModelIndex &)), this, SLOT(resizeTreeColumn(const QModelIndex &)));
    connect(this, SIGNAL(collapsed(const QModelIndex &)), this, SLOT(resizeTreeColumn(const QModelIndex &)));
}

QModelIndex FileSystemTree::getCurrentIndex() {
    return selectedIndexes().first();
}

void FileSystemTree::setModel(QAbstractItemModel *m) {
    if (model())
        disconnect(model());
    QTreeView::setModel(m);
#ifdef __amigaos4__
    // EPM: drawers load slowly on AmigaOS; when one finishes loading, the tree used to jump back
    // to the current folder even if the user had meanwhile scrolled to another drive. Only bring
    // the current folder back into view if it was already visible (keeps it in place after sorting).
    connect(m, &QFileSystemModel::layoutAboutToBeChanged, this, [this]() {
        m_currentWasVisible = currentIndex().isValid() && viewport()->rect().intersects(visualRect(currentIndex()));
    });
    connect(m, &QFileSystemModel::layoutChanged, this, [this]() { if (m_currentWasVisible) scrollTo(currentIndex()); }, Qt::QueuedConnection);
#else
    connect(m, &QFileSystemModel::layoutChanged, this, [this]() { scrollTo(currentIndex()); }, Qt::QueuedConnection);
#endif
}

void FileSystemTree::resizeTreeColumn(const QModelIndex &index) {
    resizeColumnToContents(0);
    scrollTo(index);
}

void FileSystemTree::dragEnterEvent(QDragEnterEvent *event) {
    EPMDBG("tree dragEnter sel=%d\n", (int)selectionModel()->selectedRows().size());
    QModelIndexList selectedDirs = selectionModel()->selectedRows();
    if (selectedDirs.size() > 0) {
        dndOrigSelection = selectedDirs[0];
        event->acceptProposedAction();
    }
}

void FileSystemTree::dragMoveEvent(QDragMoveEvent *event) {
    setCurrentIndex(indexAt(event->position().toPoint()));
}

void FileSystemTree::dropEvent(QDropEvent *event) {
    EPMDBG("tree drop src=%p urls=%d\n", (void*)event->source(), (int)event->mimeData()->urls().size());
    if (event->source()) {
        QString fileSystemTreeStr = "FileSystemTree";
        bool dirOp = (event->source()->metaObject()->className() == fileSystemTreeStr);
        emit dropOp(event->modifiers(), dirOp, event->mimeData()->urls().at(0).toLocalFile());
        restoreOrigSelection();
    } else if (event->mimeData()->hasUrls()) {   // EPM: from another program (e.g. Workbench)
        event->acceptProposedAction();
        emit externalDrop(event->mimeData()->urls());
        restoreOrigSelection();
    }
}


// EPM: after a drop, select the folder being viewed again without scrolling the tree back to it
// (it used to jump away from the drawer the pictures were just dropped on).
void FileSystemTree::restoreOrigSelection() {
    const int v = verticalScrollBar()->value(), h = horizontalScrollBar()->value();
    const bool as = hasAutoScroll();
    setAutoScroll(false);
    setCurrentIndex(dndOrigSelection);
    setAutoScroll(as);
    verticalScrollBar()->setValue(v);
    horizontalScrollBar()->setValue(h);
    QTimer::singleShot(0, this, [this, v, h]() { verticalScrollBar()->setValue(v); horizontalScrollBar()->setValue(h); });
}
