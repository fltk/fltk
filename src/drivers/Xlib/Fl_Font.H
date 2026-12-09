//
// Font definitions for the Fast Light Tool Kit (FLTK).
//
// Copyright 1998-2025 by Bill Spitzak and others.
//
// This library is free software. Distribution and use rights are outlined in
// the file "COPYING" which should have been included with this file.  If this
// file is missing or damaged, see the license at:
//
//     https://www.fltk.org/COPYING.php
//
// Please see the following page on how to report bugs and issues:
//
//     https://www.fltk.org/bugs.php
//

// Two internal fltk data structures:
//
// Fl_Fontdesc: an entry into the fl_font() table.  There is one of these
// for each fltk font number.
//
#ifndef FL_FONT_
#define FL_FONT_

#include <config.h>

#if USE_XFT
typedef struct _XftFont XftFont;
#else
#  include "../../Xutf8.h"
#endif // USE_XFT

class Fl_Xlib_Font_Descriptor : public Fl_Font_Descriptor {
public:
#  if USE_XFT || FLTK_USE_CAIRO
#    if USE_PANGO
        int ascent_;
        int descent_;
        int height_;
        int **width;
#    else
        XftFont* font;
#    endif
  int angle;
  FL_EXPORT Fl_Xlib_Font_Descriptor(const char* xfontname, Fl_Fontsize size, int angle, int weight, int style, bool by_family);
#  else
  XUtf8FontStruct* font;        // X UTF-8 font information
  FL_EXPORT Fl_Xlib_Font_Descriptor(const char* xfontname);
#  if HAVE_GL
  char glok[64];
#  endif // HAVE_GL
#  endif // USE_XFT
  virtual FL_EXPORT ~Fl_Xlib_Font_Descriptor();
};

//extern FL_EXPORT Fl_Font_Descriptor *fl_fontsize; // the currently selected one

#if !USE_XFT
struct Fl_Xlib_Fontdesc { // replaces Fl_Fontdesc
  const char *name;
  char fontname[128];   // "Pretty" font name
  Fl_Font_Descriptor *first;    // linked list of sizes of this style
  char **xlist;         // matched X font names
  int n;                // size of xlist, negative = don't free xlist!
  int weight;           // only used if by_family
  int style;            // only used if by_family
  bool by_family;       // set by Fl::set_font_by_family()
};
#endif

extern FL_EXPORT Fl_Fontdesc *fl_fonts; // the table

#endif
