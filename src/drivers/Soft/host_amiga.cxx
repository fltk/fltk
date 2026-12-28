//
// The platform "Soft" on AmigaOS 4, MorphOS and AROS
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

// host.h on Intuition: AROS, MorphOS, AmigaOS 4. Windows are of the "simple refresh" kind: FLTK has the picture and copies it again when it is needed.
#ifdef __amigaos4__
#ifndef __USE_INLINE__
#define __USE_INLINE__
#endif
#endif
#include <devices/clipboard.h>
#include <devices/inputevent.h>
#include <devices/timer.h>
#include <exec/memory.h>
#include <exec/semaphores.h>
#include <graphics/layers.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <libraries/iffparse.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/iffparse.h>
#include <proto/intuition.h>
#include <proto/keymap.h>
#include <proto/layers.h>
#include <proto/wb.h>
#ifndef __amigaos4__
#include <cybergraphx/cybergraphics.h>
#include <proto/cybergraphics.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "host.h"

#ifdef __amigaos4__
typedef ULONG IPTR;
#endif

unsigned (*host_unicode)(unsigned char) = 0;
int (*host_byte)(unsigned) = 0;

struct HostWindow {
  struct Window *win;
  struct AppWindow *app;
  void *owner;
  bool border, popup, resizable, changed;
  std::string title;
  int wx, wy, ww, wh;      // where the program wants it (outside); until it is there, what the system says about it is old
  int late;                // how often that was not so
  int minw, minh, maxw, maxh;
};

namespace {
HostEvents *E = 0;
struct Screen *S = 0;
struct MsgPort *g_port = 0, *g_app = 0, *g_timerPort = 0;
#ifdef __amigaos4__
struct TimeRequest *g_timer = 0;
#else
struct timerequest *g_timer = 0;
#endif
bool g_timerOpen = false;
struct Task *g_task = 0;
BYTE g_awake = -1;
std::vector<HostWindow *> W;
HostWindow *g_active = 0;       // the last one that was active, no popup
bool g_lost = false;            // it is not any more
struct Ring { struct SignalSemaphore s; Ring() { memset(&s, 0, sizeof s); InitSemaphore(&s); } } g_ring;

HostWindow *find(struct Window *w) { for (size_t i = 0; i < W.size(); ++i) if (W[i]->win == w) return W[i]; return 0; }

std::string utf8(const char *s, size_t n) {
  std::string o;
  for (size_t i = 0; i < n; ++i) {
    const unsigned char c = (unsigned char)s[i];
    const unsigned u = c < 128 ? c : host_unicode ? host_unicode(c) : c;
    if (u < 0x80) o += (char)u;
    else if (u < 0x800) { o += (char)(0xC0 | u >> 6); o += (char)(0x80 | (u & 63)); }
    else { o += (char)(0xE0 | u >> 12); o += (char)(0x80 | (u >> 6 & 63)); o += (char)(0x80 | (u & 63)); }
  }
  return o;
}
std::string local(const char *s, size_t n) {
  std::string o;
  for (size_t i = 0; i < n;) {
    const unsigned char c = (unsigned char)s[i];
    unsigned u = c;
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (more) u = c & (0x3F >> more);
    for (++i; more && i < n && ((unsigned char)s[i] & 0xC0) == 0x80; --more, ++i) u = u << 6 | ((unsigned char)s[i] & 63);
    if (u < 0x80) { o += (char)u; continue; }
    const int b = host_byte ? host_byte(u) : u >= 0xA0 && u < 0x100 ? (int)u : -1;
    o += b < 0 ? (u == 0x2013 || u == 0x2014 ? '-' : '?') : (char)b;
  }
  return o;
}

unsigned state(ULONG q) {
  return (q & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT) ? HOST_SHIFT : 0) | (q & IEQUALIFIER_CAPSLOCK ? HOST_CAPS : 0) | (q & IEQUALIFIER_CONTROL ? HOST_CTRL : 0) |
         (q & (IEQUALIFIER_LALT | IEQUALIFIER_RALT) ? HOST_ALT : 0) | (q & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND) ? HOST_META : 0);
}

// Which of our windows can be seen at this place of the screen
HostWindow *at(int x, int y) {
  if (x < 0 || y < 0 || x >= S->Width || y >= S->Height) return 0;
  LockLayerInfo(&S->LayerInfo);
  struct Layer *l = WhichLayer(&S->LayerInfo, x, y);
  struct Window *w = l ? (struct Window *)l->Window : 0;
  UnlockLayerInfo(&S->LayerInfo);
  return w ? find(w) : 0;
}

const int KEYS[] = {   // raw code, FLTK's name of it
  0x41, 0xff08, 0x42, 0xff09, 0x43, 0xff8d, 0x44, 0xff0d, 0x45, 0xff1b, 0x46, 0xffff, 0x47, 0xff63, 0x48, 0xff55, 0x49, 0xff56,
  0x4B, 0xffbd + 11, 0x4C, 0xff52, 0x4D, 0xff54, 0x4E, 0xff53, 0x4F, 0xff51,
  0x50, 0xffbd + 1, 0x51, 0xffbd + 2, 0x52, 0xffbd + 3, 0x53, 0xffbd + 4, 0x54, 0xffbd + 5, 0x55, 0xffbd + 6, 0x56, 0xffbd + 7, 0x57, 0xffbd + 8, 0x58, 0xffbd + 9,
  0x59, 0xffbd + 10, 0x5F, 0xff68, 0x60, 0xffe1, 0x61, 0xffe2, 0x62, 0xffe5, 0x63, 0xffe3, 0x64, 0xffe9, 0x65, 0xffea, 0x66, 0xffe7, 0x67, 0xffe8,
  0x6F, 0xffbd + 12, 0x70, 0xff50, 0x71, 0xff57,
  0x0F, 0xff80 + '0', 0x1D, 0xff80 + '1', 0x1E, 0xff80 + '2', 0x1F, 0xff80 + '3', 0x2D, 0xff80 + '4', 0x2E, 0xff80 + '5', 0x2F, 0xff80 + '6', 0x3D, 0xff80 + '7',
  0x3E, 0xff80 + '8', 0x3F, 0xff80 + '9', 0x3C, 0xff80 + '.', 0x4A, 0xff80 + '-', 0x5E, 0xff80 + '+', 0x5D, 0xff80 + '*', 0x5C, 0xff80 + '/',
};
int media(int raw) {   // FL_Media_Stop, Play, Prev, Next
  switch (raw) { case 0x72: return 0xEF15; case 0x73: return 0xEF14; case 0x74: return 0xEF16; case 0x75: return 0xEF17; default: return 0; }
}
int key_of(int raw) {
  if (media(raw)) return media(raw);
  for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i += 2) if (KEYS[i] == raw) return KEYS[i + 1];
  return 0;
}
int typed(ULONG code, ULONG qualifier, APTR dead, char *to, int size) {
  struct InputEvent ie;
  memset(&ie, 0, sizeof ie);
  ie.ie_Class = IECLASS_RAWKEY;
  ie.ie_Code = (UWORD)code;
  ie.ie_Qualifier = (UWORD)qualifier;
  ie.ie_EventAddress = dead;
  return (int)MapRawKey(&ie, (STRPTR)to, size, 0);
}

void limits(HostWindow *w) {
  const int bw = w->win->BorderLeft + w->win->BorderRight, bh = w->win->BorderTop + w->win->BorderBottom;
  if (w->resizable) WindowLimits(w->win, w->minw + bw, w->minh + bh, w->maxw ? w->maxw + bw : ~0, w->maxh ? w->maxh + bh : ~0);
  else WindowLimits(w->win, 1, 1, ~0, ~0);   // (it has no gadget for that; the program itself may change its size)
}

void message(struct IntuiMessage *im, HostWindow *w, bool &moved, int &mx, int &my, unsigned &ms) {
  const int x = w->win->LeftEdge + im->MouseX, y = w->win->TopEdge + im->MouseY;
  const unsigned s = state(im->Qualifier);
  switch (im->Class) {
    case IDCMP_CLOSEWINDOW: E->close(w->owner); break;
    case IDCMP_MOUSEMOVE: moved = true; mx = x; my = y; ms = s; break;
    case IDCMP_MOUSEBUTTONS: {
      const int c = im->Code & ~IECODE_UP_PREFIX, which = c == IECODE_LBUTTON ? 1 : c == IECODE_MBUTTON ? 2 : c == IECODE_RBUTTON ? 3 : 0;
      HostWindow *o = at(x, y);
      if (which) E->button(o ? o->owner : 0, x, y, which, !(im->Code & IECODE_UP_PREFIX), s, im->Seconds + im->Micros / 1e6);
      break;
    }
    case IDCMP_RAWKEY: {
      const int c = im->Code & ~IECODE_UP_PREFIX;
      const bool down = !(im->Code & IECODE_UP_PREFIX);
      HostWindow *to = w->popup && g_active ? g_active : w;
      if (c >= 0x7A && c <= 0x7D) {   // the wheel
        HostWindow *o = at(x, y);
        if (down && o) E->wheel(o->owner, c == 0x7C ? -1 : c == 0x7D ? 1 : 0, c == 0x7A ? -1 : c == 0x7B ? 1 : 0, s);
        break;
      }
      char b[16];
      int k = key_of(c);
      if (!k) {   // a letter: what it is without shift and the like
        const int n = typed(c, 0, 0, b, sizeof b);
        k = n > 0 ? (unsigned char)b[0] : 0;
        if (k >= 128 && host_unicode) k = (int)host_unicode((unsigned char)k);
      }
      std::string t;
      if (down) {
        // Ctrl and Amiga: the letter itself (FLTK makes a control character of it)
        const ULONG q = im->Qualifier & ~(IEQUALIFIER_CONTROL | IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND);
        const int n = typed(im->Code, q, im->IAddress ? *(APTR *)im->IAddress : 0, b, sizeof b);
        if (n > 0 && !(key_of(c) >= 0xff00 && key_of(c) < 0xff80 && key_of(c) != 0xff0d && key_of(c) != 0xff09 && key_of(c) != 0xff08 && key_of(c) != 0xff1b)) t = utf8(b, n);
        if (!t.empty() && ((unsigned char)t[0] == 0x9B || (key_of(c) >= 0xffbd && key_of(c) <= 0xffff))) t.clear();   // cursor and function keys send sequences
      }
      if (k) E->key(to->owner, k, t.c_str(), down, s);
      break;
    }
    case IDCMP_ACTIVEWINDOW:
      if (w->popup) { if (g_active) g_lost = false; break; }
      if (g_active && g_active != w) E->focus(g_active->owner, false);
      g_active = w;
      g_lost = false;
      E->focus(w->owner, true);
      break;
    case IDCMP_INACTIVEWINDOW: if (w == g_active || w->popup) g_lost = true; break;
    case IDCMP_NEWSIZE:
    case IDCMP_CHANGEWINDOW: w->changed = true; break;
    case IDCMP_REFRESHWINDOW:
      BeginRefresh(w->win);
      E->expose(w->owner, 0, 0, w->win->Width, w->win->Height);
      EndRefresh(w->win, TRUE);
      break;
  }
}

bool all_messages() {
  bool any = false, moved = false;
  int mx = 0, my = 0;
  unsigned ms = 0;
  while (struct IntuiMessage *m = (struct IntuiMessage *)GetMsg(g_port)) {
    any = true;
    struct IntuiMessage c = *m;
    APTR dead = 0;
    if (c.Class == IDCMP_RAWKEY && c.IAddress) { dead = *(APTR *)c.IAddress; c.IAddress = &dead; }   // (what it points to is the message's)
    ReplyMsg((struct Message *)m);
    HostWindow *w = find(c.IDCMPWindow);
    if (!w) continue;
    if (moved && c.Class != IDCMP_MOUSEMOVE) { moved = false; HostWindow *o = at(mx, my); E->move(o ? o->owner : 0, mx, my, ms); }   // many moves are one
    if (!find(c.IDCMPWindow)) continue;
    message(&c, w, moved, mx, my, ms);
  }
  if (moved) { HostWindow *o = at(mx, my); E->move(o ? o->owner : 0, mx, my, ms); }
  for (size_t i = 0; i < W.size(); ++i) {
    HostWindow *w = W[i];
    if (!w->changed) continue;
    w->changed = false;
    struct Window *v = w->win;
    if (w->late > 0) {   // the program has moved it since: only the newest place counts
      if (v->LeftEdge != w->wx || v->TopEdge != w->wy || v->Width != w->ww || v->Height != w->wh) { if (--w->late > 0) continue; }
      w->late = 0;
    }
    E->placed(w->owner, v->LeftEdge + v->BorderLeft, v->TopEdge + v->BorderTop, v->Width - v->BorderLeft - v->BorderRight, v->Height - v->BorderTop - v->BorderBottom);
    if (i < W.size() && W[i] != w) break;
  }
  if (g_lost) {   // another program's window is the active one now
    g_lost = false;
    bool ours = false;
    const ULONG lock = LockIBase(0);
    struct Window *a = ((struct IntuitionBase *)IntuitionBase)->ActiveWindow;
    UnlockIBase(lock);
    for (size_t i = 0; i < W.size(); ++i) if (W[i]->win == a) ours = true;
    if (!ours && g_active) {
      bool menu = false;
      for (size_t i = 0; i < W.size(); ++i) if (W[i]->popup) menu = true;
      if (menu) { E->button(0, -10000, -10000, 1, true, 0, 0); E->button(0, -10000, -10000, 1, false, 0, 1); }   // an open menu closes
      if (g_active) { HostWindow *was = g_active; g_active = 0; E->focus(was->owner, false); }
    }
  }
  while (struct AppMessage *m = g_app ? (struct AppMessage *)GetMsg(g_app) : 0) {
    std::string files;
    for (LONG i = 0; i < m->am_NumArgs; ++i) {
      char b[1024];
      if (!m->am_ArgList[i].wa_Lock || !NameFromLock(m->am_ArgList[i].wa_Lock, (STRPTR)b, sizeof b)) continue;
      AddPart((STRPTR)b, (STRPTR)m->am_ArgList[i].wa_Name, sizeof b);
      files += utf8(b, strlen(b)) + "\n";
    }
    void *o = (void *)m->am_UserData;
    const int x = m->am_MouseX, y = m->am_MouseY;
    ReplyMsg((struct Message *)m);
    any = true;
    for (size_t i = 0; i < W.size(); ++i)
      if (W[i]->owner == o) { if (!files.empty()) E->dropped(o, W[i]->win->LeftEdge + x, W[i]->win->TopEdge + y, files.c_str()); break; }
  }
  return any;
}
}  // namespace

bool host_open(HostEvents *to) {
  E = to;
  g_task = FindTask(0);
  S = LockPubScreen(0);
  g_port = CreateMsgPort();
  g_app = CreateMsgPort();
  g_timerPort = CreateMsgPort();
  if (!S || !g_port || !g_timerPort) return false;
#ifdef __amigaos4__
  g_timer = (struct TimeRequest *)CreateIORequest(g_timerPort, sizeof *g_timer);
#else
  g_timer = (struct timerequest *)CreateIORequest(g_timerPort, sizeof *g_timer);
#endif
  g_timerOpen = g_timer && OpenDevice((STRPTR)"timer.device", UNIT_VBLANK, (struct IORequest *)g_timer, 0) == 0;
  g_awake = AllocSignal(-1);
  return g_timerOpen && g_awake != -1;
}
void host_close() {
  while (!W.empty()) host_destroy(W.back());
  if (g_timerOpen) CloseDevice((struct IORequest *)g_timer);
  if (g_timer) DeleteIORequest((struct IORequest *)g_timer);
  if (g_timerPort) DeleteMsgPort(g_timerPort);
  if (g_app) DeleteMsgPort(g_app);
  if (g_port) DeleteMsgPort(g_port);
  const BYTE a = g_awake;
  g_awake = -1;
  if (a != -1) FreeSignal(a);
  if (S) UnlockPubScreen(0, S);
  g_timerOpen = false; g_timer = 0; g_timerPort = g_app = g_port = 0; S = 0;
}
void host_screen(HostScreen &s) {
  s.w = S->Width; s.h = S->Height;
  s.work_x = 0; s.work_y = S->BarHeight + 1;   // below the title bar of the screen
  s.work_w = s.w; s.work_h = s.h - s.work_y;
}

HostWindow *host_create(const HostLook &l) {
  HostWindow *w = new HostWindow;
  w->app = 0;
  w->owner = l.owner; w->border = l.border; w->popup = l.popup; w->resizable = l.resizable; w->changed = false; w->late = 0;
  w->minw = l.minw; w->minh = l.minh; w->maxw = l.maxw; w->maxh = l.maxh;
  w->title = local(l.title, strlen(l.title));
  const bool size = l.border && l.resizable;
  const int left = l.border ? S->WBorLeft : 0, top = l.border ? S->WBorTop + S->Font->ta_YSize + 1 : 0;
  w->win = OpenWindowTags(0, WA_PubScreen, (IPTR)S, WA_Left, l.x - left, WA_Top, l.y - top < 0 ? 0 : l.y - top, WA_InnerWidth, l.w, WA_InnerHeight, l.h,
                          l.border ? WA_Title : TAG_IGNORE, (IPTR)w->title.c_str(), WA_DragBar, l.border, WA_DepthGadget, l.border, WA_CloseGadget, l.border,
                          WA_SizeGadget, size, size ? WA_SizeBBottom : TAG_IGNORE, TRUE, WA_Borderless, !l.border, WA_Activate, !l.popup, WA_SimpleRefresh, TRUE,
                          WA_BackFill, (IPTR)LAYERS_NOBACKFILL, WA_ReportMouse, TRUE, WA_RMBTrap, TRUE, WA_AutoAdjust, FALSE, WA_IDCMP, 0, TAG_DONE);
  if (!w->win) { delete w; return 0; }
  w->win->UserPort = g_port;
  ModifyIDCMP(w->win, IDCMP_CLOSEWINDOW | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_RAWKEY | IDCMP_ACTIVEWINDOW | IDCMP_INACTIVEWINDOW | IDCMP_NEWSIZE | IDCMP_CHANGEWINDOW |
                          IDCMP_REFRESHWINDOW);
  limits(w);
  if (!l.popup && g_app) w->app = AddAppWindowA(0, (IPTR)l.owner, w->win, g_app, 0);
  if (!l.popup && !g_active) g_active = w;
  W.push_back(w);
  return w;
}
void host_destroy(HostWindow *w) {
  for (size_t i = 0; i < W.size(); ++i) if (W[i] == w) { W.erase(W.begin() + i); break; }
  if (w->app) RemoveAppWindow(w->app);
  // the port belongs to all the windows: the messages of this one are taken out, and it is given back without one
  Forbid();
  for (struct Node *n = g_port->mp_MsgList.lh_Head, *next; (next = n->ln_Succ) != 0; n = next)
    if (((struct IntuiMessage *)n)->IDCMPWindow == w->win) { Remove(n); ReplyMsg((struct Message *)n); }
  w->win->UserPort = 0;
  ModifyIDCMP(w->win, 0);
  Permit();
  const bool active = g_active == w, popup = w->popup;
  if (active) g_active = 0;
  CloseWindow(w->win);
  delete w;
  if (popup && g_active) ActivateWindow(g_active->win);
  else if (active) for (size_t i = W.size(); i-- > 0;) if (!W[i]->popup) { ActivateWindow(W[i]->win); break; }
}
void host_frame(HostWindow *w, int &l, int &t, int &r, int &b) { l = w->win->BorderLeft; t = w->win->BorderTop; r = w->win->BorderRight; b = w->win->BorderBottom; }
void host_place(HostWindow *w, int x, int y, int cw, int ch) {
  struct Window *v = w->win;
  w->ww = (cw < 1 ? 1 : cw) + v->BorderLeft + v->BorderRight;
  w->wh = (ch < 1 ? 1 : ch) + v->BorderTop + v->BorderBottom;
  if (w->ww > S->Width) w->ww = S->Width;
  if (w->wh > S->Height) w->wh = S->Height;
  w->wx = x - v->BorderLeft; w->wy = y - v->BorderTop;
  if (w->wx + w->ww > S->Width) w->wx = S->Width - w->ww;   // (older systems keep a window on the screen, and refuse the call else)
  if (w->wy + w->wh > S->Height) w->wy = S->Height - w->wh;
  if (w->wx < 0) w->wx = 0;
  if (w->wy < 0) w->wy = 0;
  if (v->LeftEdge == w->wx && v->TopEdge == w->wy && v->Width == w->ww && v->Height == w->wh) return;
  w->late = 6;
  ChangeWindowBox(v, w->wx, w->wy, w->ww, w->wh);
}
void host_limits(HostWindow *w, bool resizable, int a, int b, int c, int d) { w->resizable = resizable; w->minw = a; w->minh = b; w->maxw = c; w->maxh = d; limits(w); }
void host_title(HostWindow *w, const char *t) {
  std::string n = local(t, strlen(t));
  if (n == w->title) return;
  if (w->border) SetWindowTitles(w->win, (STRPTR)n.c_str(), (STRPTR)~0UL);
  w->title.swap(n);   // (the window points to the text: swapped, both stay where they are)
  if (w->border) SetWindowTitles(w->win, (STRPTR)w->title.c_str(), (STRPTR)~0UL);
}
void host_raise(HostWindow *w, bool activate) { WindowToFront(w->win); if (activate) ActivateWindow(w->win); }
void host_iconify(HostWindow *w) { WindowToBack(w->win); }
void host_uncover(HostWindow *w) {
  if (!w->win->WLayer) return;
  bool covered = false;
  LockLayerInfo(&S->LayerInfo);
  for (struct Layer *l = w->win->WLayer->front; l; l = l->front) {
    struct Window *o = (struct Window *)l->Window;
    if (l == S->BarLayer) continue;
    if (!o || find(o)) { covered = false; break; }   // a menu, or a window of ours
    if (o->LeftEdge < w->win->LeftEdge + w->win->Width && w->win->LeftEdge < o->LeftEdge + o->Width && o->TopEdge < w->win->TopEdge + w->win->Height &&
        w->win->TopEdge < o->TopEdge + o->Height) covered = true;
  }
  UnlockLayerInfo(&S->LayerInfo);
  if (covered) WindowToFront(w->win);
}

void host_blit(HostWindow *w, const uint32_t *p, int stride, int x, int y, int cw, int ch) {
  struct Window *v = w->win;
  const int iw = v->Width - v->BorderLeft - v->BorderRight, ih = v->Height - v->BorderTop - v->BorderBottom;
  if (x + cw > iw) cw = iw - x;   // the window may be smaller by now
  if (y + ch > ih) ch = ih - y;
  if (cw < 1 || ch < 1) return;
#ifdef __amigaos4__
  BltBitMapTags(BLITA_Source, (IPTR)(p + (long)y * stride + x), BLITA_SrcType, BLITT_ARGB32, BLITA_SrcBytesPerRow, stride * 4, BLITA_Dest, (IPTR)v->RPort,
                BLITA_DestType, BLITT_RASTPORT, BLITA_DestX, v->BorderLeft + x, BLITA_DestY, v->BorderTop + y, BLITA_Width, cw, BLITA_Height, ch, TAG_DONE);
#elif defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
  static std::vector<uint32_t> t;   // the format is A, R, G, B in memory
  const int rows = 64;
  t.resize((size_t)cw * rows);
  for (int done = 0; done < ch; done += rows) {
    const int n = ch - done < rows ? ch - done : rows;
    for (int j = 0; j < n; ++j) {
      const uint32_t *s = p + (long)(y + done + j) * stride + x;
      uint32_t *d = &t[(size_t)j * cw];
      for (int i = 0; i < cw; ++i) d[i] = __builtin_bswap32(s[i] | 0xFF000000u);
    }
    WritePixelArray(&t[0], 0, 0, cw * 4, v->RPort, v->BorderLeft + x, v->BorderTop + y + done, cw, n, RECTFMT_ARGB);
  }
#else
  WritePixelArray((APTR)(p + (long)y * stride + x), 0, 0, stride * 4, v->RPort, v->BorderLeft + x, v->BorderTop + y, cw, ch, RECTFMT_ARGB);
#endif
}
void host_cursor(HostWindow *, int) {}
bool host_mouse(int &x, int &y) { x = S->MouseX; y = S->MouseY; return true; }
void host_beep() { DisplayBeep(S); }

#define ID_FTXT_ MAKE_ID('F', 'T', 'X', 'T')
#define ID_CHRS_ MAKE_ID('C', 'H', 'R', 'S')
void host_copy(const char *s, int n) {
  const std::string t = local(s, n);
  struct IFFHandle *f = AllocIFF();
  if (!f) return;
  f->iff_Stream = (IPTR)OpenClipboard(PRIMARY_CLIP);
  if (f->iff_Stream) {
    InitIFFasClip(f);
    if (OpenIFF(f, IFFF_WRITE) == 0) {
      if (PushChunk(f, ID_FTXT_, ID_FORM, IFFSIZE_UNKNOWN) == 0 && PushChunk(f, 0, ID_CHRS_, IFFSIZE_UNKNOWN) == 0) { WriteChunkBytes(f, (APTR)t.data(), t.size()); PopChunk(f); PopChunk(f); }
      CloseIFF(f);
    }
    CloseClipboard((struct ClipboardHandle *)f->iff_Stream);
  }
  FreeIFF(f);
}
char *host_paste(int &n) {
  std::string t;
  struct IFFHandle *f = AllocIFF();
  if (!f) return 0;
  f->iff_Stream = (IPTR)OpenClipboard(PRIMARY_CLIP);
  if (f->iff_Stream) {
    InitIFFasClip(f);
    if (OpenIFF(f, IFFF_READ) == 0) {
      if (StopChunk(f, ID_FTXT_, ID_CHRS_) == 0)
        while (ParseIFF(f, IFFPARSE_SCAN) == 0) { char b[512]; for (LONG k; (k = ReadChunkBytes(f, b, sizeof b)) > 0;) t.append(b, k); }
      CloseIFF(f);
    }
    CloseClipboard((struct ClipboardHandle *)f->iff_Stream);
  }
  FreeIFF(f);
  if (t.empty()) return 0;
  t = utf8(t.data(), t.size());
  n = (int)t.size();
  char *r = (char *)malloc(n + 1);
  if (r) memcpy(r, t.c_str(), n + 1);
  return r;
}
void host_ring(bool lock) { if (lock) ObtainSemaphore(&g_ring.s); else ReleaseSemaphore(&g_ring.s); }
void host_awake() { if (g_task && g_awake != -1) Signal(g_task, 1UL << g_awake); }
void host_volumes(std::vector<std::string> &v) {
  struct DosList *l = LockDosList(LDF_VOLUMES | LDF_READ);
  while ((l = NextDosEntry(l, LDF_VOLUMES)) != 0) {
#ifdef __AROS__
    const char *s = (const char *)AROS_BSTR_ADDR(l->dol_Name);
    const size_t n = AROS_BSTR_strlen(l->dol_Name);
#else
    const char *s = (const char *)BADDR(l->dol_Name) + 1;
    const size_t n = (unsigned char)s[-1];
#endif
    v.push_back(utf8(s, n) + ":/");
  }
  UnLockDosList(LDF_VOLUMES | LDF_READ);
  std::sort(v.begin(), v.end());
}
bool host_pending() { return g_port && !IsListEmpty(&g_port->mp_MsgList); }

bool host_wait(double t) {
  bool any = all_messages();
  if (any || t <= 0) return any;
  const ULONG timer = 1UL << g_timerPort->mp_SigBit, wake = 1UL << g_awake;
  const bool limited = t < 1e6;
  if (limited) {
    if (t < 0.02) t = 0.02;
#ifdef __amigaos4__
    g_timer->Request.io_Command = TR_ADDREQUEST;
    g_timer->Time.Seconds = (ULONG)t;
    g_timer->Time.Microseconds = (ULONG)((t - (ULONG)t) * 1e6);
#else
    g_timer->tr_node.io_Command = TR_ADDREQUEST;
    g_timer->tr_time.tv_secs = (ULONG)t;
    g_timer->tr_time.tv_micro = (ULONG)((t - (ULONG)t) * 1e6);
#endif
    SendIO((struct IORequest *)g_timer);
  }
  const ULONG got = Wait(1UL << g_port->mp_SigBit | (g_app ? 1UL << g_app->mp_SigBit : 0) | wake | SIGBREAKF_CTRL_C | (limited ? timer : 0));
  if (limited) {
    if (!CheckIO((struct IORequest *)g_timer)) AbortIO((struct IORequest *)g_timer);
    WaitIO((struct IORequest *)g_timer);
    SetSignal(0, timer);
  }
  if (got & SIGBREAKF_CTRL_C) for (size_t i = 0; i < W.size(); ++i) if (!W[i]->popup) { E->close(W[i]->owner); break; }   // the oldest: the main window
  any = all_messages();
  return any || (got & (wake | SIGBREAKF_CTRL_C));
}
