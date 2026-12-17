/*
 *  Copyright (C) 2013 Ofer Kashayov <oferkv@live.com>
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

#ifndef IMAGE_VIEWER_H
#define IMAGE_VIEWER_H

class CropRubberBand;
class QMovie;
class QThread;
#include <QAction>
#include <QMenu>
#include <QLabel>
#include <QWidget>
// EPM: one program for both drawing modes. The viewer is a plain widget; the picture is
// drawn on an inner canvas, which is an OpenGL widget when OpenGL can be used (and is
// switched on in the settings), otherwise a plain widget. Everything else is shared.
typedef QWidget ImageViewerBase;
#include <QPointer>
#include <QTransform>

class ImageViewer : public ImageViewerBase {
Q_OBJECT

public:
    ImageViewer(QWidget *parent);
    bool batchMode = false;
    QString fullImagePath;

    enum ZoomMode {
        ZoomOriginal = 0,
        ZoomToFit,
        ZoomToFill
    };
    enum Edit {
        Crop = 0,
        Blackout,
        Cartouche,
        Annotate
    };
    enum Rotate {
        Direct = 0, CW, CCW
    };

    void clearImage();
    void configureLetterbox();
    bool crossfade() const { return m_crossfade; }
    QSize currentImageSize() const;
    void edit();
    bool flip(Qt::Orientations o);
    Qt::Orientations flipping() const { return m_flip; }
    bool isNewImage();
    void keepTransformation(bool yesno);
    QRect lastCropGeometry() const { return m_isoCropRect; }
    void loadImage(QString imageFileName, const QImage &preview = QImage());
    void preload(QString imageFileName);
    void refresh();
    void resizeImage(QPoint focus = QPoint(-1, -1));
    void rotateTo(qreal r, Rotate direction);
    qreal rotation() const { return m_rotation; }
    void scaleImage(QSize newSize);
    void secureEdits();
    void setBackgroundColor();
    void setContextMenu(QMenu *);
    void setCrossfade(bool yesno);
    void setCursorHiding(bool hide);
    void setEditMode(Edit mode);
    void setFeedback(QString feedbackString, int timeLimited = 3000);
    void setInfo(QString infoString);
    void showFileName(bool yesno) { myFilenameLabel->setVisible(yesno); }
    void showGrid(bool show) { m_showGrid = show; viewUpdate(); }
    // EPM: true when the picture is drawn with OpenGL (decided once, at the first viewer)
    static bool usesOpenGL();
    void paintImage(QPaintDevice *device);
    void slideImage(QPoint delta);
    float zoom() const { return m_zoom; }
    ZoomMode zoomMode() const { return m_zoomMode; }
    void zoomTo(ZoomMode mode, QPoint focus = QPoint(-1,-1), int duration = 125);
    void zoomTo(float percent, QPoint focus = QPoint(-1,-1), int duration = 125);

    QPoint contextSpot();

signals:
    void gotFocus();
    void toolsUpdated();
    void imageEdited(bool);
    void imageSaved(const QString &imageFileName);
    void imageLoaded();

public slots:
    void applyCropAndRotation();
    void lockZoom(bool);
    void monitorCursorState();
    void saveImage();
    void discardChanges();   // EPM: undo unsaved rotation/flips/edits
    void saveImageAs();
    void copyImage();
    void pasteImage();
    void reload();

private slots:

    void unsetFeedback();
    void updateRubberBandFeedback(QRect geom);

protected:
    void contextMenuEvent(QContextMenuEvent *event);
    void focusInEvent(QFocusEvent *event);
    void mouseDoubleClickEvent(QMouseEvent *event);
    void mouseMoveEvent(QMouseEvent *event);
    void mousePressEvent(QMouseEvent *event);
    void mouseReleaseEvent(QMouseEvent *event);
    void paintEvent(QPaintEvent *event) override;
    void viewUpdate();
    void viewRepaint();
    QWidget *m_canvas = nullptr;
    void resizeEvent(QResizeEvent *event);
    bool event(QEvent *event) override;
    void makeCanvas(bool openGL);
    void scheduleOpenGL();
    void tryOpenGL(int generation);
    int m_glGeneration = 0;
    void showEvent(QShowEvent *event);
    QSize sizeHint() const override;

#ifdef __amigaos4__
    friend class Phototonic;   // EPM: self-test reads the viewer image
#endif
private:
    QMenu *myContextMenu;
    QLabel *myFilenameLabel;
    QImage origImage;
    QImage viewerImage;
    QImage m_preloadedImage;
    QImage m_currentImage;
    QImage m_prevImage;
    QString m_preloadedPath;
    QString m_preloadPath;
    QThread *m_preloadThread;
    bool m_loading;
    bool m_crossfade;
    QTimer *mouseMovementTimer;
    QPointer<QMovie> animation;
    bool newImage;
    bool cursorIsHidden;
    bool moveImageLocked;
    qreal initialRotation = 0;
    int mouseX;
    int mouseY;
    int layoutX;
    int layoutY;
    QLabel *feedbackLabel;
    QPoint cropOrigin;
    QPoint m_contextSpot;
    QTransform m_exifTransformation;
    QString m_permanentFeedback;
    QRect m_letterbox;
    CropRubberBand *cropRubberBand;
    QRect m_isoCropRect;
    ZoomMode m_zoomMode;
    float m_zoom;
    bool m_lockZoom;
    Edit m_editMode;
    bool m_edited;
    Qt::Orientations m_flip;

    void setMouseMoveData(bool lockMove, int lMouseX, int lMouseY);

    void centerImage(QSize imgSize);

    void colorize();
    void colorize(uchar*, int, int, int, const unsigned char(*)[256], const unsigned char(*)[256]); // thread helper
    void setImage(const QImage &i);
    QTransform transformation(const QImage &img, const QSize &sz, const QPoint &pos) const;
    QTransform transformation() const;
    const QPoint &imagePosition() const;
    const QSize &imageSize() const;
    void setImagePosition(const QPoint &p);
    void setFlip(Qt::Orientations o);

    qreal m_rotation = 0;
    QSize m_currentImageSize;
    QPoint m_currentImagePos;
    QSize m_prevImageSize;
    QPoint m_prevImagePos;
    float m_fadeout;
    bool m_showGrid;
    bool m_keepTransform;
};

#endif // IMAGE_VIEWER_H

