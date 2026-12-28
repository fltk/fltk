//
// Platform "Soft": AmigaOS 4, MorphOS and AROS
//
// Copyright 2026 by Bill Spitzak and others.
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

// Everything is drawn by FLTK itself into memory; see src/drivers/Soft/host.h for what the system has to do.
#if !defined(FL_PLATFORM_H)
#  error "Never use <FL/soft.H> directly; include <FL/platform.H> instead."
#endif
typedef fl_uintptr_t Window;             // a HostWindow*
extern FL_EXPORT Window fl_window;
extern FL_EXPORT Window fl_xid_(const Fl_Window *w);
// The drawer with the fonts (Sans.ttf, SansBold.ttf...; Fallback*.ttf for signs that these do not have). Before the first window.
extern FL_EXPORT void fl_soft_fonts(const char *folder);    // where Sans.ttf and the others are; before the first window
extern FL_EXPORT void fl_soft_args(int &argc, char **&argv);  // first in main(): a program started from the Workbench gets its name and files as elsewhere
extern FL_EXPORT void fl_soft_screen(const char *name);     // Amiga: the public screen for the windows; before the first window
// The files that were dropped on a window come as FL_DND_ENTER, FL_DND_RELEASE and FL_PASTE, as elsewhere.
// The window comes to the front again when one of another program lies over it: to be called now and then ("always on top")
extern FL_EXPORT void fl_soft_uncover(Fl_Window *w);
// For the letters of the keyboard, the clipboard and the window titles on systems with one byte for each: code to Unicode and back (-1: none)
extern unsigned (*host_unicode)(unsigned char c);
extern int (*host_byte)(unsigned unicode);
