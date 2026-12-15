# Phototonic for AmigaOS 4.1 Final Edition

This branch (`amigaos4`) is Phototonic 3.3 with the changes needed to build and run it on
AmigaOS 4.1 Final Edition. It is maintained by Steven "Epsilon" Jeffery
([epsilonsworld.com](https://epsilonsworld.com)). Every change is marked `__amigaos4__` in the
source, so builds for other platforms are unchanged.

Binaries: [downloads.epsilonsworld.com](https://downloads.epsilonsworld.com)

## Builds

| Build | For | Compiler |
|---|---|---|
| Phototonic | AmigaOne X1000, X5000, Sam460 and other classic-FPU PowerPC machines | GCC 11 (AmigaLabs adtools), clib4 |
| Phototonic-SPE | AmigaOne A1222 (e500 CPU with SPE instead of a classic FPU) | GCC 8.5 built for the e500/SPE target, clib4 built for SPE |

Both builds use Qt 6.2 for AmigaOS (alfkil's amiga-qt6 port), linked statically, without OpenGL.
Each build comes with its own copy of clib4 2.5 with fixes, under its own name in the program's
`Libs` drawer: `clib4epm.library` (X1000 build) and `clib4epmspe.library` (A1222 build).
AmigaOS finds a library in `PROGDIR:Libs` without an assign, and the system's `clib4.library`
is neither used nor replaced. See "clib4 fixes" below.

## What was changed

- **Start-up:** Unix-style paths (`enableUnixPaths()`), no "Please insert volume" requesters
  when Qt probes paths that don't exist, Qt's cache in `PROGDIR:Cache` and temporary files in `T:`.
- **Settings** in `ENVARC:Phototonic/phototonic.ini`, including the window and dock layout.
- **Fonts:** DejaVu Sans is built in (Qt finds no system TrueType fonts on AmigaOS).
- **Layout:** a first start opens in the picture + thumbnails layout; a toolbar button switches
  between that and thumbnails + preview; closing the full picture view restores the previous layout.
- **Window close gadget** while a picture is shown returns to the thumbnails instead of quitting.
- **Selected thumbnails** keep their real colours (no selection tint).
- **Image Info:** long field names no longer push the values out of view; the dock can shrink further.
- **Qt 6.2 compatibility:** a few Qt 6.3+ calls replaced with 6.2 equivalents.
- **No-OpenGL build option:** `qmake CONFIG+=nogl` builds the image viewer as a plain widget.
- **About window** credits the AmigaOS port.
- **Diagnostics:** `setenv EPM_DIAG 1` prints how the Qt platform plugin is found at start-up.

Some fixes are in Qt itself (screen size, mouse wheel direction, right mouse button for
context menus, drag and drop, Amiga clipboard, OpenGL colour order on big-endian CPUs); those are in the `epsilonsworld` branch of
[epsilonsworld/amiga-qt6](https://github.com/epsilonsworld/amiga-qt6/tree/epsilonsworld), with the
configure scripts used to build Qt.

Setting the environment variable `EPM_DRAGDBG` prints drag-and-drop diagnostics to the Shell.

### Test 14 additions
- Lossless JPEG rotation on Save Changes (`amiga/epmjpeg.cpp`, using `amiga/transupp.c` from
  libjpeg-turbo 2.1.1, IJG licence; it links against the libjpeg inside Qt's JPEG plugin, so set
  `EPM_JPEG_SRC=<amiga-qt6>/src/3rdparty/libjpeg/src`). Exif orientation set to normal, thumbnail turned.
- Cancel Changes button; viewer toolbar on by default with a shorter button set.
- Drops from Workbench (drawers open, files copied into tree folders, drawers become bookmarks).
- Amiga-style tree and path bar (`amiga/epmpath.cpp`): volumes as `Work:` with drive icons, paths
  shown and typed as `Work:Photos`, assigns resolved by AmigaDOS.
- Saving no longer fails with "Failed to save image" (a QImageReader kept the file open).

### Test 15-17 additions
- **Image formats** (`amiga/formats/`): TIFF (libtiff 4.6), WebP (libwebp 1.3), HEIC/HEIF
  (libheif 1.17 + libde265 1.0), IFF ILBM/PBM including HAM6/HAM8, EHB and 24/32-bit deep
  pictures (built-in decoder), and any other picture format through installed Amiga datatypes
  (`EpmDatatypesPlugin`, used only for files no other reader recognises).
- **HEIC from recent iPhones:** libheif 1.17 rejects photos whose gain-map or Exif data refer
  to more than one image; the copy used here is patched to accept them (see amiga-qt6
  `epsilonsworld` branch, `amiga/epm/`). HEIC is decoded without libheif's own threads
  (`heif_context_set_max_decoding_threads(ctx, 0)`), which crashed when they ended.
- **memcpy:** clib4's memcpy is wrong when source and destination overlap, which some code relies
  on; Phototonic links with `-Wl,--wrap=memcpy` and `amiga/epmmemcpy.c` (memmove).
- **Image Info:** Location in Amiga form (`Work:Photos`); Modified read straight from the file and
  shown as the Shell does (`14-Dec-26 19:38:26`).
- **Viewer:** a picture that can't be read shows an error picture instead of an empty window.
- **File System pane:** all volumes listed, in name order, as soon as it appears; no jump back to
  the current drawer after a drop or while drawers load.
- **Viewer toolbar:** hidden in full screen and slide shows; icons loaded at start-up.
- **Bookmarks:** no default bookmarks for Unix home folders.

### clib4 fixes (private library copies)
- `lstat()` sent `ACTION_LOCATE_OBJECT` with the whole path straight to the file system; on FAT
  (CrossDOSFileSystem) that returned files as directories and locks that couldn't be released
  ("invalid object lock" requesters). Fixed to use `Lock()` and `ExamineObjectTags()`.
- The library is renamed (`clib4epm.library` / `clib4epmspe.library`, in `crtbegin.c`,
  `shared_library/clib4.c` and `stubs_common.c`) and linked through a specs file whose
  `startfile_clib4` points at that build's `crtbegin.o`, so the program opens its own copy.

## Building

Cross-compiled on Linux:

1. AmigaOS 4 cross-compiler from [AmigaLabs adtools](https://github.com/AmigaLabs/adtools)
   (GCC 11, clib4) and the AmigaOS 4 SDK.
2. exiv2 0.28 with its dependencies (zlib, expat), and libtiff, libwebp, libde265 and libheif
   (`amiga/epm/buildlibs.sh classic|spe` in the amiga-qt6 `epsilonsworld` branch), built for clib4.
3. Qt 6.2 for AmigaOS (static), built with the same compiler.
4. Then, with the cross-compiler on the PATH:

```
export EPM_SDK=<path to ppc-amigaos/SDK>
export EPM_STUBS=<folder of empty stub libraries for brotli, bz2, xml2, pcre2-16>
export EPM_JPEG_SRC=<amiga-qt6>/src/3rdparty/libjpeg/src
export LDFLAGS="-specs=<clib4epm>/epm.specs"
<qt6-amiga>/bin/qmake CONFIG+=nogl phototonic.pro
make
```

qmake reads these variables, so set them before running it.
For the A1222 build, use the SPE compiler, an SPE build of Qt, clib4 and the libraries, the
`clib4epmspe` specs file, and also
`export EPM_EXTRA_LIBS=-lstdc++fs` (GCC 8 keeps `std::filesystem` in a separate library).

## Licence

Phototonic is licensed under the GNU General Public License version 3 (see `COPYING`); these
changes are under the same licence. DejaVu fonts: see `amiga/fonts/DejaVu-LICENSE.txt`.
Qt is under the GNU LGPL version 3.
