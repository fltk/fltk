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
  the help of an AI (Claude). State in December 2026: FLUID and FLTK's test
  programs run on AROS One (x86_64) and MorphOS 3, both in an emulator. For
  AmigaOS 4 it is built, but nobody has reported yet how it runs there.
  Reports from real Amigas are welcome.


2  BUILDING

  FLTK is cross compiled with CMake. misc/amiga has the toolchain files and a
  script that builds all of it and packs it for programmers:

    FREETYPE=/path/to/freetype DEJAVU=/path/to/dejavu-fonts-ttf-2.37 \
      sh misc/amiga/build-sdk.sh aros        (or: morphos, amigaos4)

  A "fluid" for the computer that builds has to be in PATH: build this FLTK
  for that computer first.

  By hand, first FreeType (tested: its commit 37515cf5), into $SDK:

    export SDK=/path/to/sdk
    cmake -S freetype -B ft -DCMAKE_TOOLCHAIN_FILE=misc/amiga/morphos.cmake \
      -DCMAKE_INSTALL_PREFIX=$SDK -DFT_DISABLE_ZLIB=ON \
      -DFT_DISABLE_PNG=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_BROTLI=ON \
      -DFT_DISABLE_HARFBUZZ=ON
    cmake --build ft && cmake --install ft

  Then FLTK:

    cmake -B build -DCMAKE_TOOLCHAIN_FILE=misc/amiga/morphos.cmake \
      -DCMAKE_PREFIX_PATH=$SDK -DFLTK_BUILD_FLTK_OPTIONS=OFF \
      -DFLTK_USE_SYSTEM_LIBJPEG=OFF -DFLTK_USE_SYSTEM_LIBPNG=OFF \
      -DFLTK_USE_SYSTEM_ZLIB=OFF
    cmake --build build

  On Linux, -DFLTK_BACKEND_SOFT=ON builds the same drawing code with X11 for
  the windows. That is for tests; the normal X11 and Wayland platforms are
  better for everything else.


3  USING IT

  Letters. A program looks for TrueType files in the drawer "fonts" beside it:

    Sans.ttf SansBold.ttf SansItalic.ttf Mono.ttf MonoBold.ttf ...

  What is not there is taken from the DejaVu fonts of the system
  (FONTS:_ttf, FONTS:TrueType, FONTS:_TRUETYPE), or made from the plain
  letters. Fallback*.ttf is used for signs that the others do not have.
  Another place: the environment variable FLTK_FONTS, or fl_soft_fonts() from
  <FL/platform.H> before the first window. Fl::set_font() also takes the name
  of a file.

  Screen. fl_soft_screen("NAME") opens the windows on that public screen.

  Menus. After fl_soft_screen_menu(true) from <FL/platform.H> an
  Fl_Sys_Menu_Bar made by the program has its entries in the title bar of the
  screen, as is usual here, and takes no room in the window. Without that call
  it is a menu bar in the window, as an Fl_Menu_Bar always is.
  fl_soft_screen_menu_shown() tells whether the system took the menus. Below
  the bar there are two levels; what lies deeper stands in the second one, with
  the name of its own menu before it. The right button opens the menus outside
  of the windows. Over a window it is an event for FLTK, unless the function
  that fl_soft_right_button points to says "false" for that place (MorphOS does
  not take that into account). What is chosen while a modal window is open is
  ignored.

  Icons. A window that is iconified is closed and becomes an icon on the
  Workbench, with the picture of the program's own icon. A double click, or
  files dropped on it, bring it back.

  Workbench. A program started from there gets argc 0. fl_soft_args(argc, argv)
  from <FL/platform.H>, called first in main(), turns that into the name of the
  program and the files that were chosen with it.

  Size of everything. Ctrl and "+", "-" or "0" change it, as on the other
  systems, and so do Fl::screen_scale() and the environment variable
  FLTK_SCALING_FACTOR (for example 1.5). Letters and SVG pictures are drawn
  in the new size, not stretched. At the start it is 1, or more if the font of
  the screen is 19 pixels high or higher: 1.25 for 19, 2 for 30. Mouse,
  windows and fl_read_image() know about it. A window that would be higher or
  wider than the screen opens smaller, if it can be resized.

  Round corners. fl_soft_round(window, radius) gives them to a window without
  a border (also to a menu); they stay when it gets another size.

  Pointers. All of FL_CURSOR_*. As usual here, the pointer is that of the
  active window. Pointers made from pictures are not there.

  Threads. Fl::lock(), Fl::unlock() and Fl::awake() work as elsewhere.

  Settings. Fl_Preferences are in ENVARC:FLTK/<vendor>/<program>.prefs.

  Addresses. fl_open_uri() uses openurl.library, on AmigaOS 4 the URL: device.

  Stack. The library sees to 1 MB: the program needs nothing for it. On MorphOS
  it must not define __stack itself ("multiple definition" when it is linked).

  Names. Text in the clipboard and in window titles is ISO 8859-1, or 8859-2
  if the language of the system has that. Other alphabets: a program can set
  host_unicode and host_byte (src/drivers/Soft/host.h). Files dropped on a
  window come with their names as the system has them.

  FLUID. Shell commands and the external editor work; what a command writes is
  shown when it has ended. The editor must stay until its window is closed.


4  WHAT IS MISSING

  OpenGL, printing, images in the clipboard, windows that are not rectangles,
  pointers from pictures, writing from right to left, Fl::add_fd().
  Wide lines drawn with fl_xyline() and fl_yxline() lack a pixel at some
  corners.


5  HOW IT WORKS

  src/drivers/Soft/
    canvas.*                     lines, shapes, pictures in memory
    Fl_Soft_Graphics_Driver.*    FLTK's drawing with it, and FreeType
    Fl_Soft_Platform.cxx         windows, events, files, surfaces
    host.h                       what the system has to do
    host_amiga.cxx               ... done with Intuition
    host_x11.cxx                 ... done with Xlib, for tests

  A new system needs a file like host_amiga.cxx, nothing else.
