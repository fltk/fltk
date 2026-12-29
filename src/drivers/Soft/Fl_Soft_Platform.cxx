//
// Screen, window, system and surface drivers of the platform "Soft"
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

// The platform "soft" of FLTK: windows, events, files and surfaces. What the system does is behind host.h.
#include <config.h>

#include <FL/Fl.H>
#include <FL/Fl_Copy_Surface.H>
#include <FL/Fl_File_Browser.H>
#include <FL/Fl_Image_Surface.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Sys_Menu_Bar.H>
#include <FL/Fl_Tooltip.H>
#include <FL/Fl_Window.H>
#include <FL/filename.H>
#include <FL/platform.H>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <string>
#include <vector>
#include <ctype.h>
#include <locale.h>
#include <stdarg.h>

#undef getpwnam   // (MorphOS: a macro)
#include "../../Fl_Screen_Driver.H"
#include "../../Fl_Sys_Menu_Bar_Driver.H"
#include "../../Fl_System_Driver.H"
#include "../../Fl_Timeout.h"
#include "../../Fl_Window_Driver.H"
#include "host.h"
#include "Fl_Soft_Graphics_Driver.H"

extern Fl_Window *fl_xfocus, *fl_xmousewin;
extern void fl_fix_focus();
void fl_soft_end();
Window fl_window = 0;

#if defined(__amigaos4__) || defined(__MORPHOS__) || defined(__AROS__)
#define AMIGA_PATHS 1   // Work:Music/mod.x: a name before the colon, "/" at the start is the drawer above
#endif

// The size of everything: pixels for one unit of FLTK. The system (host.h) counts in pixels, FLTK in its units.
static float g_scale = 1;
static int px(int v) { return soft_px(v, g_scale); }
static SoftRect px(const SoftRect &r) { return soft_px(r, g_scale); }
static int un(int v) { return g_scale == 1 ? v : (int)floor(v / (double)g_scale + 1e-4); }       // the unit a pixel is in
static int un_up(int v) { return g_scale == 1 ? v : (int)ceil(v / (double)g_scale - 1e-4); }     // so many units are needed for so many pixels
static void units(HostScreen &s) { const int b = un_up(s.work_y), r = un(s.work_y + s.work_h); s.w = un_up(s.w); s.h = un_up(s.h); s.work_x = un_up(s.work_x); s.work_y = b; s.work_w = un(s.work_w); s.work_h = r - b; }

// ---------------------------------------------------------------- windows
class Fl_Soft_Window_Driver : public Fl_Window_Driver {
public:
  explicit Fl_Soft_Window_Driver(Fl_Window *w) : Fl_Window_Driver(w), canvas(0), under(0), lookcursor(FL_CURSOR_DEFAULT), decoT(0), decoL(0), decoR(0), decoB(0), hx(0), hy(0), shaped(false), told(false) { lay.x = lay.y = lay.w = lay.h = 0; }
  ~Fl_Soft_Window_Driver() { delete canvas; delete under; }
  static Fl_Soft_Window_Driver *of(const Fl_Window *w) { return (Fl_Soft_Window_Driver *)Fl_Window_Driver::driver(w); }
  HostWindow *host() const { return Fl_X::flx(pWindow) ? (HostWindow *)Fl_X::flx(pWindow)->xid : 0; }
  SoftCanvas *canvas, *under;   // under: a window with an overlay without it
  SoftRect lay;                 // where the overlay is
  int lookcursor, decoT, decoL, decoR, decoB;
  int hx, hy;            // where it is, in pixels
  bool shaped;
  bool told;             // the system has just said this size: not to be sent back to it

  bool can_size() { int a, b, c, d; return pWindow->get_size_range(&a, &b, &c, &d) ? (a != c || b != d) : pWindow->resizable() != 0; }
  void size_limits(HostLook &l) {
    int a = 0, b = 0, c = 0, d = 0;
    if (!pWindow->get_size_range(&a, &b, &c, &d)) { a = b = 32; c = d = 0; }
    l.minw = px(a); l.minh = px(b); l.maxw = px(c); l.maxh = px(d);
    l.resizable = can_size();
  }
  void makeWindow() FL_OVERRIDE;
  void show() FL_OVERRIDE;
  void hide() FL_OVERRIDE;
  void resize(int X, int Y, int W, int H) FL_OVERRIDE;
  void make_current() FL_OVERRIDE;
  void flush() FL_OVERRIDE;
  void flush_double() FL_OVERRIDE { pWindow->make_current(); paint(); }
  void flush_overlay() FL_OVERRIDE;
  void show_drawn() {   // what was drawn without a flush(), as the frame of a selection
    if (!canvas || canvas->drawn.w < 1 || canvas->drawn.h < 1) return;
    const SoftRect r = canvas->drawn;
    canvas->drawn.w = 0;
    present(r);
  }
  void paint(SoftRegion *shown = 0);
  void present(const SoftRect &pixels);
  void fresh_canvas(bool keep);
  void fresh_canvases(Fl_Group *g);
  void label(const char *name, const char *) FL_OVERRIDE { if (host() && !parent()) host_title(host(), name ? name : ""); }
  void take_focus() FL_OVERRIDE { if (host() && !parent()) host_raise(host(), true); }
  void iconize() FL_OVERRIDE { if (host() && !parent()) host_iconify(host()); }
  void size_range() FL_OVERRIDE {
    if (!host() || parent()) return;
    HostLook l;
    size_limits(l);
    host_limits(host(), l.resizable, l.minw, l.minh, l.maxw, l.maxh);
  }
  int decorated_w() FL_OVERRIDE { return w() + decoL + decoR; }
  int decorated_h() FL_OVERRIDE { return h() + decoT + decoB; }
  void decoration_sizes(int *t, int *l, int *r, int *b) FL_OVERRIDE { *t = decoT; *l = decoL; *r = decoR; *b = decoB; }
  int set_cursor(Fl_Cursor c) FL_OVERRIDE {
    if (c == lookcursor) return 1;
    lookcursor = c;
    Fl_Window *t = pWindow->top_window();
    if (t && of(t)->host()) host_cursor(of(t)->host(), c);
    return 1;
  }
  int scroll(int sx, int sy, int sw, int sh, int dx, int dy, void (*draw)(void *, int, int, int, int), void *data) FL_OVERRIDE {
    (void)draw; (void)data;
    if (g_scale != (int)g_scale) return 1;   // its pixels would not be the same at another place: all of it is drawn
    SoftRegion all;
    const SoftRect a = {0, 0, canvas->w, canvas->h}, r = {dx, dy, sw, sh};
    all.add(a);
    soft_copy(*canvas, all, *canvas, px(r), px(sx), px(sy));
    extra.add(r);
    return 0;
  }
  void fullscreen_on() FL_OVERRIDE {
    HostScreen s;
    host_screen(s);
    units(s);
    pWindow->_set_fullscreen();
    use_border();
    pWindow->resize(0, 0, s.w, s.h);
    Fl::handle(FL_FULLSCREEN, pWindow);
  }
  void fullscreen_off(int X, int Y, int W, int H) FL_OVERRIDE {
    pWindow->_clear_fullscreen();
    use_border();
    pWindow->resize(X, Y, W, H);
    Fl::handle(FL_FULLSCREEN, pWindow);
  }
  // FLTK's note of the new scale takes no focus, as a tip
  bool popup() const { return pWindow->menu_window() || pWindow->tooltip_window() || pWindow->user_data() == (void *)&Fl_Screen_Driver::transient_scale_display; }
  void shape(const Fl_Image *i) FL_OVERRIDE { shaped = i != 0; }   // (a rectangle here, but without a border)
  SoftRegion extra;      // moved in the canvas by scroll()
};

void Fl_Soft_Window_Driver::makeWindow() {
  Fl_Group::current(0);
  HostWindow *hw = 0;
  if (!parent()) {
    HostLook l;
    memset(&l, 0, sizeof l);
    HostScreen s;
    host_screen(s);
    units(s);
    size_limits(l);
    if (l.resizable && !popup() && !pWindow->fullscreen_active()) {   // nothing below the end of the screen: there may be no way to get at it
      int a = 32, b = 32, c, d;
      pWindow->get_size_range(&a, &b, &c, &d);
      const int rim = border() && !pWindow->override(), most_w = s.work_w - (rim ? un_up(10) : 0), most_h = s.work_h - (rim ? un_up(34) : 0);
      const int W = std::max(a, std::min(w(), most_w)), H = std::max(b, std::min(h(), most_h));
      if (W < w() || H < h()) pWindow->size(W, H);
    }
    l.w = px(w() < 1 ? 1 : w()); l.h = px(h() < 1 ? 1 : h());
    l.border = border() && !pWindow->override() && !popup() && !shaped && !pWindow->fullscreen_active();
    l.popup = popup();
    if (popup()) l.resizable = false;
    l.place = force_position() || popup() || pWindow->override() || pWindow->fullscreen_active();
    l.title = pWindow->label() ? pWindow->label() : "";
    l.owner = pWindow;
    Fl_Window *above = 0;
    if (pWindow->non_modal()) for (above = Fl::first_window(); above && (above == pWindow || above->parent() || of(above)->popup()); above = Fl::next_window(above)) {}
    if (above) l.over = of(above)->host();
    if (!l.place) {   // in the middle of the window it belongs to, or of the screen
      if (above) { x(above->x() + (above->w() - w()) / 2); y(above->y() + (above->h() - h()) / 2); }
      else { x(s.work_x + (s.work_w - w()) / 2); y(s.work_y + (s.work_h - h()) / 2); }
      if (x() + w() > s.work_x + s.work_w) x(s.work_x + s.work_w - w());
      if (y() + h() > s.work_y + s.work_h) y(s.work_y + s.work_h - h());
      if (x() < s.work_x) x(s.work_x);
      if (y() < s.work_y + (l.border ? 20 : 0)) y(s.work_y + (l.border ? 20 : 0));
    }
    l.x = hx = px(x()); l.y = hy = px(y());
    hw = host_create(l);
    if (!hw) Fl::fatal("The window could not be opened");
    host_frame(hw, decoL, decoT, decoR, decoB);
    decoL = un_up(decoL); decoT = un_up(decoT); decoR = un_up(decoR); decoB = un_up(decoB);
    lookcursor = FL_CURSOR_DEFAULT;
  } else {
    hw = (HostWindow *)this;   // a window within a window is only a canvas; its number has to be one of its own
  }
  fresh_canvas(false);
  Fl_X *p = new Fl_X;
  p->xid = (fl_uintptr_t)hw;
  other_xid = 0;
  p->w = pWindow;
  flx(p);
  p->next = Fl_X::first;
  p->region = 0;
  wait_for_expose_value = 0;
  Fl_X::first = p;
  if (pWindow->modal()) { Fl::modal_ = pWindow; fl_fix_focus(); }
  if (show_iconic()) { show_iconic(0); host_iconify(hw); }
  pWindow->set_visible();
  const int old = Fl::e_number;
  pWindow->handle(Fl::e_number = FL_SHOW);
  Fl::e_number = old;
  pWindow->redraw();
}

// Of the present size. For a window in a window a pixel more than some places give it
void Fl_Soft_Window_Driver::fresh_canvas(bool keep) {
  SoftCanvas *n = new SoftCanvas((int)ceil(w() * (double)g_scale - 0.01), (int)ceil(h() * (double)g_scale - 0.01), g_scale);
  if (keep && canvas && canvas->scale == n->scale) {   // what was there stays until it is drawn again
    SoftRegion all;
    const SoftRect a = {0, 0, n->w, n->h};
    all.add(a);
    soft_copy(*n, all, *canvas, a, 0, 0);
  }
  if (((Fl_Soft_Graphics_Driver &)Fl_Graphics_Driver::default_driver()).canvas() == canvas) ((Fl_Soft_Graphics_Driver &)Fl_Graphics_Driver::default_driver()).canvas(n);
  delete canvas;
  canvas = n;
  canvas->drawn.w = 0;
  delete under;
  under = 0;
}
void Fl_Soft_Window_Driver::fresh_canvases(Fl_Group *g) {   // of all windows within, when the scale is another one
  for (int i = 0; i < g->children(); ++i) {
    Fl_Group *c = g->child(i)->as_group();
    if (!c) continue;
    if (c->as_window() && c->as_window()->shown()) { of(c->as_window())->fresh_canvas(false); c->redraw(); }
    fresh_canvases(c);
  }
}

void Fl_Soft_Window_Driver::show() {
  if (!shown()) { Fl::screen_driver()->open_display(); makeWindow(); }
  else if (!parent()) host_raise(host(), !popup());
}

void Fl_Soft_Window_Driver::hide() {
  Fl_X *ip = Fl_X::flx(pWindow);
  if (hide_common()) return;
  if (ip->region) Fl_Graphics_Driver::default_driver().XDestroyRegion(ip->region);
  if (((Fl_Soft_Graphics_Driver &)Fl_Graphics_Driver::default_driver()).canvas() == canvas) ((Fl_Soft_Graphics_Driver &)Fl_Graphics_Driver::default_driver()).canvas(0);
  if (fl_window == ip->xid) fl_window = 0;
  if (!parent()) host_destroy((HostWindow *)ip->xid);
  else if (pWindow->window() && pWindow->window()->shown()) pWindow->window()->damage(FL_DAMAGE_ALL, x(), y(), w(), h());
  delete canvas;
  canvas = 0;
  delete under;
  under = 0;
  delete ip;
}

void Fl_Soft_Window_Driver::resize(int X, int Y, int W, int H) {
  const bool rescaled = Fl_Window::is_a_rescale() && !parent();
  const bool moved = X != x() || Y != y() || rescaled, sized = W != w() || H != h() || rescaled;
  if (moved && !told && !rescaled) force_position(1);
  if (!moved && !sized) return;
  if (sized) {
    pWindow->Fl_Group::resize(X, Y, W, H);
    if (shown()) {
      fresh_canvas(true);
      if (rescaled) fresh_canvases(pWindow);
      pWindow->redraw();
    }
  } else { x(X); y(Y); }
  if (shown() && !told && !parent()) { hx = px(X); hy = px(Y); host_place(host(), hx, hy, px(W), px(H)); }
}

void Fl_Soft_Window_Driver::make_current() {
  if (!shown()) Fl::fatal("Fl_Window::make_current(), but window is not shown().");
  fl_window = Fl_X::flx(pWindow)->xid;
  ((Fl_Soft_Graphics_Driver *)fl_graphics_driver)->canvas(canvas);
  fl_graphics_driver->clip_region(0);
  current(pWindow);
}
void Fl_Soft_Window_Driver::flush() {
  if (pWindow->as_double_window() || pWindow->as_overlay_window()) { pWindow->make_current(); pWindow->flush(); return; }   // (comes back here through flush_double)
  Fl_X *i = Fl_X::flx(pWindow);   // a window that draws straight away: a menu, a tip
  SoftRegion done;
  const SoftRect all = {0, 0, w(), h()};
  if (i->region && !(pWindow->damage() & ~FL_DAMAGE_EXPOSE)) done = ((SoftRegion *)i->region)->cut(all); else done.add(all);
  pWindow->make_current();
  pWindow->flush();
  fl_clip_region(0);
  for (size_t k = 0; k < extra.r.size(); ++k) done.add(extra.r[k]);
  extra.r.clear();
  canvas->drawn.w = 0;
  for (size_t k = 0; k < done.r.size(); ++k) present(px(done.r[k]));
}

void Fl_Soft_Window_Driver::paint(SoftRegion *shown) {   // shown: only says what is new
  Fl_X *i = Fl_X::flx(pWindow);
  SoftRegion done;
  const SoftRect all = {0, 0, w(), h()};
  if (i->region) done = ((SoftRegion *)i->region)->cut(all); else done.add(all);
  if (pWindow->damage() & ~FL_DAMAGE_EXPOSE) {
    fl_clip_region(i->region);
    i->region = 0;
    draw();
    fl_clip_region(0);
  }
  for (size_t k = 0; k < extra.r.size(); ++k) done.add(extra.r[k]);
  extra.r.clear();
  canvas->drawn.w = 0;
  if (shown) { *shown = done; return; }
  if (!(pWindow->damage() & ~FL_DAMAGE_EXPOSE) || done.r.size() <= 8) for (size_t k = 0; k < done.r.size(); ++k) present(px(done.r[k]));
  else present(px(done.box()));
}

void Fl_Soft_Window_Driver::flush_overlay() {
  if (!shown()) return;
  const bool with = overlay() == pWindow, only = !(pWindow->damage() & ~(FL_DAMAGE_OVERLAY | FL_DAMAGE_EXPOSE));
  pWindow->clear_damage((uchar)(pWindow->damage() & ~FL_DAMAGE_OVERLAY));
  pWindow->make_current();
  SoftRegion all, news;
  const SoftRect whole = {0, 0, canvas->w, canvas->h};
  all.add(whole);
  if (under && lay.w > 0) { soft_copy(*canvas, all, *under, lay, lay.x, lay.y); news.add(lay); }   // the old one goes
  lay.w = 0;
  if (!only || !under || pWindow->damage()) {
    SoftRegion done;
    paint(&done);
    for (size_t i = 0; i < done.r.size(); ++i) {
      const SoftRect r = soft_cut(px(done.r[i]), whole);
      if (r.w < 1 || r.h < 1) continue;
      if (under) soft_copy(*under, all, *canvas, r, r.x, r.y);
      news.add(r);
    }
  }
  if (with) {
    if (!under) under = new SoftCanvas(*canvas);
    canvas->drawn.w = 0;
    pWindow->as_overlay_window()->draw_overlay();
    lay = canvas->drawn;
    if (lay.w > 0) news.add(lay);
  }
  canvas->drawn.w = 0;
  for (size_t i = 0; i < news.r.size(); ++i) present(news.r[i]);
}

void Fl_Soft_Window_Driver::present(const SoftRect &r) {
  if (r.w < 1 || r.h < 1 || !canvas) return;
  for (Fl_X *k = Fl_X::first; k; k = k->next)   // the windows within lie above
    if (k->w->parent() && k->w->window() == pWindow && k->w->visible_r() && of(k->w)->canvas) {
      const SoftRect at = {k->w->x(), k->w->y(), k->w->w(), k->w->h()};
      SoftRegion only;
      only.add(r);
      soft_copy(*canvas, only, *of(k->w)->canvas, px(at), 0, 0);
    }
  if (parent()) {
    Fl_Window *o = pWindow->window();
    if (!o || !o->shown() || !pWindow->visible_r()) return;
    const SoftRect in = px(SoftRect{x(), y(), w(), h()}), up = soft_cut(soft_cut(SoftRect{r.x + in.x, r.y + in.y, r.w, r.h}, in), px(SoftRect{0, 0, o->w(), o->h()}));
    of(o)->present(up);
    return;
  }
  const SoftRect all = {0, 0, canvas->w, canvas->h}, c = soft_cut(r, all);
  canvas->drawn.w = 0;   // (windows within were copied into it)
  if (c.w > 0 && c.h > 0) host_blit(host(), &canvas->p[0], canvas->w, c.x, c.y, c.w, c.h);
}

Fl_Window_Driver *Fl_Window_Driver::newWindowDriver(Fl_Window *w) { return new Fl_Soft_Window_Driver(w); }

void fl_soft_args(int &argc, char **&argv) {
  static std::vector<std::string> v;
  static std::vector<char *> a;
  if (argc > 0 || !argv || !v.empty()) return;
  host_args(argv, v);
  if (v.empty()) v.push_back("FLTK");
  for (size_t i = 0; i < v.size(); ++i) a.push_back(const_cast<char *>(v[i].c_str()));
  a.push_back(0);
  argc = (int)v.size();
  argv = &a[0];
}
void fl_soft_screen(const char *name) { host_pubscreen = name ? name : ""; }

// ---- the menus in the title bar of the screen, for a program that wants them there: its Fl_Sys_Menu_Bar
static bool g_sysmenu = false, g_sysmenu_shown = false;
bool (*fl_soft_right_button)(Fl_Window *, int, int) = 0;
class Fl_Soft_Sys_Menu_Bar_Driver : public Fl_Sys_Menu_Bar_Driver {
public:
  std::vector<const Fl_Menu_Item *> items;    // as given to the system, by number
  std::vector<std::string> ways;              // the texts above each open level
  static std::string plain(const Fl_Menu_Item *m) {
    std::string t;
    for (const char *p = m->text; p && *p; ++p) { if (*p == '&' && !*++p) break; if (*p != '\n') t += *p; }
    return t;
  }
  // Intuition has two levels below the bar: what lies deeper stands in the second one, with the name of its own menu before it
  const Fl_Menu_Item *level(const Fl_Menu_Item *m, int depth, const std::string &before, bool enabled, std::vector<HostMenuItem> &out) {
    for (; m->text; ++m) {
      const bool sub = m->flags & (FL_SUBMENU | FL_SUBMENU_POINTER), seen = m->visible();
      HostMenuItem h;
      h.level = depth < 2 ? depth : 2;
      h.text = before + plain(m);
      h.line = (m->flags & FL_MENU_DIVIDER) != 0;
      h.enabled = enabled && m->active();
      h.check = m->checkbox() || m->radio();
      h.ticked = m->value() != 0;
      if (m->shortcut()) h.key = fl_shortcut_label(m->shortcut());
      const bool list = sub && depth >= 2;
      if (seen && !list) { out.push_back(h); items.push_back(m); }
      if (!sub) continue;
      std::vector<HostMenuItem> none;
      std::vector<const Fl_Menu_Item *> was = items;
      const Fl_Menu_Item *first = m->flags & FL_SUBMENU ? m + 1 : (const Fl_Menu_Item *)m->user_data();
      const Fl_Menu_Item *end = level(first, depth + 1, list ? h.text + ": " : std::string(), h.enabled, seen ? out : none);
      if (!seen) items.swap(was);
      if (list && h.line && seen && !out.empty()) out.back().line = true;
      if (m->flags & FL_SUBMENU) m = end;
    }
    return m;
  }
  // A program adds its entries one by one: the system gets the menus when it is done with that
  std::vector<HostMenuItem> given;            // what the system has
  bool waiting;
  Fl_Soft_Sys_Menu_Bar_Driver() : waiting(false) {}
  static bool same(const HostMenuItem &a, const HostMenuItem &b) {
    return a.level == b.level && a.line == b.line && a.enabled == b.enabled && a.check == b.check && a.ticked == b.ticked && a.text == b.text && a.key == b.key;
  }
  static void later(void *d) { ((Fl_Soft_Sys_Menu_Bar_Driver *)d)->give(false); }
  void give(bool always) {
    if (waiting) Fl::remove_timeout(later, this);
    waiting = false;
    std::vector<HostMenuItem> v;
    items.clear();
    fl_open_display();
    if (bar && bar->menu()) level(bar->menu(), 0, "", true, v);
    if (!always && g_sysmenu_shown && v.size() == given.size() && std::equal(v.begin(), v.end(), given.begin(), same)) return;
    g_sysmenu_shown = host_menu(v) && !v.empty();
    given.swap(v);
  }
  void update() FL_OVERRIDE {
    if (!g_sysmenu_shown) { give(true); return; }   // (the program wants to know at once whether they are shown)
    if (!waiting) Fl::add_timeout(0, later, this);
    waiting = true;
  }
  void draw() FL_OVERRIDE {}
  int add(const char *l, int s, Fl_Callback *cb, void *u, int f) FL_OVERRIDE { const int i = Fl_Sys_Menu_Bar_Driver::add(l, s, cb, u, f); update(); return i; }
  int add(const char *s) FL_OVERRIDE { const int i = Fl_Sys_Menu_Bar_Driver::add(s); update(); return i; }
  int insert(int n, const char *l, int s, Fl_Callback *cb, void *u, int f) FL_OVERRIDE { const int i = Fl_Sys_Menu_Bar_Driver::insert(n, l, s, cb, u, f); update(); return i; }
  void menu(const Fl_Menu_Item *m) FL_OVERRIDE { Fl_Sys_Menu_Bar_Driver::menu(m); update(); }
  void shortcut(int i, int s) FL_OVERRIDE { Fl_Sys_Menu_Bar_Driver::shortcut(i, s); update(); }
  void setonly(Fl_Menu_Item *i) FL_OVERRIDE { Fl_Sys_Menu_Bar_Driver::setonly(i); update(); }
  void clear() FL_OVERRIDE { Fl_Sys_Menu_Bar_Driver::clear(); update(); }
  int clear_submenu(int i) FL_OVERRIDE { const int r = Fl_Sys_Menu_Bar_Driver::clear_submenu(i); update(); return r; }
  void remove(int i) FL_OVERRIDE { Fl_Sys_Menu_Bar_Driver::remove(i); update(); }
  void replace(int i, const char *n) FL_OVERRIDE { Fl_Sys_Menu_Bar_Driver::replace(i, n); update(); }
  void mode(int i, int f) FL_OVERRIDE { Fl_Sys_Menu_Bar_Driver::mode(i, f); update(); }
  void picked(int i) {
    if (waiting || !bar || i < 0 || i >= (int)items.size() || Fl::modal()) { give(true); return; }   // (waiting: the entries are others by now)
    const Fl_Menu_Item *m = items[i];
    if (!(m->flags & (FL_SUBMENU | FL_SUBMENU_POINTER))) bar->picked(m);
    if (fl_sys_menu_bar) give(true);   // the system has ticked it by itself
  }
};
static Fl_Soft_Sys_Menu_Bar_Driver *sys_menu() {
  static Fl_Soft_Sys_Menu_Bar_Driver *d = 0;
  if (!d && g_sysmenu) d = new Fl_Soft_Sys_Menu_Bar_Driver;
  return d;
}
void fl_soft_screen_menu(bool on) { g_sysmenu = on; }
bool fl_soft_screen_menu_shown() { return g_sysmenu_shown; }

void fl_soft_round(Fl_Window *w, int r) {
  if (!w->shown() || w->parent()) return;
  Fl_Soft_Window_Driver *d = Fl_Soft_Window_Driver::of(w);
  if (host_round(d->host(), r > 0 ? px(r) : 0) && !(w->damage() & FL_DAMAGE_ALL)) { const SoftRect all = {0, 0, d->canvas->w, d->canvas->h}; d->present(all); }
}
void fl_soft_uncover(Fl_Window *w) { if (w->shown() && !w->parent()) host_uncover(Fl_Soft_Window_Driver::of(w)->host()); }

// ---------------------------------------------------------------- the screen, the clipboard, the events
static std::string g_own[2];                       // the selection and the clipboard, as far as they are ours
static std::vector<int> g_down;                    // the keys that are held

class Fl_Soft_Screen_Driver : public Fl_Screen_Driver, public HostEvents {
public:
  Fl_Soft_Screen_Driver() : open_(false), in_(0), px_(0), py_(0), when_(0), pushed_(0) {}
  void open_display_platform() FL_OVERRIDE {
    if (open_) return;
    open_ = true;
    if (!host_open(this)) Fl::fatal("There is no display");
    atexit(fl_soft_end);
  }
  void close_display() FL_OVERRIDE { if (open_) host_close(); open_ = false; }
  HostScreen now() { HostScreen s; open_display(); host_screen(s); units(s); return s; }
  APP_SCALING_CAPABILITY rescalable() FL_OVERRIDE { return SYSTEMWIDE_APP_SCALING; }
  float scale(int) FL_OVERRIDE { return g_scale; }
  void scale(int, float f) FL_OVERRIDE { g_scale = f < 0.5f ? 0.5f : f > 5 ? 5 : f; }
  void desktop_scale_factor() FL_OVERRIDE { scale(0, host_scale()); }
  int w() FL_OVERRIDE { const HostScreen s = now(); return s.work_w; }
  int h() FL_OVERRIDE { const HostScreen s = now(); return s.work_h; }
  int x() FL_OVERRIDE { const HostScreen s = now(); return s.work_x; }
  int y() FL_OVERRIDE { const HostScreen s = now(); return s.work_y; }
  int screen_count() FL_OVERRIDE { return 1; }
  void screen_xywh(int &X, int &Y, int &W, int &H, int) FL_OVERRIDE { const HostScreen s = now(); X = Y = 0; W = s.w; H = s.h; }
  void screen_work_area(int &X, int &Y, int &W, int &H, int) FL_OVERRIDE { const HostScreen s = now(); X = s.work_x; Y = s.work_y; W = s.work_w; H = s.work_h; }
  void screen_dpi(float &a, float &b, int) FL_OVERRIDE { a = b = 96; }
  void beep(int) FL_OVERRIDE { open_display(); host_beep(); }
  void flush() FL_OVERRIDE {
    for (Fl_X *i = Fl_X::first; i; i = i->next) if (i->w->visible_r()) Fl_Soft_Window_Driver::of(i->w)->show_drawn();
  }
  void grab(Fl_Window *w) FL_OVERRIDE { if (w) Fl::grab_ = w; else if (Fl::grab_) { Fl::grab_ = 0; fl_fix_focus(); } }
  int get_mouse(int &X, int &Y) FL_OVERRIDE { open_display(); host_mouse(X, Y); X = un(X); Y = un(Y); return 0; }
  int compose(int &del) FL_OVERRIDE {
    del = 0;
    const unsigned char a = (unsigned char)Fl::e_text[0];
    if (Fl::e_state & (FL_ALT | FL_META | FL_CTRL)) { if (!(a & 128) && !((Fl::e_state & FL_ALT) && a > 31 && !(Fl::e_state & (FL_META | FL_CTRL)))) return 0; }   // (AltGr writes signs too)
    return Fl::e_length > 0 && (a & ~31) && a != 127;
  }
  int event_key(int k) FL_OVERRIDE {
    if (k > FL_Button && k <= FL_Button + 8) return Fl::event_state(FL_BUTTON1 << (k - FL_Button - 1));
    return std::find(g_down.begin(), g_down.end(), k) != g_down.end();
  }
  int get_key(int k) FL_OVERRIDE { return event_key(k); }
  void copy(const char *s, int len, int clip, const char *type) FL_OVERRIDE {
    if (!s || len < 0 || strcmp(type, Fl::clipboard_plain_text)) return;
    if (clip >= 2) { copy(s, len, 0, type); clip = 1; }
    g_own[clip].assign(s, len);
    if (clip == 1) { open_display(); host_copy(s, len); }
  }
  void paste(Fl_Widget &to, int clip, const char *type) FL_OVERRIDE {
    if (strcmp(type, Fl::clipboard_plain_text)) return;
    std::string t = g_own[clip ? 1 : 0];
    if (clip) { int n = 0; open_display(); if (char *p = host_paste(n)) { t.assign(p, n); free(p); } }
    t.resize(convert_crlf(&(t += '\0')[0], t.size() - 1));
    Fl::e_text = const_cast<char *>(t.c_str());
    Fl::e_length = (int)t.size();
    Fl::e_clipboard_type = Fl::clipboard_plain_text;
    to.handle(FL_PASTE);
    Fl::e_text = (char *)"";
    Fl::e_length = 0;
  }
  int clipboard_contains(const char *type) FL_OVERRIDE { return !strcmp(type, Fl::clipboard_plain_text); }
  void offscreen_size(Fl_Offscreen o, int &W, int &H) FL_OVERRIDE { const SoftCanvas *c = (SoftCanvas *)o; W = (int)(c->w / c->scale + 0.01); H = (int)(c->h / c->scale + 0.01); }
  Fl_RGB_Image *read_win_rectangle(int X, int Y, int W, int H, Fl_Window *win, bool, bool *) FL_OVERRIDE {
    SoftCanvas *c = win ? Fl_Soft_Window_Driver::of(win)->canvas : ((Fl_Soft_Graphics_Driver *)fl_graphics_driver)->canvas();
    if (!c || W < 1 || H < 1) return 0;
    const SoftRect u = {X, Y, W, H}, r0 = soft_px(u, c->scale);   // in pixels, more than units
    X = r0.x; Y = r0.y; W = std::max(1, r0.w); H = std::max(1, r0.h);
    uchar *d = new uchar[(size_t)W * H * 3], *o = d;
    for (int j = 0; j < H; ++j)
      for (int i = 0; i < W; ++i, o += 3) {
        const uint32_t v = X + i >= 0 && X + i < c->w && Y + j >= 0 && Y + j < c->h ? *c->at(X + i, Y + j) : 0;
        o[0] = (uchar)(v >> 16); o[1] = (uchar)(v >> 8); o[2] = (uchar)v;
      }
    Fl_RGB_Image *r = new Fl_RGB_Image(d, W, H, 3);
    r->alloc_array = 1;
    return r;
  }

  // ---- HostEvents
  void move(void *o, int x, int y, unsigned state) FL_OVERRIDE;
  void button(void *o, int x, int y, int which, bool down, unsigned state, double when) FL_OVERRIDE;
  void wheel(void *o, int dx, int dy, unsigned state) FL_OVERRIDE;
  void key(void *o, int k, const char *utf8, bool down, unsigned state) FL_OVERRIDE;
  void focus(void *o, bool in) FL_OVERRIDE;
  void placed(void *o, int x, int y, int w, int h) FL_OVERRIDE;
  void expose(void *o, int x, int y, int w, int h) FL_OVERRIDE;
  void close(void *o) FL_OVERRIDE;
  void iconified(void *o, bool yes) FL_OVERRIDE;
  void menu(int item) FL_OVERRIDE { if (sys_menu()) sys_menu()->picked(item); }
  bool wants_right(void *o, int x, int y) FL_OVERRIDE {
    if (Fl::grab() || Fl::modal()) return true;
    if (!alive(o)) return false;
    Fl_Window *w = (Fl_Window *)o;
    const Fl_Soft_Window_Driver *d = Fl_Soft_Window_Driver::of(w);
    return !fl_soft_right_button || fl_soft_right_button(w, un(x - d->hx), un(y - d->hy));
  }
  void dropped(void *o, int x, int y, const char *files) FL_OVERRIDE;

private:
  static bool alive(void *o) { for (Fl_X *i = Fl_X::first; i; i = i->next) if (i->w == o) return true; return false; }
  static void within(Fl_Window *w, int x, int y) {   // the mouse in the coordinates of this window
    const Fl_Window *t = w->top_window();
    const Fl_Soft_Window_Driver *d = Fl_Soft_Window_Driver::of(t);
    Fl::e_x = un(x - d->hx) - (w->x_root() - t->x()); Fl::e_y = un(y - d->hy) - (w->y_root() - t->y());
  }
  Fl_Window *at(void *o, int x, int y, unsigned state) {   // the window or the one within it, and FLTK's idea of the mouse
    Fl::e_x_root = un(x); Fl::e_y_root = un(y);
    Fl::e_state = (Fl::e_state & FL_BUTTONS) | (int)(state & ~FL_BUTTONS);
    if (abs(x - px_) + abs(y - py_) > 3) Fl::e_is_click = 0;
    Fl_Window *w = alive(o) ? (Fl_Window *)o : 0;
    if (!w) return 0;
    int X = un(x - Fl_Soft_Window_Driver::of(w)->hx), Y = un(y - Fl_Soft_Window_Driver::of(w)->hy);
    for (bool more = true; more;) {
      more = false;
      for (Fl_X *i = Fl_X::first; i; i = i->next)
        if (i->w->parent() && i->w->window() == w && i->w->visible_r() && X >= i->w->x() && Y >= i->w->y() && X < i->w->x() + i->w->w() && Y < i->w->y() + i->w->h()) {
          w = i->w; X -= w->x(); Y -= w->y();
          more = true;
          break;
        }
    }
    Fl::e_x = X; Fl::e_y = Y;
    return w;
  }
  bool open_;
  Fl_Window *in_;
  int px_, py_;
  double when_;
  Fl_Window *pushed_;
};

void Fl_Soft_Screen_Driver::move(void *o, int x, int y, unsigned state) {
  Fl_Window *w = at(o, x, y, state);
  if (in_ && !alive(in_)) in_ = 0;
  if (Fl::e_state & FL_BUTTONS) {   // while a button is held everything goes to where it was pressed
    if (pushed_ && alive(pushed_)) { within(pushed_, x, y); Fl::handle(FL_MOVE, pushed_); }
    return;
  }
  if (w != in_) {
    if (in_) { fl_xmousewin = in_; Fl_Window *was = in_; in_ = 0; if (!w) { Fl::handle(FL_LEAVE, was); } }
    in_ = w;
    if (w) { fl_xmousewin = w; Fl::handle(FL_ENTER, w); }
  }
  if (w && alive(w)) { fl_xmousewin = w; Fl::handle(FL_MOVE, w); }
  else if (Fl::grab()) Fl::handle(FL_MOVE, Fl::grab());
}
void Fl_Soft_Screen_Driver::button(void *o, int x, int y, int which, bool down, unsigned state, double when) {
  Fl_Window *w = at(o, x, y, state);
  const int bit = FL_BUTTON1 << (which - 1);
  Fl::e_keysym = FL_Button + which;
  if (down) {
    Fl::e_state |= bit;
    if (Fl::e_is_click == Fl::e_keysym && when - when_ < 0.5) Fl::e_clicks++;
    else { Fl::e_clicks = 0; Fl::e_is_click = Fl::e_keysym; }
    px_ = x; py_ = y; when_ = when;
    if (!w) w = Fl::grab();   // beside every window of ours: a menu closes
    if (!w) return;
    pushed_ = w;
    fl_xmousewin = w;
    Fl::handle(FL_PUSH, w);
  } else {
    Fl::e_state &= ~bit;
    if (when - when_ > 0.5) Fl::e_is_click = 0;
    if (pushed_ && alive(pushed_)) { w = pushed_; within(w, x, y); }
    if (!w) w = Fl::grab();
    if (w) Fl::handle(FL_RELEASE, w);
    if (!(Fl::e_state & FL_BUTTONS)) pushed_ = 0;
  }
}
void Fl_Soft_Screen_Driver::wheel(void *o, int dx, int dy, unsigned state) {
  int x, y;
  host_mouse(x, y);
  Fl_Window *w = at(o, x, y, state);
  if (!w) return;
  Fl::e_dx = dx; Fl::e_dy = dy;
  Fl::e_keysym = 0;
  Fl::handle(FL_MOUSEWHEEL, w);
}
void Fl_Soft_Screen_Driver::key(void *o, int k, const char *utf8, bool down, unsigned state) {
  std::vector<int>::iterator i = std::find(g_down.begin(), g_down.end(), k);
  if (down && i == g_down.end()) g_down.push_back(k);
  if (!down && i != g_down.end()) g_down.erase(i);
  Fl::e_state = (Fl::e_state & FL_BUTTONS) | (int)(state & ~FL_BUTTONS);
  Fl_Window *w = alive(o) ? (Fl_Window *)o : 0;
  if (!w) return;
  static char text[32];
  snprintf(text, sizeof text, "%s", down && utf8 ? utf8 : "");
  if (down && (state & FL_CTRL) && !(state & FL_ALT) && text[0] && !text[1]) {   // Ctrl-A is 1, as elsewhere
    const char c = text[0];
    if (c >= 'a' && c <= 'z') text[0] = (char)(c - 'a' + 1); else if (c >= '@' && c <= '_') text[0] = (char)(c - '@');
  }
  Fl::e_keysym = Fl::e_original_keysym = k;
  Fl::e_text = text;
  Fl::e_length = (int)strlen(text);
  Fl::e_is_click = 0;
  Fl::handle(down ? FL_KEYDOWN : FL_KEYUP, w);
  Fl::e_text = (char *)"";
  Fl::e_length = 0;
}
void Fl_Soft_Screen_Driver::focus(void *o, bool in) {
  if (!alive(o)) return;
  if (!in) { g_down.clear(); Fl::e_state &= FL_BUTTONS; }
  Fl::handle(in ? FL_FOCUS : FL_UNFOCUS, (Fl_Window *)o);
}
void Fl_Soft_Screen_Driver::placed(void *o, int x, int y, int w, int h) {
  if (!alive(o)) return;
  Fl_Window *f = (Fl_Window *)o;
  Fl_Soft_Window_Driver *d = Fl_Soft_Window_Driver::of(f);
  d->told = true;
  d->hx = x; d->hy = y;
  // its own size comes back as it was; another one is filled to the last pixel
  f->resize(un_up(x), un_up(y), w == px(f->w()) ? f->w() : un_up(w), h == px(f->h()) ? f->h() : un_up(h));
  d->told = false;
}
void Fl_Soft_Screen_Driver::expose(void *o, int x, int y, int w, int h) {
  if (!alive(o)) return;
  const SoftRect r = {x, y, w, h};
  Fl_Soft_Window_Driver::of((Fl_Window *)o)->present(r);   // the picture is there
}
void Fl_Soft_Screen_Driver::close(void *o) { if (alive(o)) Fl::handle(FL_CLOSE, (Fl_Window *)o); }
void Fl_Soft_Screen_Driver::iconified(void *o, bool yes) { if (alive(o)) Fl::handle(yes ? FL_HIDE : FL_SHOW, (Fl_Window *)o); }
void Fl_Soft_Screen_Driver::dropped(void *o, int x, int y, const char *files) {
  Fl_Window *w = at(o, x, y, 0);
  if (!w) return;
  std::string t = files;
  Fl::e_text = (char *)"<unknown>"; Fl::e_length = 9;
  Fl::handle(FL_DND_ENTER, w);
  if (!Fl::handle(FL_DND_RELEASE, w) || !Fl::belowmouse()) return;
  Fl::e_text = const_cast<char *>(t.c_str());
  Fl::e_length = (int)t.size();
  Fl::e_clipboard_type = Fl::clipboard_plain_text;
  Fl::belowmouse()->handle(FL_PASTE);
  Fl::e_text = (char *)"";
  Fl::e_length = 0;
}

Fl_Screen_Driver *Fl_Screen_Driver::newScreenDriver() { return new Fl_Soft_Screen_Driver; }

// Not every system closes the windows of a program that has ended
void fl_soft_end() {
  while (Fl_Window *w = Fl::first_window()) w->hide();
  Fl::screen_driver()->close_display();
}

// ---------------------------------------------------------------- the system
// FLTK joins a folder and a name with a "/" and goes up with "..". Here "Work:" needs no "/" after it, and "Work:/x" and "a//b" mean the drawer above.
// So each path is put in order before the system sees it. Above a volume is "", the list of all volumes.
static std::string in_order(const char *f) {
#ifdef AMIGA_PATHS
  const char *colon = f ? strchr(f, ':') : 0;
  if (!colon) {   // from the current drawer: "../../a/./b" is "//a/b"
    std::string o, part;
    std::vector<std::string> v;
    if (!f || !strchr(f, '.') || *f == '/') return f ? f : "";
    for (const char *p = f;; ++p) {
      if (*p && *p != '/') { part += *p; continue; }
      if (part == "..") { if (v.empty()) o += '/'; else v.pop_back(); }
      else if (!part.empty() && part != ".") v.push_back(part);
      part.clear();
      if (!*p) break;
    }
    for (size_t i = 0; i < v.size(); ++i) o += (i ? "/" : "") + v[i];
    if (!v.empty() && f[strlen(f) - 1] == '/') o += '/';
    return o;
  }
  std::vector<std::string> v;
  std::string part, o(f, colon + 1);
  for (const char *p = colon + 1;; ++p) {
    if (*p && *p != '/') { part += *p; continue; }
    if (part == "..") { if (v.empty()) return ""; v.pop_back(); }
    else if (!part.empty() && part != ".") v.push_back(part);
    part.clear();
    if (!*p) break;
  }
  for (size_t i = 0; i < v.size(); ++i) o += (i ? "/" : "") + v[i];
  if (!v.empty() && f[strlen(f) - 1] == '/') o += '/';
  return o;
#else
  return f ? f : "";
#endif
}
// for the few places in FLTK that hand a path to the program
void fl_soft_path(char *path) { const std::string o = in_order(path); if (o.size() <= strlen(path)) strcpy(path, o.c_str()); }
// What is typed into the file chooser. FLTK puts the folder before what does not begin with "/": "Work:x/dh0:" is "dh0:". It also looks for the "/" before a name: "dh0:/name".
bool fl_soft_typed(char *path, int size) {
#ifdef AMIGA_PATHS
  const std::string was = path;
  std::string s = was;
  const size_t last = s.rfind(':');
  if (last == std::string::npos) return false;
  if (s.find(':') != last) {
    const size_t cut = s.rfind('/', last);
    const size_t before = s.rfind(':', last - 1);
    s.erase(0, (cut == std::string::npos || cut < before ? before : cut) + 1);
  }
  if (s.find('/') == std::string::npos) s.insert(s.find(':') + 1, "/");
  if (s == was || (int)s.size() >= size) return false;
  strcpy(path, s.c_str());
  return true;
#else
  return path && size < 0;
#endif
}

class Fl_Soft_System_Driver : public Fl_System_Driver {
  void *message_;
public:
  Fl_Soft_System_Driver() : message_(0) {
#ifdef AMIGA_PATHS
    command_key = FL_CTRL;
#endif
  }
  Fl_Sys_Menu_Bar_Driver *sys_menu_bar_driver() FL_OVERRIDE { return g_sysmenu ? sys_menu() : 0; }
  int mkdir(const char *f, int mode) FL_OVERRIDE { return ::mkdir(in_order(f).c_str(), mode); }
  int open(const char *f, int flags, int mode) FL_OVERRIDE { const std::string o = in_order(f); return mode == -1 ? ::open(o.c_str(), flags) : ::open(o.c_str(), flags, mode); }
  FILE *fopen(const char *f, const char *mode) FL_OVERRIDE { return ::fopen(in_order(f).c_str(), mode); }
  char *getenv(const char *v) FL_OVERRIDE { return ::getenv(v); }
  int putenv(const char *v) FL_OVERRIDE {
#ifdef __MORPHOS__
    return host_setenv(v);   // (libnix has none)
#else
    return ::putenv(const_cast<char *>(v));
#endif
  }
  int chmod(const char *f, int mode) FL_OVERRIDE { return ::chmod(in_order(f).c_str(), mode); }
  int system(const char *c) FL_OVERRIDE { return ::system(c); }
  void newUUID(char *to) FL_OVERRIDE {   // (one made of random numbers: version 4)
    static bool first = true;
    struct timeval t;
    gettimeofday(&t, 0);
    if (first) srand((unsigned)(t.tv_sec ^ t.tv_usec << 10 ^ (long)(fl_uintptr_t)this));
    first = false;
    uchar b[16];
    for (int i = 0; i < 16; ++i) b[i] = (uchar)(rand() >> 7 ^ t.tv_usec >> (i & 7));
    b[6] = (uchar)((b[6] & 15) | 64);
    b[8] = (uchar)((b[8] & 63) | 128);
    snprintf(to, 37, "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X", b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11],
             b[12], b[13], b[14], b[15]);
  }
  int access(const char *f, int m) FL_OVERRIDE { return ::access(in_order(f).c_str(), m); }
  int flstat(const char *f, struct stat *b) FL_OVERRIDE { return ::stat(in_order(f).c_str(), b); }
  char *getcwd(char *b, int l) FL_OVERRIDE { return ::getcwd(b, l); }
  int chdir(const char *p) FL_OVERRIDE { return ::chdir(in_order(p).c_str()); }
  int unlink(const char *f) FL_OVERRIDE { return ::unlink(in_order(f).c_str()); }
  int rmdir(const char *f) FL_OVERRIDE { return ::rmdir(in_order(f).c_str()); }
  int rename(const char *f, const char *n) FL_OVERRIDE { return ::rename(in_order(f).c_str(), in_order(n).c_str()); }
  char *strdup(const char *s) FL_OVERRIDE { return ::strdup(s); }
  int close_fd(int fd) FL_OVERRIDE { return ::close(fd); }
  const char *home_directory_name() FL_OVERRIDE { const char *h = ::getenv("HOME"); return h ? h : ""; }
  int dot_file_hidden() FL_OVERRIDE { return 1; }
  // numbers with a point, whatever the language of the system
  struct Point {
    std::string was;
    Point() { const char *l = setlocale(LC_NUMERIC, 0); was = l ? l : "C"; if (was != "C") setlocale(LC_NUMERIC, "C"); }
    ~Point() { if (was != "C") setlocale(LC_NUMERIC, was.c_str()); }
  };
  int clocale_vprintf(FILE *f, const char *format, va_list a) FL_OVERRIDE { Point p; return vfprintf(f, format, a); }
  int clocale_vsnprintf(char *to, size_t n, const char *format, va_list a) FL_OVERRIDE { Point p; return ::vsnprintf(to, n, format, a); }
  int clocale_vsscanf(const char *from, const char *format, va_list a) FL_OVERRIDE { Point p; return ::vsscanf(from, format, a); }
  // ENVARC:FLTK/<vendor>/<program>.prefs; elsewhere ~/.fltk/...
  char *preference_rootnode(Fl_Preferences *, Fl_Preferences::Root root, const char *vendor, const char *application) FL_OVERRIDE {
    static char path[FL_PATH_MAX];
    path[0] = 0;
    const int kind = root & Fl_Preferences::ROOT_MASK;
    if (kind != Fl_Preferences::USER && kind != Fl_Preferences::SYSTEM) return path;
#ifdef AMIGA_PATHS
    const std::string base = kind == Fl_Preferences::USER ? "ENVARC:FLTK/" : "ENVARC:FLTK/System/";
#else
    const std::string base = kind == Fl_Preferences::USER ? std::string(home_directory_name()) + "/.fltk/" : "/etc/fltk/";
#endif
    snprintf(path, sizeof path, "%s%s/%s.prefs", base.c_str(), vendor && *vendor ? vendor : "unknown", application && *application ? application : "unknown");
    return path;
  }
  int open_uri(const char *uri, char *msg, int n) FL_OVERRIDE {
    const bool done = host_open_uri(uri);
    if (msg && n > 0) snprintf(msg, n, done ? "open %s" : "Nothing here opens %s", uri);
    return done;
  }
  int file_type(const char *f) FL_OVERRIDE { return filename_isdir(f) ? 5 /* Fl_File_Icon::DIRECTORY */ : 1; }
  void gettime(time_t *sec, int *usec) FL_OVERRIDE { struct timeval t; gettimeofday(&t, 0); *sec = t.tv_sec; *usec = (int)t.tv_usec; }
#ifdef AMIGA_PATHS
  int case_insensitive_filenames() FL_OVERRIDE { return 1; }
#endif
  int filename_isdir(const char *n) FL_OVERRIDE {
    const std::string o = in_order(n);
#ifdef AMIGA_PATHS
    if (o.empty()) return n && *n;   // the list of volumes
#endif
    struct stat s;
    return !o.empty() && ::stat(o.c_str(), &s) == 0 && (s.st_mode & S_IFMT) == S_IFDIR;
  }
  const char *filename_name(const char *b) FL_OVERRIDE {
    const char *q = b;
    for (const char *p = b; p && *p; ++p) {
      if (*p == '/') q = p + 1;
#ifdef AMIGA_PATHS
      if (*p == ':') q = p + 1;
#endif
    }
    return b ? q : 0;
  }
  // sorted, drawers with a "/" at the end
  int filename_list(const char *d, dirent ***list, int (*sort)(struct dirent **, struct dirent **), char *msg = 0, int msize = 0) FL_OVERRIDE {
    *list = 0;
    std::string base = in_order(d);
    DIR *dir = opendir(base.empty() ? "." : base.c_str());
    if (!dir) { if (msg) snprintf(msg, msize, "%s", strerror(errno)); return -1; }
    std::vector<dirent *> v;
    if (!base.empty() && base[base.size() - 1] != '/' && base[base.size() - 1] != ':') base += '/';
#ifdef AMIGA_PATHS
    if (!base.empty()) { dirent *e = (dirent *)calloc(1, sizeof(dirent) + 8); strcpy(e->d_name, "../"); v.push_back(e); }
#endif
    while (dirent *e = readdir(dir)) {
#ifdef AMIGA_PATHS
      if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
#endif
      const size_t n = strlen(e->d_name);
      dirent *c = (dirent *)calloc(1, sizeof(dirent) + n + 3);
      memcpy(c->d_name, e->d_name, n + 1);
      if (filename_isdir((base + e->d_name).c_str())) strcpy(c->d_name + n, "/");
      v.push_back(c);
    }
    closedir(dir);
    *list = (dirent **)calloc(v.size() + 1, sizeof(dirent *));
    for (size_t i = 0; i < v.size(); ++i) (*list)[i] = v[i];
    if (sort && v.size() > 1) qsort(*list, v.size(), sizeof(dirent *), (int (*)(const void *, const void *))sort);
    return (int)v.size();
  }
#ifdef AMIGA_PATHS
  int filename_absolute(char *to, int size, const char *from, const char *base) FL_OVERRIDE {
    if (strchr(from, ':') || !*from) {
      const std::string o = in_order(from);
      const bool same = o == from;
      strlcpy_(to, o.c_str(), size);
      return !same;
    }
    std::string b = base ? base : "";
    while (!strncmp(from, "../", 3) || !strcmp(from, "..") || !strncmp(from, "./", 2) || !strcmp(from, ".")) {
      const bool two = from[1] == '.';
      if (two) {
        while (!b.empty() && b[b.size() - 1] == '/') b.erase(b.size() - 1);
        const size_t k = b.find_last_of("/:");
        if (k != std::string::npos) b.erase(b[k] == ':' ? k + 1 : k);
      }
      from += two ? 2 : 1;
      if (*from == '/') ++from;
    }
    if (!b.empty() && *from && b[b.size() - 1] != '/' && b[b.size() - 1] != ':') b += '/';
    strlcpy_(to, (b + from).c_str(), size);
    return 1;
  }
  // on the same volume: without the drawers both have, and "../" for each other one of the base
  int filename_relative(char *to, int size, const char *from, const char *base) FL_OVERRIDE {
    const std::string f = in_order(from);
    std::string b = in_order(base);
    if (!b.empty() && b[b.size() - 1] != '/' && b[b.size() - 1] != ':') b += '/';
    size_t same = 0;
    for (size_t i = 0; i < f.size() && i < b.size() && tolower((uchar)f[i]) == tolower((uchar)b[i]); ++i) if (f[i] == '/' || f[i] == ':') same = i + 1;
    if (!same || f.find(':') == std::string::npos) { strlcpy_(to, from, size); return 0; }
    std::string r;
    for (size_t i = same; i < b.size(); ++i) if (b[i] == '/') r += "../";
    strlcpy_(to, (r + f.substr(same)).c_str(), size);
    return 1;
  }
  static void strlcpy_(char *to, const char *from, int size) { const std::string f = from; snprintf(to, size, "%s", f.c_str()); }
  const char *next_dir_sep(const char *s) FL_OVERRIDE { const char *a = strchr(s, ':'), *b = strchr(s, '/'); return a && (!b || a < b) ? a : b; }
#endif
  int file_browser_load_filesystem(Fl_File_Browser *b, char *, int, Fl_File_Icon *icon) FL_OVERRIDE {
#ifdef AMIGA_PATHS
    std::vector<std::string> v;
    host_volumes(v);
#else
    std::vector<std::string> v(1, "/");
#endif
    for (size_t i = 0; i < v.size(); ++i) b->add(v[i].c_str(), icon);
    return (int)v.size();
  }

  // threads: Fl::awake() from any of them; between Fl::lock() and Fl::unlock() they can use the rest too
  void lock_ring() FL_OVERRIDE { host_ring(true); }
  void unlock_ring() FL_OVERRIDE { host_ring(false); }
  void awake(void *m) FL_OVERRIDE { if (m) message_ = m; host_awake(); }
  int lock() FL_OVERRIDE { host_lock(true); return 0; }
  void unlock() FL_OVERRIDE { host_lock(false); }
  void *thread_message() FL_OVERRIDE { void *r = message_; message_ = 0; return r; }
  static void asked() { Fl_Awake_Handler f; void *d; while (Fl::get_awake_handler_(f, d) == 0) f(d); }

  double wait(double t) FL_OVERRIDE {
    t = Fl_System_Driver::wait(t);
    asked();
    if (t > 0) {
      Fl::flush();
      if (Fl::idle) t = 0; else { Fl_Timeout::elapse_timeouts(); t = Fl_Timeout::time_to_wait(t); }
    }
    Fl::screen_driver()->open_display();
    const bool any = host_wait(t > 0 ? t : 0);
    asked();
    if (t <= 0) Fl::flush();
    return any;
  }
  int ready() FL_OVERRIDE {
    Fl_Timeout::elapse_timeouts();
    return Fl_Timeout::time_to_wait(1.0) <= 0 || host_pending();
  }
};
Fl_System_Driver *Fl_System_Driver::newSystemDriver() { return new Fl_Soft_System_Driver; }

// ---------------------------------------------------------------- drawing into a picture
class Fl_Soft_Image_Surface_Driver : public Fl_Image_Surface_Driver {
  SoftCanvas *mask_bg_;
  std::vector<uint32_t> mask_;
  Window before_;
public:
  Fl_Soft_Image_Surface_Driver(int w, int h, int high, Fl_Offscreen off) : Fl_Image_Surface_Driver(w, h, high, off), mask_bg_(0), before_(0) {
    const float s = off ? (float)((SoftCanvas *)off)->scale : high ? Fl_Graphics_Driver::default_driver().scale() : 1;
    if (!off) offscreen = (Fl_Offscreen) new SoftCanvas((int)ceil(w * (double)s - 0.01), (int)ceil(h * (double)s - 0.01), s);
    Fl_Soft_Graphics_Driver *d = new Fl_Soft_Graphics_Driver;
    d->canvas((SoftCanvas *)offscreen);
    d->scale(s);
    driver(d);
  }
  ~Fl_Soft_Image_Surface_Driver() { if (offscreen && !external_offscreen) delete (SoftCanvas *)offscreen; delete mask_bg_; delete driver(); }
  void set_current() FL_OVERRIDE { Fl_Surface_Device::set_current(); before_ = fl_window; fl_window = (Window)offscreen; }
  void end_current() FL_OVERRIDE { fl_window = before_; Fl_Surface_Device::end_current(); }
  void translate(int x, int y) FL_OVERRIDE { ((Fl_Soft_Graphics_Driver *)driver())->shift(x, y); }
  void untranslate() FL_OVERRIDE { ((Fl_Soft_Graphics_Driver *)driver())->unshift(); }
  Fl_RGB_Image *image() FL_OVERRIDE {
    SoftCanvas *c = (SoftCanvas *)offscreen;
    if (mask_bg_) {   // what was drawn since shows through the mask, over what was there
      for (size_t i = 0; i < c->p.size(); ++i) {
        const uint32_t a = mask_[i], n = c->p[i], o = mask_bg_->p[i];
        uint32_t r = 0;
        for (int s = 0; s < 24; s += 8) r |= (((n >> s & 255) * a + (o >> s & 255) * (255 - a)) / 255) << s;
        c->p[i] = r;
      }
      delete mask_bg_;
      mask_bg_ = 0;
    }
    uchar *d = new uchar[c->p.size() * 3];
    for (size_t i = 0; i < c->p.size(); ++i) { d[i * 3] = (uchar)(c->p[i] >> 16); d[i * 3 + 1] = (uchar)(c->p[i] >> 8); d[i * 3 + 2] = (uchar)c->p[i]; }
    Fl_RGB_Image *r = new Fl_RGB_Image(d, c->w, c->h, 3);
    r->alloc_array = 1;
    return r;
  }
  void mask(const Fl_RGB_Image *m) FL_OVERRIDE {
    SoftCanvas *c = (SoftCanvas *)offscreen;
    Fl_RGB_Image *s = m->data_w() == c->w && m->data_h() == c->h ? 0 : (Fl_RGB_Image *)m->copy(c->w, c->h);
    const Fl_RGB_Image *u = s ? s : m;
    mask_.resize(c->p.size());
    const int L = u->ld() ? u->ld() : u->data_w() * u->d();
    for (int y = 0; y < c->h; ++y)
      for (int x = 0; x < c->w; ++x) {
        const uchar *q = u->array + (long)y * L + x * u->d();
        mask_[(size_t)y * c->w + x] = u->d() < 3 ? q[0] : (q[0] + q[1] + q[2]) / 3;
      }
    delete s;
    delete mask_bg_;
    mask_bg_ = new SoftCanvas(*c);
  }
};
Fl_Image_Surface_Driver *Fl_Image_Surface_Driver::newImageSurfaceDriver(int w, int h, int high, Fl_Offscreen off) { return new Fl_Soft_Image_Surface_Driver(w, h, high, off); }

class Fl_Soft_Copy_Surface_Driver : public Fl_Copy_Surface_Driver {   // (pictures do not go to the clipboard)
  SoftCanvas c_;
public:
  Fl_Soft_Copy_Surface_Driver(int w, int h) : Fl_Copy_Surface_Driver(w, h), c_(w, h) { Fl_Soft_Graphics_Driver *d = new Fl_Soft_Graphics_Driver; d->canvas(&c_); driver(d); }
  ~Fl_Soft_Copy_Surface_Driver() { delete driver(); }
  void set_current() FL_OVERRIDE { Fl_Surface_Device::set_current(); }
  void translate(int x, int y) FL_OVERRIDE { ((Fl_Soft_Graphics_Driver *)driver())->shift(x, y); }
  void untranslate() FL_OVERRIDE { ((Fl_Soft_Graphics_Driver *)driver())->unshift(); }
};
Fl_Copy_Surface_Driver *Fl_Copy_Surface_Driver::newCopySurfaceDriver(int w, int h) { return new Fl_Soft_Copy_Surface_Driver(w, h); }

Fl_Graphics_Driver *Fl_Graphics_Driver::newMainGraphicsDriver() { return new Fl_Soft_Graphics_Driver; }

static Fl_Surface_Device *g_first = Fl_Surface_Device::surface();   // widgets measure texts before there is a window
Fl_Surface_Device *fl_soft_surface() { return g_first; }

// ---------------------------------------------------------------- choosing files: FLTK's own window
Fl_Native_File_Chooser::Fl_Native_File_Chooser(int val) { platform_fnfc = new Fl_Native_File_Chooser_FLTK_Driver(val); }
