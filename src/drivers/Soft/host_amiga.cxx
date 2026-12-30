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
#include <graphics/regions.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <intuition/pointerclass.h>
#ifdef __MORPHOS__
#include <intuition/extensions.h>
#endif
#include <libraries/gadtools.h>
#include <libraries/iffparse.h>
#include <libraries/locale.h>
#include <workbench/icon.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <proto/icon.h>
#include <proto/iffparse.h>
#include <proto/intuition.h>
#include <proto/keymap.h>
#include <proto/layers.h>
#include <proto/locale.h>
#ifndef __amigaos4__
#include <proto/openurl.h>
#endif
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

#ifdef __amigaos4__
#define GetProgramName GetCliProgramName
#endif

// ---- a large stack for every program with FLTK
#define FLTK_STACK 1048576
#if defined(__amigaos4__)
static const char __attribute__((used)) stack_cookie[] = "$STACK: 1048576";
#elif defined(__MORPHOS__)
// Not a weak symbol: that of the start-up code is one too, and the linker takes the one it meets first. The program would run on the 32 KB
// of the Shell and write over the memory of others.
extern "C" { ULONG __stack = FLTK_STACK; }
#elif defined(__AROS__)
// AROS gives 40 KB and stops no program that needs more. So the start-up code, with everything after it, runs on another stack, if this one is too small.
extern "C" void ___startup_entries_next(struct ExecBase *SysBase);
#include <aros/startup.h>
#include <aros/symbolsets.h>
extern "C" {
static void stack_entry(struct ExecBase *SysBase) { ___startup_entries_next(SysBase); }
static void stack_startup(struct ExecBase *SysBase) {
  struct Task *t = FindTask(0);
  APTR p = (IPTR)t->tc_SPUpper - (IPTR)t->tc_SPLower >= FLTK_STACK ? 0 : AllocMem(FLTK_STACK, MEMF_ANY);
  if (!p) { ___startup_entries_next(SysBase); return; }
  struct StackSwapStruct s;
  struct StackSwapArgs a;
  s.stk_Lower = p;
  s.stk_Upper = (__typeof__(s.stk_Upper))((IPTR)p + FLTK_STACK);
  s.stk_Pointer = (APTR)s.stk_Upper;
  a.Args[0] = (IPTR)SysBase;
  NewStackSwap(&s, (APTR)stack_entry, &a);
  FreeMem(p, FLTK_STACK);
}
ADD2SET(stack_startup, PROGRAM_ENTRIES, -60);
}
#endif

// ---- letters: ISO 8859-1, or 8859-2 when the language of the system has it. A program can put functions of its own here.
static const unsigned short LATIN2[96] = {
  0xA0, 0x104, 0x2D8, 0x141, 0xA4, 0x13D, 0x15A, 0xA7, 0xA8, 0x160, 0x15E, 0x164, 0x179, 0xAD, 0x17D, 0x17B,
  0xB0, 0x105, 0x2DB, 0x142, 0xB4, 0x13E, 0x15B, 0x2C7, 0xB8, 0x161, 0x15F, 0x165, 0x17A, 0x2DD, 0x17E, 0x17C,
  0x154, 0xC1, 0xC2, 0x102, 0xC4, 0x139, 0x106, 0xC7, 0x10C, 0xC9, 0x118, 0xCB, 0x11A, 0xCD, 0xCE, 0x10E,
  0x110, 0x143, 0x147, 0xD3, 0xD4, 0x150, 0xD6, 0xD7, 0x158, 0x16E, 0xDA, 0x170, 0xDC, 0xDD, 0x162, 0xDF,
  0x155, 0xE1, 0xE2, 0x103, 0xE4, 0x13A, 0x107, 0xE7, 0x10D, 0xE9, 0x119, 0xEB, 0x11B, 0xED, 0xEE, 0x10F,
  0x111, 0x144, 0x148, 0xF3, 0xF4, 0x151, 0xF6, 0xF7, 0x159, 0x16F, 0xFA, 0x171, 0xFC, 0xFD, 0x163, 0x2D9};
static unsigned latin2_unicode(unsigned char c) { return c < 0xA0 ? c : LATIN2[c - 0xA0]; }
static int latin2_byte(unsigned u) {
  if (u < 0x80) return (int)u;
  for (int i = 0; i < 96; ++i) if (LATIN2[i] == u) return 0xA0 + i;
  return -1;
}
unsigned (*host_unicode)(unsigned char) = 0;
int (*host_byte)(unsigned) = 0;
std::string host_pubscreen;

struct HostWindow {
  struct Window *win;      // 0 while it is an icon
  struct AppWindow *app;
  struct AppIcon *icon;
  int x, y, cw, ch;        // where it was before that: the outside corner, the inside
  int bl, bt, br, bb;      // its border
  int cursor;
  void *owner;
  bool border, popup, resizable, changed;
  std::string title;
  int wx, wy, ww, wh;      // where the program wants it (outside); until it is there, what the system says about it is old
  int late;                // how often that was not so
  int minw, minh, maxw, maxh;
  int round;               // the radius of its corners
  struct Region *shape;    // for these, made for a window of the size sw, sh
  int sw, sh;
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
struct Menu *g_menu = 0;        // of all windows but popups
std::vector<std::string> g_texts;   // that these menus use
// MorphOS has a process of its own that reads the menus of the windows, and was seen to crash in an entry whose memory had been used again: so menus
// that no window has any more are kept for a while.
struct OldMenu { struct Menu *m; std::vector<std::string> texts; ULONG since; };
std::vector<OldMenu> g_old;
ULONG seconds() { struct DateStamp d; DateStamp(&d); return (ULONG)d.ds_Days * 86400 + d.ds_Minute * 60 + d.ds_Tick / 50; }
void free_old_menus(ULONG age) {
  for (size_t i = 0; i < g_old.size();)
    if (seconds() - g_old[i].since >= age) { FreeMenus(g_old[i].m); g_old.erase(g_old.begin() + i); } else ++i;
}
void retire_menu() {
  if (!g_menu) return;
  OldMenu o;
  o.m = g_menu; o.since = seconds();
  g_old.push_back(o);
  g_old.back().texts.swap(g_texts);
  g_menu = 0;
}
struct DiskObject *g_picture = 0;   // of the icons: that of the program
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
  if (!w->win) return;
  const int bw = w->win->BorderLeft + w->win->BorderRight, bh = w->win->BorderTop + w->win->BorderBottom;
  if (w->resizable) WindowLimits(w->win, w->minw + bw, w->minh + bh, w->maxw ? w->maxw + bw : ~0, w->maxh ? w->maxh + bh : ~0);
  else WindowLimits(w->win, 1, 1, ~0, ~0);   // (it has no gadget for that; the program itself may change its size)
}

// The right button: over a window it is the program's, elsewhere the active window's menus open with it. Intuition decides when the button goes down,
// so this is set while the mouse moves.
void right_button(int x, int y) {
  struct Window *a = g_active ? g_active->win : 0;
  if (!g_menu || !a) return;
  HostWindow *o = at(x, y);
  const bool ours = E->wants_right(o ? o->owner : 0, x, y);
  if (ours == ((a->Flags & WFLG_RMBTRAP) != 0)) return;
#ifdef __amigaos4__
  SetWindowAttrs(a, WA_RMBTrap, ours, TAG_DONE);
#else
  Forbid();
  if (ours) a->Flags |= WFLG_RMBTRAP; else a->Flags &= ~WFLG_RMBTRAP;
  Permit();
#endif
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
      right_button(x, y);
      break;
    case IDCMP_MENUPICK: {   // several can be chosen at once, with the left button
      std::vector<int> chosen;
      for (UWORD n = im->Code; n != MENUNULL && g_menu && chosen.size() < 100;) {
        struct MenuItem *i = ItemAddress(g_menu, n);
        if (!i) break;
        chosen.push_back((int)(IPTR)GTMENUITEM_USERDATA(i) - 1);
        n = i->NextSelect;
      }
      for (size_t i = 0; i < chosen.size(); ++i) if (chosen[i] >= 0) { E->menu(chosen[i]); if (i + 1 < chosen.size() && !g_menu) break; }
      break;
    }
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

void from_icon(HostWindow *w);
bool make_round(HostWindow *w);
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
  if (moved) { HostWindow *o = at(mx, my); E->move(o ? o->owner : 0, mx, my, ms); right_button(mx, my); }
  for (size_t i = 0; i < W.size(); ++i) {
    HostWindow *w = W[i];
    if (!w->changed || !w->win) continue;
    w->changed = false;
    struct Window *v = w->win;
    if (w->round && make_round(w)) E->expose(w->owner, 0, 0, v->Width, v->Height);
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
      files += std::string(b) + "\n";   // a name stays as the system has it: it is to be opened
    }
    void *o = (void *)m->am_UserData;
    const int x = m->am_MouseX, y = m->am_MouseY;
    ReplyMsg((struct Message *)m);
    any = true;
    for (size_t i = 0; i < W.size(); ++i) {
      HostWindow *w = W[i];
      if (w->owner != o) continue;
      const bool icon = w->icon != 0;
      if (icon) from_icon(w);   // a double click on it, or something dropped on it
      if (!files.empty() && w->win) E->dropped(o, w->win->LeftEdge + (icon ? w->win->Width / 2 : x), w->win->TopEdge + (icon ? w->win->Height / 2 : y), files.c_str());
      break;
    }
  }
  return any;
}
}  // namespace

bool host_open(HostEvents *to) {
  E = to;
  g_task = FindTask(0);
  S = host_pubscreen.empty() ? 0 : LockPubScreen((STRPTR)host_pubscreen.c_str());
  if (!S) S = LockPubScreen(0);
  if (!host_unicode && !host_byte)
    if (struct Locale *l = OpenLocale(0)) {
      if (l->loc_CodeSet == 5) { host_unicode = latin2_unicode; host_byte = latin2_byte; }
      CloseLocale(l);
    }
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
#ifdef __AROS__
static void free_shapes();
#endif
void host_close() {
  const bool menus = g_menu || !g_old.empty();
  while (!W.empty()) host_destroy(W.back());
  retire_menu();
  if (menus) Delay(10);   // (see OldMenu)
  free_old_menus(0);
  if (g_timerOpen) CloseDevice((struct IORequest *)g_timer);
  if (g_timer) DeleteIORequest((struct IORequest *)g_timer);
  if (g_timerPort) DeleteMsgPort(g_timerPort);
  if (g_app) DeleteMsgPort(g_app);
  if (g_port) DeleteMsgPort(g_port);
  const BYTE a = g_awake;
  g_awake = -1;
  if (a != -1) FreeSignal(a);
  if (g_picture) FreeDiskObject(g_picture);
  g_picture = 0;
  if (S) UnlockPubScreen(0, S);
#ifdef __AROS__
  free_shapes();
#endif
  g_timerOpen = false; g_timer = 0; g_timerPort = g_app = g_port = 0; S = 0;
}
void host_screen(HostScreen &s) {
  s.w = S->Width; s.h = S->Height;
  s.work_x = 0; s.work_y = S->BarHeight + 1;   // below the title bar of the screen
  s.work_w = s.w; s.work_h = s.h - s.work_y;
}

bool host_menu(const std::vector<HostMenuItem> &m) {
  static const struct { const char *utf8, *plain; } SIGNS[] = {{"\xE2\x80\xA6", "..."}, {"\xE2\x86\x92", "->"}, {"\xE2\x80\x99", "'"}, {"\xE2\x80\x9C", "\""}, {"\xE2\x80\x9D", "\""}, {"\xE2\x80\xBA", ">"}, {"\xE2\x80\xA2", "*"}};
  std::vector<std::string> t(m.size() * 2);
  for (size_t i = 0; i < m.size(); ++i) {
    std::string s = m[i].text;
    for (size_t k = 0; k < sizeof SIGNS / sizeof SIGNS[0]; ++k)
      for (size_t p; (p = s.find(SIGNS[k].utf8)) != std::string::npos;) s.replace(p, strlen(SIGNS[k].utf8), SIGNS[k].plain);
    t[2 * i] = local(s.c_str(), s.size());
    t[2 * i + 1] = local(m[i].key.c_str(), m[i].key.size());
  }
  std::vector<struct NewMenu> n;
  struct NewMenu e;
  int menus = 0, items = 0, subs = 0;
  for (size_t i = 0; i < m.size(); ++i) {   // Intuition's numbers hold 31 menus, 63 entries (lines too) and 31 beside each
    const int l = m[i].level;
    if (l == 0) { if (++menus > 31) break; items = 0; }
    if (l == 1) { if (++items > 63) continue; subs = 0; }
    if (l == 2 && (items > 63 || ++subs > 31)) continue;
    memset(&e, 0, sizeof e);
    e.nm_Type = l == 0 ? NM_TITLE : l == 1 ? NM_ITEM : NM_SUB;
    e.nm_Label = (__typeof__(e.nm_Label))t[2 * i].c_str();
    if (l && !t[2 * i + 1].empty() && !(i + 1 < m.size() && m[i + 1].level > l)) { e.nm_CommKey = (__typeof__(e.nm_CommKey))t[2 * i + 1].c_str(); e.nm_Flags |= NM_COMMANDSTRING; }
    if (!m[i].enabled) e.nm_Flags |= l ? NM_ITEMDISABLED : NM_MENUDISABLED;
    if (l && m[i].check) e.nm_Flags |= CHECKIT | (m[i].ticked ? CHECKED : 0);
    e.nm_UserData = (APTR)(IPTR)(i + 1);
    n.push_back(e);
    // the line comes after everything that belongs to this entry
    size_t after = i + 1;
    while (after < m.size() && m[after].level > l) ++after;
    if (l && after < m.size() && m[after].level == l) {
      bool line = m[i].line;
      if (line && after == i + 1) { e.nm_Label = NM_BARLABEL; e.nm_CommKey = 0; e.nm_Flags = 0; e.nm_UserData = 0; n.push_back(e); if (l == 1) ++items; else ++subs; }
    }
    if (l == 2 && i + 1 < m.size() && m[i + 1].level == 1) {   // the end of what stands beside an entry
      size_t p = i;
      while (p > 0 && m[p].level == 2) --p;
      if (m[p].line) { e.nm_Type = NM_ITEM; e.nm_Label = NM_BARLABEL; e.nm_CommKey = 0; e.nm_Flags = 0; e.nm_UserData = 0; n.push_back(e); ++items; }
    }
  }
  memset(&e, 0, sizeof e);
  e.nm_Type = NM_END;
  n.push_back(e);

  struct Menu *was = g_menu, *now = 0;
  if (!m.empty()) {
    now = CreateMenus(&n[0], TAG_DONE);
    APTR look = now ? GetVisualInfo(S, TAG_DONE) : 0;
    const bool ok = look && LayoutMenus(now, look, GTMN_NewLookMenus, TRUE, TAG_DONE);
    if (look) FreeVisualInfo(look);
    if (!ok) { if (now) FreeMenus(now); return false; }
  }
  for (size_t i = 0; i < W.size(); ++i) if (W[i]->win && !W[i]->popup && was) ClearMenuStrip(W[i]->win);
  retire_menu();
  g_menu = now;
  g_texts.swap(t);
  for (size_t i = 0; i < W.size(); ++i) if (W[i]->win && !W[i]->popup && now) SetMenuStrip(W[i]->win, now);
  free_old_menus(60);
  int x, y;
  if (now && g_active && g_active->win && host_mouse(x, y)) right_button(x, y);
  return true;
}

// Who has a screen with small pixels has chosen a large font for it. In steps of a quarter; the environment variable FLTK_SCALING_FACTOR multiplies this
float host_scale() {
  const int f = S->Font->ta_YSize;
  if (f < 19) return 1;
  const float s = (int)(f / 15.f * 4 + 0.5f) / 4.f;
  return s > 4 ? 4 : s;
}

// ---- round corners: each system has a call of its own for that. The region stays ours, and is freed when the window has it no more.
namespace {
void set_shape(HostWindow *w, struct Region *r) {
  struct Region *was = w->shape;
#if defined(__amigaos4__)
  SetWindowAttrs(w->win, WA_ShapeRegion, (ULONG)r, TAG_DONE);
#elif defined(__MORPHOS__)
  struct TagItem tags[] = {{TRANSPCONTROL_REGION, (ULONG)r}, {TAG_DONE, 0}};
  TransparencyControl(w->win, TRANSPCONTROLMETHOD_INSTALLREGION, tags);
#else
  ChangeWindowShape(w->win, r, 0);
#endif
  w->shape = r;
  if (was) DisposeRegion(was);
}
void add_rect(struct Region *r, int x, int y, int x2, int y2) {
  struct Rectangle q;
  q.MinX = x; q.MinY = y; q.MaxX = x2; q.MaxY = y2;
  if (x2 >= x && y2 >= y) OrRectRegion(r, &q);
}
// true: it is another shape now, and what was covered before has to be drawn
bool make_round(HostWindow *w) {
  if (!w->win) return false;
  const int W1 = w->win->Width, H1 = w->win->Height, r = W1 >= 2 * w->round && H1 >= 2 * w->round ? w->round : 0;
  if (!r) { if (!w->shape) return false; set_shape(w, 0); return true; }
  if (w->shape && w->sw == W1 && w->sh == H1) return false;
  struct Region *g = NewRegion();
  if (!g) return false;
#ifndef __MORPHOS__   // (there it is what is left out)
  add_rect(g, 0, r, W1 - 1, H1 - 1 - r);
#endif
  for (int i = 0; i < r; ++i) {
    const double t = r - i - 0.5;
    int in = 0;
    while (in < r && (r - in - 0.5) * (r - in - 0.5) + t * t > (double)r * r) ++in;
    const int low = H1 - 1 - i;
#ifdef __MORPHOS__
    add_rect(g, 0, i, in - 1, i); add_rect(g, W1 - in, i, W1 - 1, i);
    add_rect(g, 0, low, in - 1, low); add_rect(g, W1 - in, low, W1 - 1, low);
#else
    add_rect(g, in, i, W1 - 1 - in, i); add_rect(g, in, low, W1 - 1 - in, low);
#endif
  }
  w->sw = W1; w->sh = H1;
  set_shape(w, g);
  return true;
}
}  // namespace
bool host_round(HostWindow *w, int radius) {
  const bool other = w->round != radius;
  w->round = radius;
  if (other && w->shape) w->sw = -1;
  return make_round(w);
}

namespace {
bool open_window(HostWindow *w, int left, int top, int iw, int ih, bool activate) {
  const bool size = w->border && w->resizable;
  // A window that does not fit is refused by some systems: the second time it is moved, and made smaller if it has to be
  for (int fit = 0; fit < 2 && !w->win; ++fit)
    w->win = OpenWindowTags(0, WA_PubScreen, (IPTR)S, WA_Left, left, WA_Top, top < 0 ? 0 : top, WA_InnerWidth, iw, WA_InnerHeight, ih,
                          w->border ? WA_Title : TAG_IGNORE, (IPTR)w->title.c_str(), WA_DragBar, w->border, WA_DepthGadget, w->border, WA_CloseGadget, w->border,
                          WA_SizeGadget, size, size ? WA_SizeBBottom : TAG_IGNORE, TRUE, WA_Borderless, !w->border, WA_Activate, activate, WA_SimpleRefresh, TRUE,
                          WA_BackFill, (IPTR)LAYERS_NOBACKFILL, WA_ReportMouse, TRUE, WA_RMBTrap, TRUE, WA_AutoAdjust, fit, WA_IDCMP, 0, TAG_DONE);
  if (!w->win) return false;
  w->bl = w->win->BorderLeft; w->bt = w->win->BorderTop; w->br = w->win->BorderRight; w->bb = w->win->BorderBottom;
  w->win->UserPort = g_port;
  ModifyIDCMP(w->win, IDCMP_CLOSEWINDOW | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_RAWKEY | IDCMP_ACTIVEWINDOW | IDCMP_INACTIVEWINDOW | IDCMP_NEWSIZE | IDCMP_CHANGEWINDOW |
                          IDCMP_REFRESHWINDOW | IDCMP_MENUPICK);
  if (g_menu && !w->popup) SetMenuStrip(w->win, g_menu);
  limits(w);
  if (!w->popup && g_app) w->app = AddAppWindowA(0, (IPTR)w->owner, w->win, g_app, 0);
  make_round(w);   // (it was an icon)
  return true;
}
void close_window(HostWindow *w) {
  if (!w->win) return;
  if (w->app) RemoveAppWindow(w->app);
  w->app = 0;
  if (g_menu && !w->popup) ClearMenuStrip(w->win);
  if (w->shape) set_shape(w, 0);
  // the port belongs to all the windows: the messages of this one are taken out, and it is given back without one
  Forbid();
  for (struct Node *n = g_port->mp_MsgList.lh_Head, *next; (next = n->ln_Succ) != 0; n = next)
    if (((struct IntuiMessage *)n)->IDCMPWindow == w->win) { Remove(n); ReplyMsg((struct Message *)n); }
  w->win->UserPort = 0;
  ModifyIDCMP(w->win, 0);
  Permit();
  CloseWindow(w->win);
  w->win = 0;
}

void remove_icon(HostWindow *w) { if (w->icon) RemoveAppIcon(w->icon); w->icon = 0; }
bool add_icon(HostWindow *w) {
  if (!g_app) return false;
  if (!g_picture) {
    char name[128];
    const char *p = 0;
    if (Cli() && GetProgramName((STRPTR)name, sizeof name)) p = (const char *)FilePart((STRPTR)name); else p = ((struct Task *)FindTask(0))->tc_Node.ln_Name;
    if (p && *p) g_picture = GetDiskObject((STRPTR)(std::string("PROGDIR:") + p).c_str());
    if (!g_picture) g_picture = GetDefDiskObject(WBTOOL);
    if (!g_picture) return false;
    g_picture->do_Type = 0;
    g_picture->do_CurrentX = g_picture->do_CurrentY = NO_ICON_POSITION;
  }
#ifdef __amigaos4__
  w->icon = AddAppIcon(0, (ULONG)w->owner, w->title.c_str(), g_app, 0, g_picture, TAG_DONE);
#elif defined(__MORPHOS__)
  w->icon = AddAppIconA(0, (ULONG)w->owner, (UBYTE *)w->title.c_str(), g_app, 0, g_picture, 0);
#else
  w->icon = AddAppIconA(0, (IPTR)w->owner, (STRPTR)w->title.c_str(), g_app, 0, g_picture, 0);
#endif
  return w->icon != 0;
}
void from_icon(HostWindow *w) {
  if (!w->icon) return;
  Delay(15);   // the button of the double click goes up first: a window that opens before that gets no clicks on AROS until one outside it
  if (!open_window(w, w->x, w->y, w->cw, w->ch, true)) { DisplayBeep(S); return; }   // (it stays an icon: too little memory now)
  remove_icon(w);
  g_active = w;
  const int c = w->cursor;
  w->cursor = 0;
  host_cursor(w, c);
  E->iconified(w->owner, false);
  E->expose(w->owner, 0, 0, w->cw, w->ch);
  E->focus(w->owner, true);
}
}  // namespace

HostWindow *host_create(const HostLook &l) {
  HostWindow *w = new HostWindow;
  w->win = 0; w->app = 0; w->icon = 0; w->cursor = 0; w->round = w->sw = w->sh = 0; w->shape = 0;
  w->owner = l.owner; w->border = l.border; w->popup = l.popup; w->resizable = l.resizable; w->changed = false; w->late = 0;
  w->minw = l.minw; w->minh = l.minh; w->maxw = l.maxw; w->maxh = l.maxh;
  w->title = local(l.title, strlen(l.title));
  const int left = l.border ? S->WBorLeft : 0, top = l.border ? S->WBorTop + S->Font->ta_YSize + 1 : 0;
  if (!open_window(w, l.x - left, l.y - top, l.w, l.h, !l.popup)) { delete w; return 0; }
  if (!l.popup && !g_active) g_active = w;
  W.push_back(w);
  return w;
}
void host_destroy(HostWindow *w) {
  for (size_t i = 0; i < W.size(); ++i) if (W[i] == w) { W.erase(W.begin() + i); break; }
  const bool active = g_active == w, popup = w->popup;
  if (active) g_active = 0;
  remove_icon(w);
  close_window(w);
  delete w;
  if (popup && g_active && g_active->win) ActivateWindow(g_active->win);
  else if (active) for (size_t i = W.size(); i-- > 0;) if (!W[i]->popup && W[i]->win) { ActivateWindow(W[i]->win); break; }
}
void host_frame(HostWindow *w, int &l, int &t, int &r, int &b) { l = w->bl; t = w->bt; r = w->br; b = w->bb; }
void host_place(HostWindow *w, int x, int y, int cw, int ch) {
  struct Window *v = w->win;
  if (!v) { w->x = x - w->bl; w->y = y - w->bt; w->cw = cw < 1 ? 1 : cw; w->ch = ch < 1 ? 1 : ch; return; }   // an icon: for later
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
  if (!w->win) { w->title.swap(n); return; }
  if (w->border) SetWindowTitles(w->win, (STRPTR)n.c_str(), (STRPTR)~0UL);
  w->title.swap(n);   // (the window points to the text: swapped, both stay where they are)
  if (w->border) SetWindowTitles(w->win, (STRPTR)w->title.c_str(), (STRPTR)~0UL);
}
void host_raise(HostWindow *w, bool activate) {
  if (w->icon) from_icon(w);
  if (!w->win) return;
  WindowToFront(w->win);
  if (activate) ActivateWindow(w->win);
}
void host_iconify(HostWindow *w) {   // to an icon on the Workbench; without a Workbench behind the other windows
  if (!w->win) return;
  if (w->popup || !add_icon(w)) { WindowToBack(w->win); return; }
  w->x = w->win->LeftEdge; w->y = w->win->TopEdge;
  w->cw = w->win->Width - w->bl - w->br; w->ch = w->win->Height - w->bt - w->bb;
  if (g_active == w) { g_active = 0; E->focus(w->owner, false); }
  close_window(w);
  E->iconified(w->owner, true);
}
void host_uncover(HostWindow *w) {
  if (!w->win || !w->win->WLayer) return;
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
  if (!v) return;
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

// ---- the pointer. The numbers are those of Fl_Cursor
#if defined(__amigaos4__) || defined(__MORPHOS__)
static int pointer_of(int c) {   // the system has them all
  switch (c) {
#ifdef __amigaos4__
    case 31: return POINTERTYPE_LINK;
    case 66: return POINTERTYPE_CROSS;
    case 76: return POINTERTYPE_BUSY;
    case 77: return POINTERTYPE_TEXT;
    case 47: return POINTERTYPE_HELP;
    case 27: return POINTERTYPE_HAND;
    case 78: return POINTERTYPE_NORTHSOUTHRESIZE;
    case 79: return POINTERTYPE_EASTWESTRESIZE;
    case 80: return POINTERTYPE_NORTHWESTSOUTHEASTRESIZE;
    case 81: return POINTERTYPE_NORTHEASTSOUTHWESTRESIZE;
    case 70: return POINTERTYPE_NORTHRESIZE;
    case 69: return POINTERTYPE_NORTHEASTRESIZE;
    case 49: return POINTERTYPE_EASTRESIZE;
    case 8: return POINTERTYPE_SOUTHEASTRESIZE;
    case 9: return POINTERTYPE_SOUTHRESIZE;
    case 7: return POINTERTYPE_SOUTHWESTRESIZE;
    case 36: return POINTERTYPE_WESTRESIZE;
    case 68: return POINTERTYPE_NORTHWESTRESIZE;
    case 255: return POINTERTYPE_NONE;
#else
    case 31: return POINTERTYPE_SELECTLINK;
    case 66: return POINTERTYPE_AIMING;
    case 76: return POINTERTYPE_BUSY;
    case 77: return POINTERTYPE_SELECTTEXT;
    case 47: return POINTERTYPE_HELP;
    case 27: return POINTERTYPE_MOVE;
    case 78: case 70: case 9: return POINTERTYPE_VERTICALRESIZE;
    case 79: case 49: case 36: return POINTERTYPE_HORIZONTALRESIZE;
    case 80: case 8: case 68: return POINTERTYPE_DIAGONALRESIZE1;
    case 81: case 69: case 7: return POINTERTYPE_DIAGONALRESIZE2;
    case 255: return POINTERTYPE_INVISIBLE;
#endif
    default: return POINTERTYPE_NORMAL;
  }
}
void host_cursor(HostWindow *w, int c) {
  if (c == w->cursor) return;
  w->cursor = c;
  if (w->win) SetWindowPointer(w->win, WA_PointerType, pointer_of(c), TAG_DONE);
}
#else
// AROS: drawn here. '#' is black, 'o' white; x, y is the spot that points
struct Drawn { int cursor, x, y; const char *rows; };
static const Drawn DRAWN[] = {
  {77, 3, 7, "ooo.ooo|o##o##o|oo#o#oo|..o#o..|..o#o..|..o#o..|..o#o..|..o#o..|..o#o..|..o#o..|..o#o..|..o#o..|oo#o#oo|o##o##o|ooo.ooo"},
  {66, 7, 7, "......ooo|......o#o|......o#o|......o#o|......o#o|......o#o|oooooooooooooo|o#####.#####o.|oooooooooooooo|......o#o|......o#o|......o#o|......o#o|......o#o|......ooo"},
  {31, 4, 0, "...oo.......|..o##o......|..o##o......|..o##o......|..o##ooo....|..o##o##ooo.|..o##o##o##o|oo.o########|o##o########|o###########|.o##########|.o#########o|..o########o|..o########o|...oooooooo."},
  {78, 4, 7, "....o....|...o#o...|..o###o..|.o#####o.|o###.###o|oo.o#o.oo|...o#o...|...o#o...|...o#o...|oo.o#o.oo|o###.###o|.o#####o.|..o###o..|...o#o...|....o...."},
  {79, 7, 4, "....oo...oo....|...o#o...o#o...|..o##o...o##o..|.o###ooooo###o.|o####.....####o|.o###ooooo###o.|..o##o...o##o..|...o#o...o#o...|....oo...oo...."},
  {80, 6, 6, "ooooooo......|o#####o......|o####o.......|o####oo......|o##o#o#o.....|o#o.o###o....|oo...o###o.oo|....o###o.o#o|.....o#o#o##o|......oo####o|.......o####o|......o#####o|......ooooooo"},
  {81, 6, 6, "......ooooooo|......o#####o|.......o####o|......oo####o|.....o#o#o##o|....o###o.o#o|oo.o###o...oo|o#o.###o.....|o##o#o#o.....|o####oo......|o####o.......|o#####o......|ooooooo......"},
  {27, 7, 7, ".......o.......|......o#o......|.....o###o.....|......o#o......|......o#o......|..o...o#o...o..|.o#oooo#oooo#o.|o#############o|.o#oooo#oooo#o.|..o...o#o...o..|......o#o......|......o#o......|.....o###o.....|......o#o......|.......o......."},
  {47, 0, 0, "oo......ooooo.|o#o....o#####o|o##o..o##ooo##o|o###o.o##o.o##o|o####oooooo##o|o#####o.o###o|o######o##oo|o#######ooo|o#####ooo##o|o##o##oo##o|o#o.o##oooo|oo..o##o|.....ooo"},
  {76, 6, 7, "ooooooooooooo|o###########o|oo#ooooooo#oo|.o#ooooooo#o.|.oo#ooooo#oo.|..oo#ooo#oo..|...oo#o#oo...|....o#o#o....|...oo#o#oo...|..oo#oo#o#o..|.oo#ooo#oo#o.|.o#oo###oo#o.|oo#o#####o#oo|o###########o|ooooooooooooo"},
  {255, 0, 0, "."},
};
static struct { Object *o; struct BitMap *b; } g_shape[sizeof DRAWN / sizeof DRAWN[0]];
static void free_shapes() {
  for (size_t i = 0; i < sizeof DRAWN / sizeof DRAWN[0]; ++i) {
    if (g_shape[i].o) DisposeObject(g_shape[i].o);
    if (g_shape[i].b) FreeBitMap(g_shape[i].b);
    g_shape[i].o = 0;
    g_shape[i].b = 0;
  }
}
static Object *shape(size_t i) {
  if (g_shape[i].o) return g_shape[i].o;
  const Drawn &d = DRAWN[i];
  ULONG a[16 * 16] = {0};
  int row = 0, col = 0;
  for (const char *p = d.rows; *p; ++p) {
    if (*p == '|') { ++row; col = 0; continue; }
    a[row * 16 + col++] = *p == 'o' ? 0xffffffff : *p == '#' ? AROS_LONG2BE(0xff000000) : 0;
  }
  struct BitMap *b = AllocBitMap(16, 16, 32, BMF_CLEAR | BMF_SPECIALFMT | SHIFT_PIXFMT(PIXFMT_ARGB32), 0);
  if (!b) return 0;
  struct RastPort r;
  InitRastPort(&r);
  r.BitMap = b;
  WritePixelArray(a, 0, 0, 16 * 4, &r, 0, 0, 16, 16, RECTFMT_RAW);   // A, R, G, B in memory
  struct TagItem tags[] = {{POINTERA_BitMap, (IPTR)b}, {POINTERA_XOffset, (IPTR)-d.x}, {POINTERA_YOffset, (IPTR)-d.y}, {POINTERA_WordWidth, 1},
                           {POINTERA_XResolution, POINTERXRESN_SCREENRES}, {POINTERA_YResolution, POINTERYRESN_SCREENRES}, {TAG_DONE, 0}};
  Object *o = (Object *)NewObjectA(0, (UBYTE *)"pointerclass", tags);
  if (!o) { FreeBitMap(b); return 0; }
  g_shape[i].o = o;
  g_shape[i].b = b;
  return o;
}
void host_cursor(HostWindow *w, int c) {
  if (c == w->cursor) return;
  w->cursor = c;
  if (!w->win) return;
  switch (c) { case 70: case 9: c = 78; break; case 49: case 36: c = 79; break; case 8: case 68: c = 80; break; case 69: case 7: c = 81; break; }
  Object *o = 0;
  for (size_t i = 0; i < sizeof DRAWN / sizeof DRAWN[0]; ++i) if (DRAWN[i].cursor == c) o = shape(i);
  struct TagItem tags[] = {{WA_Pointer, (IPTR)o}, {TAG_DONE, 0}};   // 0: the normal one
  SetWindowPointerA(w->win, tags);
}
#endif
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
static Ring g_all;
static bool g_shared = false;   // the program uses Fl::lock()
void host_lock(bool lock) { if (lock) { ObtainSemaphore(&g_all.s); g_shared = true; } else ReleaseSemaphore(&g_all.s); }
static void others(bool now) { if (g_shared) { if (now) ReleaseSemaphore(&g_all.s); else ObtainSemaphore(&g_all.s); } }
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
  if (any || t <= 0) { others(true); others(false); return any; }   // (semaphores go to who waited first)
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
  others(true);
  const ULONG got = Wait(1UL << g_port->mp_SigBit | (g_app ? 1UL << g_app->mp_SigBit : 0) | wake | SIGBREAKF_CTRL_C | (limited ? timer : 0));
  others(false);
  if (limited) {
    if (!CheckIO((struct IORequest *)g_timer)) AbortIO((struct IORequest *)g_timer);
    WaitIO((struct IORequest *)g_timer);
    SetSignal(0, timer);
  }
  if (got & SIGBREAKF_CTRL_C) for (size_t i = 0; i < W.size(); ++i) if (!W[i]->popup) { E->close(W[i]->owner); break; }   // the oldest: the main window
  any = all_messages();
  return any || (got & (wake | SIGBREAKF_CTRL_C));
}

void host_args(void *startup, std::vector<std::string> &v) {
  struct WBStartup *m = (struct WBStartup *)startup;
  for (int i = 0; i < m->sm_NumArgs; ++i) {
    const struct WBArg &w = m->sm_ArgList[i];
    char b[1024] = "";
    if (i && w.wa_Lock) NameFromLock(w.wa_Lock, (STRPTR)b, sizeof b);
    AddPart((STRPTR)b, (STRPTR)w.wa_Name, sizeof b);
    v.push_back(b);
  }
}

#ifndef __amigaos4__
struct Library *OpenURLBase = 0;
#endif
bool host_open_uri(const char *uri) {
#ifdef __amigaos4__
  BPTR f = Open((std::string("URL:") + uri).c_str(), MODE_OLDFILE);   // AmigaOS has a handler for it, with settings in Prefs
  if (f) Close(f);
  return f != 0;
#else
  if (!(OpenURLBase = OpenLibrary((STRPTR)"openurl.library", 1))) return false;
  struct TagItem tags[] = {{TAG_DONE, 0}};
  const bool done = URL_OpenA((STRPTR)uri, tags);
  CloseLibrary(OpenURLBase);
  OpenURLBase = 0;
  return done;
#endif
}

#ifdef __MORPHOS__
int host_setenv(const char *setting) {
  const char *e = strchr(setting, '=');
  return e && SetVar((STRPTR)std::string(setting, e).c_str(), (STRPTR)e + 1, -1, GVF_LOCAL_ONLY | LV_VAR) ? 0 : -1;
}
#endif
