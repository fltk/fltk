//
// The platform "Soft" on X11, for tests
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

// host.h on X11: for trying the platform "soft" out on Linux, with the test programs. Not for use: FLTK's own X11 platform is better there.
#include "host.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <string>
#include <vector>

struct HostWindow { Window id; void *owner; GC gc; int x, y, w, h; bool border, popup, resizable; };
unsigned (*host_unicode)(unsigned char) = 0;
int (*host_byte)(unsigned) = 0;
std::string host_pubscreen;
static Display *D = 0;
static HostEvents *E = 0;
static std::vector<HostWindow *> W;
static int P[2] = {-1, -1};
static Atom aDelete, aProtocols, aClip, aUtf8, aProp;
static std::string g_clip;
static Window g_helper = 0;
static pthread_mutex_t g_ring = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_all = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
static bool g_shared = false;

static HostWindow *find(Window id) { for (size_t i = 0; i < W.size(); ++i) if (W[i]->id == id) return W[i]; return 0; }
static unsigned state(unsigned s) { return (s & 0xFF) << 16; }

bool host_open(HostEvents *to) {
  E = to;
  D = XOpenDisplay(0);
  if (!D) return false;
  if (pipe(P) == 0) { fcntl(P[0], F_SETFL, O_NONBLOCK); fcntl(P[1], F_SETFL, O_NONBLOCK); }
  aDelete = XInternAtom(D, "WM_DELETE_WINDOW", False); aProtocols = XInternAtom(D, "WM_PROTOCOLS", False);
  aClip = XInternAtom(D, "CLIPBOARD", False); aUtf8 = XInternAtom(D, "UTF8_STRING", False); aProp = XInternAtom(D, "SOFT", False);
  g_helper = XCreateSimpleWindow(D, DefaultRootWindow(D), 0, 0, 1, 1, 0, 0, 0);
  return true;
}
void host_close() { if (D) XCloseDisplay(D); D = 0; }
void host_screen(HostScreen &s) { s.w = s.work_w = DisplayWidth(D, DefaultScreen(D)); s.h = s.work_h = DisplayHeight(D, DefaultScreen(D)); s.work_x = s.work_y = 0; }
void host_limits(HostWindow *w, bool resizable, int a, int b, int c, int d) {
  XSizeHints *h = XAllocSizeHints();
  h->flags = PMinSize | PWinGravity;
  h->win_gravity = StaticGravity;
  h->min_width = resizable ? a : w->w; h->min_height = resizable ? b : w->h;
  if (!resizable || c || d) { h->flags |= PMaxSize; h->max_width = resizable ? (c ? c : 32767) : w->w; h->max_height = resizable ? (d ? d : 32767) : w->h; }
  XSetWMNormalHints(D, w->id, h);
  XFree(h);
}
HostWindow *host_create(const HostLook &l) {
  XSetWindowAttributes a;
  a.event_mask = ExposureMask | StructureNotifyMask | KeyPressMask | KeyReleaseMask | FocusChangeMask | ButtonPressMask | ButtonReleaseMask | EnterWindowMask | LeaveWindowMask | PointerMotionMask;
  a.override_redirect = l.popup;
  a.bit_gravity = NorthWestGravity;
  HostWindow *w = new HostWindow;
  w->x = l.x; w->y = l.y; w->w = l.w; w->h = l.h; w->owner = l.owner; w->border = l.border; w->popup = l.popup; w->resizable = l.resizable;
  w->id = XCreateWindow(D, DefaultRootWindow(D), l.x, l.y, l.w, l.h, 0, CopyFromParent, InputOutput, CopyFromParent, CWEventMask | CWOverrideRedirect | CWBitGravity, &a);
  w->gc = XCreateGC(D, w->id, 0, 0);
  W.push_back(w);
  if (!l.popup) {
    XSetWMProtocols(D, w->id, &aDelete, 1);
    if (l.over) XSetTransientForHint(D, w->id, l.over->id);
    if (!l.border) { long m[5] = {2, 0, 0, 0, 0}; Atom t = XInternAtom(D, "_MOTIF_WM_HINTS", False); XChangeProperty(D, w->id, t, t, 32, PropModeReplace, (unsigned char *)m, 5); }
    host_limits(w, l.resizable, l.minw, l.minh, l.maxw, l.maxh);
  }
  host_title(w, l.title);
  XMapRaised(D, w->id);
  return w;
}
void host_destroy(HostWindow *w) {
  for (size_t i = 0; i < W.size(); ++i) if (W[i] == w) { W.erase(W.begin() + i); break; }
  XFreeGC(D, w->gc);
  XDestroyWindow(D, w->id);
  delete w;
}
void host_frame(HostWindow *, int &l, int &t, int &r, int &b) { l = t = r = b = 0; }
void host_place(HostWindow *w, int x, int y, int W_, int H) { w->x = x; w->y = y; w->w = W_ < 1 ? 1 : W_; w->h = H < 1 ? 1 : H; if (!w->resizable && !w->popup) host_limits(w, false, 0, 0, 0, 0); XMoveResizeWindow(D, w->id, x, y, w->w, w->h); }
void host_title(HostWindow *w, const char *t) { XStoreName(D, w->id, t); XChangeProperty(D, w->id, XInternAtom(D, "_NET_WM_NAME", False), aUtf8, 8, PropModeReplace, (const unsigned char *)t, strlen(t)); }
void host_raise(HostWindow *w, bool) { XMapRaised(D, w->id); }
void host_uncover(HostWindow *w) { XRaiseWindow(D, w->id); }
bool host_round(HostWindow *, int) { return false; }   // (this one is only to try things out)
void host_iconify(HostWindow *w) { XIconifyWindow(D, w->id, DefaultScreen(D)); }
void host_blit(HostWindow *w, const uint32_t *p, int stride, int x, int y, int cw, int ch) {
  XImage *i = XCreateImage(D, DefaultVisual(D, DefaultScreen(D)), DefaultDepth(D, DefaultScreen(D)), ZPixmap, 0, (char *)(p + (long)y * stride + x), cw, ch, 32, stride * 4);
  XPutImage(D, w->id, w->gc, i, 0, 0, x, y, cw, ch);
  i->data = 0;
  XDestroyImage(i);
}
void host_cursor(HostWindow *, int) {}
bool host_mouse(int &x, int &y) { Window a, b; int c, d; unsigned m; return XQueryPointer(D, DefaultRootWindow(D), &a, &b, &x, &y, &c, &d, &m); }
void host_beep() { XBell(D, 100); }
void host_copy(const char *s, int n) { g_clip.assign(s, n); XSetSelectionOwner(D, aClip, g_helper, CurrentTime); }
char *host_paste(int &n) {
  if (XGetSelectionOwner(D, aClip) == g_helper) { n = (int)g_clip.size(); char *r = (char *)malloc(n + 1); memcpy(r, g_clip.c_str(), n + 1); return r; }
  XConvertSelection(D, aClip, aUtf8, aProp, g_helper, CurrentTime);
  XEvent e;
  for (int i = 0; i < 100; ++i) {
    if (XCheckTypedWindowEvent(D, g_helper, SelectionNotify, &e)) {
      if (e.xselection.property == None) return 0;
      Atom t; int f; unsigned long k, left; unsigned char *d = 0;
      XGetWindowProperty(D, g_helper, aProp, 0, 1 << 20, True, AnyPropertyType, &t, &f, &k, &left, &d);
      if (!d) return 0;
      n = (int)k;
      char *r = (char *)malloc(n + 1);
      memcpy(r, d, n); r[n] = 0;
      XFree(d);
      return r;
    }
    usleep(10000);
  }
  return 0;
}
void host_lock(bool lock) { if (lock) { pthread_mutex_lock(&g_all); g_shared = true; } else pthread_mutex_unlock(&g_all); }
void host_ring(bool lock) { if (lock) pthread_mutex_lock(&g_ring); else pthread_mutex_unlock(&g_ring); }
void host_awake() { if (P[1] >= 0 && write(P[1], "", 1) < 0) {} }
bool host_pending() { return XPending(D) > 0; }

static void one(XEvent &e) {
  if (e.type == SelectionRequest) {
    XSelectionEvent r;
    memset(&r, 0, sizeof r);
    r.type = SelectionNotify; r.requestor = e.xselectionrequest.requestor; r.selection = e.xselectionrequest.selection; r.target = e.xselectionrequest.target; r.time = e.xselectionrequest.time;
    r.property = e.xselectionrequest.property;
    XChangeProperty(D, r.requestor, r.property, r.target, 8, PropModeReplace, (const unsigned char *)g_clip.data(), g_clip.size());
    XSendEvent(D, r.requestor, 0, 0, (XEvent *)&r);
    return;
  }
  HostWindow *w = find(e.xany.window);
  if (!w) return;
  switch (e.type) {
    case Expose: E->expose(w->owner, e.xexpose.x, e.xexpose.y, e.xexpose.width, e.xexpose.height); break;
    case MotionNotify: while (XCheckTypedWindowEvent(D, w->id, MotionNotify, &e)) {} E->move(w->owner, e.xmotion.x_root, e.xmotion.y_root, state(e.xmotion.state)); break;
    case EnterNotify: E->move(w->owner, e.xcrossing.x_root, e.xcrossing.y_root, state(e.xcrossing.state)); break;
    case LeaveNotify: E->move(0, e.xcrossing.x_root, e.xcrossing.y_root, state(e.xcrossing.state)); break;
    case ButtonPress:
      if (e.xbutton.button == 4 || e.xbutton.button == 5) { E->wheel(w->owner, 0, e.xbutton.button == 4 ? -1 : 1, state(e.xbutton.state)); break; }
      // fall through
    case ButtonRelease:
      if (e.xbutton.button <= 3) E->button(w->owner, e.xbutton.x_root, e.xbutton.y_root, e.xbutton.button, e.type == ButtonPress, state(e.xbutton.state), e.xbutton.time / 1000.0);
      break;
    case KeyPress:
    case KeyRelease: {
      char b[32] = "";
      KeySym s = 0;
      const int n = XLookupString(&e.xkey, b, sizeof b - 1, &s, 0);
      b[n < 0 ? 0 : n] = 0;
      if ((unsigned char)b[0] >= 128) { const unsigned char c = (unsigned char)b[0]; b[0] = (char)(0xC0 | c >> 6); b[1] = (char)(0x80 | (c & 63)); b[2] = 0; }
      const KeySym k = XLookupKeysym(&e.xkey, 0);
      E->key(w->owner, (int)(k > 0xFFFF ? s : k), b, e.type == KeyPress, state(e.xkey.state));
      break;
    }
    case FocusIn: E->focus(w->owner, true); break;
    case FocusOut: E->focus(w->owner, false); break;
    case ClientMessage: if ((Atom)e.xclient.data.l[0] == aDelete) E->close(w->owner); break;
    case ConfigureNotify: {
      while (XCheckTypedWindowEvent(D, w->id, ConfigureNotify, &e)) {}
      int x, y;
      Window c;
      XTranslateCoordinates(D, w->id, DefaultRootWindow(D), 0, 0, &x, &y, &c);
      w->x = x; w->y = y; w->w = e.xconfigure.width; w->h = e.xconfigure.height;
      E->placed(w->owner, x, y, w->w, w->h);
      break;
    }
  }
}
bool host_wait(double t) {
  bool any = false;
  XFlush(D);
  if (!XPending(D)) {
    struct pollfd p[2] = {{ConnectionNumber(D), POLLIN, 0}, {P[0], POLLIN, 0}};
    const bool shared = g_shared;
    if (shared) pthread_mutex_unlock(&g_all);
    any = poll(p, 2, t > 1e6 ? -1 : (int)(t * 1000 + 0.5)) > 0;
    if (shared) pthread_mutex_lock(&g_all);
  }
  char b[64];
  while (read(P[0], b, sizeof b) > 0) any = true;
  while (XPending(D)) { XEvent e; XNextEvent(D, &e); one(e); any = true; }
  return any;
}

bool host_open_uri(const char *) { return false; }   // (these windows are for tests)
void host_args(void *, std::vector<std::string> &) {}
float host_scale() { return 1; }
bool host_menu(const std::vector<HostMenuItem> &) { return false; }
