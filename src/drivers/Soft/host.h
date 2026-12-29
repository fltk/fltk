//
// What the platform "Soft" needs from the system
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

// What the platform "soft" of FLTK needs from the system: windows without content, their events, the clipboard, waiting. Nothing of FLTK and
// nothing of the system is named here. host_amiga.cxx (Intuition) and host_x11.cxx (to try everything out on Linux) do it.
#ifndef FLTK_SOFT_HOST_H
#define FLTK_SOFT_HOST_H
#include <stdint.h>

#include <string>
#include <vector>

struct HostWindow;

struct HostLook {
  int x, y, w, h;                        // the inside
  bool border, resizable, popup;         // popup: a menu or a tip, which never becomes the active window
  bool place;                            // x, y are wanted (else the system may choose)
  int minw, minh, maxw, maxh;            // of the inside; max 0: any
  const char *title;                     // UTF-8
  HostWindow *over;                      // stays above this one (a dialogue), or 0
  void *owner;                           // given back in the events
};

struct HostMenuItem {
  std::string text, key;                 // UTF-8; key: how its shortcut is shown
  int level;                             // 0: on the bar, 1: below it, 2: beside that (Intuition has no more)
  bool line, enabled, check, ticked;     // line: a separating line comes after it
};

struct HostScreen { int w, h, work_x, work_y, work_w, work_h; };

// The mouse buttons and the state of the keys, with the values of FLTK's FL_SHIFT and so on
enum { HOST_SHIFT = 0x10000, HOST_CAPS = 0x20000, HOST_CTRL = 0x40000, HOST_ALT = 0x80000, HOST_META = 0x400000 };

// (Pixels everywhere: what FLTK counts in may be larger.)
// What happened; FLTK's side of it is in Fl_Soft_Platform.cxx. Coordinates are those of the screen.
struct HostEvents {
  virtual ~HostEvents() {}
  virtual void move(void *owner, int x, int y, unsigned state) = 0;             // owner 0: over no window of ours
  virtual void button(void *owner, int x, int y, int which, bool down, unsigned state, double when) = 0;   // which: 1 left, 2 middle, 3 right
  virtual void wheel(void *owner, int dx, int dy, unsigned state) = 0;
  virtual void key(void *owner, int fltk_key, const char *utf8, bool down, unsigned state) = 0;
  virtual void focus(void *owner, bool in) = 0;
  virtual void placed(void *owner, int x, int y, int w, int h) = 0;             // the inside, as it is now
  virtual void expose(void *owner, int x, int y, int w, int h) = 0;             // to be copied again
  virtual void close(void *owner) = 0;
  virtual void iconified(void *owner, bool yes) = 0;
  virtual void menu(int item) = 0;                                              // an entry of host_menu() was chosen
  virtual bool wants_right(void *owner, int x, int y) = 0;                      // false: the right button opens the menus of the screen here
  virtual void dropped(void *owner, int x, int y, const char *files) = 0;       // one path per line
};

// The letters of a system with one byte for each: a program may set these to what its language uses (else ISO-8859-1)
extern unsigned (*host_unicode)(unsigned char c);
extern int (*host_byte)(unsigned unicode);           // -1: there is no such letter

extern std::string host_pubscreen;                   // Amiga: the windows open there; empty, or not there: the default public screen
bool host_open(HostEvents *to);                      // false: no display
void host_close();
void host_screen(HostScreen &s);
HostWindow *host_create(const HostLook &l);
void host_destroy(HostWindow *w);
void host_frame(HostWindow *w, int &left, int &top, int &right, int &bottom);   // the sizes of its border
void host_place(HostWindow *w, int x, int y, int width, int height);
void host_limits(HostWindow *w, bool resizable, int minw, int minh, int maxw, int maxh);
void host_title(HostWindow *w, const char *utf8);
void host_raise(HostWindow *w, bool activate);
void host_iconify(HostWindow *w);
bool host_round(HostWindow *w, int radius);          // round corners; true: the window has another shape than before, all of it has to be copied
void host_uncover(HostWindow *w);                    // to the front, when a window of another program lies over it (nothing else of ours)
// Copies a part of the picture (0x00RRGGBB, 'stride' pixels to a line) to the same place in the window
void host_blit(HostWindow *w, const uint32_t *pixels, int stride, int x, int y, int width, int height);
void host_cursor(HostWindow *w, int fltk_cursor);
bool host_mouse(int &x, int &y);
bool host_menu(const std::vector<HostMenuItem> &m);   // the menus in the title bar of the screen, for all windows; empty: none. false: the system has no such thing
void host_beep();
void host_copy(const char *utf8, int size);          // to the clipboard
char *host_paste(int &size);                         // malloc()ed UTF-8, or 0
bool host_wait(double seconds);                      // sleeps until something happens, tells it; true: there was something
float host_scale();                                  // how large everything should be; 1: a unit of FLTK is a pixel
void host_lock(bool lock);                           // Fl::lock(): the first caller is the main thread, which has it except while host_wait() waits
void host_ring(bool lock);                           // a lock for FLTK's list of what other threads want done
void host_awake();                                   // ends host_wait; from any thread
int host_setenv(const char *setting);                // "NAME=value", on MorphOS only
void host_args(void *startup, std::vector<std::string> &v);   // Amiga: the program and the files chosen, from the message of the Workbench
bool host_open_uri(const char *uri);                 // an address or a file, with the program the system has for it
void host_volumes(std::vector<std::string> &v);       // "Work:/" ... (Amiga)
bool host_pending();                                 // there is something to tell
#endif
