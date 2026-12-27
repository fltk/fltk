README.Amiga.txt - FLTK on AmigaOS 4, MorphOS and AROS
------------------------------------------------------

CONTENTS

  1   INTRODUCTION
  2   BUILDING
  3   USING IT
  4   WHAT IS MISSING
  5   HOW IT WORKS


1  INTRODUCTION

  The platform "Soft" lets FLTK draw everything by itself into a picture in
  memory and copies the finished parts to the window. It needs little of the
  system: windows without content, their events, the clipboard and waiting.
  This makes FLTK run on AmigaOS 4, MorphOS and AROS (Intuition, CyberGraphX
  or Picasso96). Letters come from FreeType.

  It was made for vUADEk (https://gitlab.com/konrad.kostecki/vuadek), with
  the help of an AI (Claude). State in December 2026: it is built with the
  cross compilers for all three systems; what draws and handles events has
  been tested with FLTK's test programs on X11. Reports from real Amigas are
  welcome.


2  BUILDING

  FLTK is cross compiled with CMake. A toolchain file for MorphOS:

    set(CMAKE_SYSTEM_NAME Generic)
    set(CMAKE_C_COMPILER ppc-morphos-gcc)
    set(CMAKE_CXX_COMPILER ppc-morphos-g++)
    set(CMAKE_AR /opt/ppc-morphos/bin/ppc-morphos-ar)
    set(CMAKE_RANLIB /opt/ppc-morphos/bin/ppc-morphos-ranlib)
    set(CMAKE_C_FLAGS_INIT "-noixemul")
    set(CMAKE_CXX_FLAGS_INIT "-noixemul")
    set(CMAKE_FIND_ROOT_PATH /path/to/sdk)
    set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

  AmigaOS 4: ppc-amigaos-*, "-athread=native". AROS: x86_64-aros-*, no flags.

  First FreeType (tested: its commit 37515cf5), into /path/to/sdk:

    cmake -S freetype -B ft -DCMAKE_TOOLCHAIN_FILE=morphos.cmake \
      -DCMAKE_INSTALL_PREFIX=/path/to/sdk -DFT_DISABLE_ZLIB=ON \
      -DFT_DISABLE_PNG=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_BROTLI=ON \
      -DFT_DISABLE_HARFBUZZ=ON
    cmake --build ft && cmake --install ft

  Then FLTK:

    cmake -B build -DCMAKE_TOOLCHAIN_FILE=morphos.cmake \
      -DCMAKE_PREFIX_PATH=/path/to/sdk -DFLTK_BUILD_FLUID=OFF \
      -DFLTK_BUILD_FLTK_OPTIONS=OFF -DFLTK_BUILD_TEST=OFF \
      -DFLTK_BUILD_FORMS=OFF -DFLTK_USE_SYSTEM_LIBJPEG=OFF \
      -DFLTK_USE_SYSTEM_LIBPNG=OFF -DFLTK_USE_SYSTEM_ZLIB=OFF
    cmake --build build

  On Linux, -DFLTK_BACKEND_SOFT=ON builds the same drawing code with X11 for
  the windows. That is for tests; the normal X11 and Wayland platforms are
  better for everything else.


3  USING IT

  A program needs a drawer "fonts" beside it with TrueType files:

    Sans.ttf SansBold.ttf SansItalic.ttf Mono.ttf MonoBold.ttf ...

  The DejaVu fonts do well. What is missing is replaced (bold and slanted
  letters are then made from the plain ones). Fallback*.ttf is used for
  signs that the others do not have. Another place: the environment variable
  FLTK_FONTS or fl_soft_fonts() from <FL/platform.H>, before the first window.

  Programs should ask for a large stack, e.g. 512 KB.


4  WHAT IS MISSING

  OpenGL, printing, images in the clipboard, other mouse pointers, windows
  that are not rectangles, scaling, writing from right to left. Wide lines
  drawn with fl_xyline() and fl_yxline() lack a pixel at some corners.


5  HOW IT WORKS

  src/drivers/Soft/
    canvas.*                     lines, shapes, pictures in memory
    Fl_Soft_Graphics_Driver.*    FLTK's drawing with it, and FreeType
    Fl_Soft_Platform.cxx         windows, events, files, surfaces
    host.h                       what the system has to do
    host_amiga.cxx               ... done with Intuition
    host_x11.cxx                 ... done with Xlib, for tests

  A new system needs a file like host_amiga.cxx, nothing else.
