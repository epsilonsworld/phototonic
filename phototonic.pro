#
#  Copyright (C) 2013-2018 Ofer Kashayov <oferkv@live.com>
#  This file is part of Phototonic Image Viewer.
#
#  Phototonic is free software: you can redistribute it and/or modify
#  it under the terms of the GNU General Public License as published by
#  the Free Software Foundation, either version 3 of the License, or
#  (at your option) any later version.
#
#  Phototonic is distributed in the hope that it will be useful,
#  but WITHOUT ANY WARRANTY; without even the implied warranty of
#  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#  GNU General Public License for more details.
#
#  You should have received a copy of the GNU General Public License
#  along with Phototonic.  If not, see <http://www.gnu.org/licenses/>.
#

TEMPLATE = app
TARGET = phototonic
INCLUDEPATH += .
INCLUDEPATH += /usr/local/include
win32-g++ {
MINGWEXIVPATH = $$PWD/mingw

LIBS += -L$$MINGWEXIVPATH/lib/ -lexiv2 -lexpat -lz

INCLUDEPATH += $$MINGWEXIVPATH/include
DEPENDPATH += $$MINGWEXIVPATH/include

PRE_TARGETDEPS += $$MINGWEXIVPATH/lib/libexiv2.a $$MINGWEXIVPATH/lib/libexpat.a $$MINGWEXIVPATH/lib/libz.a
}
else:amiga {
LIBS += -lexiv2 -lexpat -lz -lpthread
nogl { DEFINES += PHOTOTONIC_NO_GL }
}
else: LIBS += -L/usr/local/lib -lexiv2
QT += widgets openglwidgets
QMAKE_CXXFLAGS += $$(CXXFLAGS)
QMAKE_CFLAGS += $$(CFLAGS)
QMAKE_LFLAGS += $$(LDFLAGS)
CONFIG += c++11

# Let's get some basic optimization from the compiler, it's the safe ones by default
CONFIG += optimize

HEADERS += Phototonic.h ThumbsViewer.h ImageViewer.h CropRubberband.h SettingsDialog.h Settings.h InfoViewer.h \
			FileSystemTree.h Bookmarks.h DirCompleter.h Tags.h MetadataCache.h ShortcutsTable.h CopyMoveDialog.h \
			CopyMoveToDialog.h CropDialog.h ColorsDialog.h ResizeDialog.h ExternalAppsDialog.h \
			RenameDialog.h MessageBox.h GuideWidget.h SmartCrop.h

SOURCES += main.cpp Phototonic.cpp ThumbsViewer.cpp ImageViewer.cpp CropRubberband.cpp SettingsDialog.cpp \
			Settings.cpp InfoViewer.cpp FileSystemTree.cpp Bookmarks.cpp DirCompleter.cpp Tags.cpp \
			MetadataCache.cpp ShortcutsTable.cpp CopyMoveDialog.cpp CopyMoveToDialog.cpp CropDialog.cpp \
			ExternalAppsDialog.cpp ColorsDialog.cpp ResizeDialog.cpp RenameDialog.cpp \
            MessageBox.cpp GuideWidget.cpp IconProvider.cpp SmartCrop.cpp

RESOURCES += phototonic.qrc

target.path = /usr/bin/

icon.files = images/phototonic.png
icon.path = /usr/share/icons/hicolor/48x48/apps

icon16.files = images/icon16/phototonic.png
icon16.path = /usr/share/icons/hicolor/16x16/apps

iconPixmaps.files = images/icon16/phototonic.png
iconPixmaps.path = /usr/share/pixmaps

desktop.files = phototonic.desktop
desktop.path = /usr/share/applications

metainfo.files = phototonic.appdata.xml
metainfo.path = /usr/share/metainfo

translation.files = translations/*.qm
translation.path = /usr/share/qt6/translations

INSTALLS += target icon icon16 iconPixmaps desktop metainfo translation

TRANSLATIONS =  translations/phototonic.ts \
                translations/phototonic_bs.ts \
                translations/phototonic_cs.ts \
                translations/phototonic_de.ts \
                translations/phototonic_es.ts \
                translations/phototonic_et.ts \
                translations/phototonic_fi.ts \
                translations/phototonic_fr.ts \
                translations/phototonic_he.ts \
                translations/phototonic_hr.ts \
                translations/phototonic_it.ts \
                translations/phototonic_ka.ts \
                translations/phototonic_kab.ts \
                translations/phototonic_lt.ts \
                translations/phototonic_nl.ts \
                translations/phototonic_pl.ts \
                translations/phototonic_pt.ts \
                translations/phototonic_ru.ts \
                translations/phototonic_sr.ts \
                translations/phototonic_sv.ts \
                translations/phototonic_uk.ts \
                translations/phototonic_zh.ts \
                translations/phototonic_zh_TW.ts

amiga {
    QT += gui-private
    # Slim Qt build for EPM: none of the network/ICU/SSL/XML libraries are used
    QMAKE_LIBS = -lpthread -latomic
    QMAKE_LIBS += $$(EPM_EXTRA_LIBS)   # SPE toolchain (GCC 8): -lstdc++fs for exiv2
    RESOURCES += amiga/amigafonts.qrc
    # Lossless JPEG rotation (jpegtran's transupp.c, libjpeg-turbo 2.1.1, IJG licence). It uses the
    # libjpeg that is built into Qt's JPEG plugin; EPM_JPEG_SRC = <amiga-qt6>/src/3rdparty/libjpeg/src
    # TIFF and WebP (Qt's own handlers from qtimageformats 6.2) and HEIC (libheif + libde265),
    # built in as static Qt image plugins; the libraries come from SDK/local/clib4
    DEFINES += QT_STATICPLUGIN
    INCLUDEPATH += amiga/formats
    SOURCES += amiga/formats/epm_tiffplugin.cpp amiga/formats/qtiffhandler.cpp \
               amiga/formats/epm_webpplugin.cpp amiga/formats/qwebphandler.cpp \
               amiga/formats/epm_heifplugin.cpp amiga/formats/epm_amigaplugin.cpp
    HEADERS += amiga/formats/qtiffhandler_p.h amiga/formats/qwebphandler_p.h
    DISTFILES += amiga/formats/iff.json amiga/formats/amigadt.json
    LIBS += -lheif -lde265 -lwebpdemux -lwebpmux -lwebp -lsharpyuv -ltiff -lz
    # clib4's memcpy breaks on overlapping copies; route every memcpy through memmove
    SOURCES += amiga/epmmemcpy.c
    QMAKE_LFLAGS += -Wl,--wrap=memcpy
    SOURCES += amiga/epmjpeg.cpp amiga/transupp.c amiga/epmpath.cpp amiga/epmsystem.cpp amiga/epmselftest.cpp amiga/epmdosfile.cpp
    HEADERS += amiga/epmjpeg.h amiga/transupp.h amiga/epmpath.h amiga/epmsystem.h amiga/epmdosfile.h
    INCLUDEPATH += $$(EPM_JPEG_SRC)
    INCLUDEPATH += $$(EPM_SDK)/local/clib4/include
    LIBS += -L$$(EPM_SDK)/local/clib4/lib -L$$(EPM_STUBS)
}
