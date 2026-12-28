//
// Graphics driver of the platform "Soft"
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

#include <config.h>
#include "Fl_Soft_Graphics_Driver.H"

#include <FL/Fl.H>
#include <FL/Fl_Bitmap.H>
#include <FL/Fl_Pixmap.H>
#include <FL/Fl_RGB_Image.H>
#include <FL/fl_draw.H>
#include <FL/fl_utf8.h>
#include <FL/platform.H>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#if defined(__amigaos4__) || defined(__MORPHOS__) || defined(__AROS__)
#define AMIGA_FONTS 1
#endif

// ---------------------------------------------------------------- fonts
static Fl_Fontdesc built_in_table[] = {
  {"Sans"}, {"SansBold"}, {"SansItalic"}, {"SansBoldItalic"}, {"Mono"}, {"MonoBold"}, {"MonoItalic"}, {"MonoBoldItalic"},
  {"Serif"}, {"SerifBold"}, {"SerifItalic"}, {"SerifBoldItalic"}, {"Sans"}, {"Mono"}, {"MonoBold"}, {"Sans"},
};
FL_EXPORT Fl_Fontdesc *fl_fonts = built_in_table;

// Where the files are: the drawer given by the program or by FLTK_FONTS, or "fonts" beside the program. What is not there is taken from the DejaVu fonts of the
// system, which AROS, MorphOS and AmigaOS 4 bring: a program without a drawer of its own works too.
static std::string first_drawer() {
  if (const char *e = getenv("FLTK_FONTS")) return std::string(e) + "/";
#ifdef AMIGA_FONTS
  return "PROGDIR:fonts/";
#else
  return "fonts/";
#endif
}
static std::string &drawer() { static std::string d = first_drawer(); return d; }
void fl_soft_fonts(const char *folder) {
  drawer() = folder;
  if (!drawer().empty() && drawer()[drawer().size() - 1] != '/' && drawer()[drawer().size() - 1] != ':') drawer() += '/';
}
static bool there(const std::string &file) {
  FILE *f = fopen(file.c_str(), "rb");
  if (f) fclose(f);
  return f != 0;
}
// The file of a typeface. Its name may also be that of a file: Fl::set_font(FL_FREE_FONT, "Work:Fonts/x.ttf"). "": there is none
static std::string file_of(const std::string &name) {
  if (name.find_first_of(":/") != std::string::npos) return there(name) ? name : "";
  const std::string own = drawer() + name + ".ttf";
  if (there(own)) return own;
#ifdef AMIGA_FONTS
  static const char *const names[][2] = {
    {"Sans", "DejaVuSans"}, {"SansBold", "DejaVuSans-Bold"}, {"SansItalic", "DejaVuSans-Oblique"}, {"SansBoldItalic", "DejaVuSans-BoldOblique"},
    {"Mono", "DejaVuSansMono"}, {"MonoBold", "DejaVuSansMono-Bold"}, {"MonoItalic", "DejaVuSansMono-Oblique"}, {"MonoBoldItalic", "DejaVuSansMono-BoldOblique"},
    {"Serif", "DejaVuSerif"}, {"SerifBold", "DejaVuSerif-Bold"}, {"SerifItalic", "DejaVuSerif-Italic"}, {"SerifBoldItalic", "DejaVuSerif-BoldItalic"}};
  static const char *const drawers[] = {"FONTS:_ttf/", "FONTS:TrueType/", "FONTS:_TRUETYPE/"};
  std::string known = name;
  for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) if (name == names[i][0]) known = names[i][1];
  std::string spaced = known;   // "DejaVu Sans Mono-Bold": the names some versions have
  if (spaced.compare(0, 6, "DejaVu") == 0) {
    spaced.insert(6, " ");
    const size_t m = spaced.find("SansMono");
    if (m != std::string::npos) spaced.insert(m + 4, " ");
  }
  for (size_t i = 0; i < sizeof drawers / sizeof drawers[0]; ++i) {
    if (there(drawers[i] + known + ".ttf")) return drawers[i] + known + ".ttf";
    if (spaced != known && there(drawers[i] + spaced + ".ttf")) return drawers[i] + spaced + ".ttf";
  }
#endif
  return "";
}

namespace {
FT_Library library() { static FT_Library l = 0; if (!l) FT_Init_FreeType(&l); return l; }
struct Face { FT_Face f; bool bold, slant; };   // bold, slant: to be imitated, the file has another style
Face open_face(const std::string &name) {
  static std::map<std::string, Face> known;
  std::map<std::string, Face>::iterator k = known.find(name);
  if (k != known.end()) return k->second;
  Face r = {0, false, false};
  // the file itself, else the nearest there is
  std::vector<std::string> tries(1, name);
  std::string base = name;
  if (base.size() > 6 && base.compare(base.size() - 6, 6, "Italic") == 0) { base.erase(base.size() - 6); tries.push_back(base); }
  if (base.size() > 4 && base.compare(base.size() - 4, 4, "Bold") == 0) { base.erase(base.size() - 4); tries.push_back(base); }
  tries.push_back("Sans");
  for (size_t i = 0; i < tries.size() && !r.f; ++i) {
    const std::string file = file_of(tries[i]);
    if (file.empty() || FT_New_Face(library(), file.c_str(), 0, &r.f) != 0) { r.f = 0; continue; }
    r.slant = name.find("Italic") != std::string::npos && tries[i].find("Italic") == std::string::npos;
    r.bold = name.find("Bold") != std::string::npos && tries[i].find("Bold") == std::string::npos;
  }
  known[name] = r;
  return r;
}
const std::vector<std::string> &fallbacks() {   // Fallback.ttf, Fallback2.ttf...
  static std::vector<std::string> v;
  static bool looked = false;
  if (!looked) {
    looked = true;
    for (int i = 1; i < 6; ++i) {
      char n[24];
      snprintf(n, sizeof n, i == 1 ? "Fallback" : "Fallback%d", i);
      if (there(drawer() + n + ".ttf")) v.push_back(n);
    }
  }
  return v;
}
}  // namespace


Fl_Soft_Font_Descriptor::Fl_Soft_Font_Descriptor(Fl_Font f, Fl_Fontsize s) : Fl_Font_Descriptor("", s), height(s), face_(f) {
  const Face a = open_face(fl_fonts[f].name);
  ascent = s * 4 / 5;
  descent = s - ascent;
  if (a.f && FT_Set_Pixel_Sizes(a.f, 0, s) == 0) {
    ascent = (int)((a.f->size->metrics.ascender + 63) >> 6);
    descent = (int)((-a.f->size->metrics.descender + 63) >> 6);
  }
  height = ascent + descent;
}

const SoftGlyph &Fl_Soft_Font_Descriptor::glyph(unsigned code) {
  std::map<unsigned, SoftGlyph>::iterator k = cache_.find(code);
  if (k != cache_.end()) return k->second;
  if (cache_.size() > 3000) cache_.clear();
  SoftGlyph &g = cache_[code];
  g.w = g.h = g.left = g.top = 0;
  g.advance = 0;
  if (code == 0xFE0F || code == 0x200B || code == 0x200D) return g;
  Face a = open_face(fl_fonts[face_].name);
  if (!a.f) { g.advance = size / 2.f; return g; }
  FT_UInt i = FT_Get_Char_Index(a.f, code);
  if (!i) {
    std::string other = fl_fonts[face_].name[0] == 'M' ? "Sans" : "Mono";
    std::vector<std::string> f = fallbacks();
    f.push_back(other);
    for (size_t n = 0; n < f.size() && !i; ++n) {
      const Face b = open_face(f[n]);
      const FT_UInt j = b.f ? FT_Get_Char_Index(b.f, code) : 0;
      if (j) { i = j; a = b; }
    }
  }
  if (FT_Set_Pixel_Sizes(a.f, 0, size) || FT_Load_Glyph(a.f, i, FT_LOAD_TARGET_LIGHT | FT_LOAD_NO_BITMAP)) { g.advance = size / 2.f; return g; }
  FT_GlyphSlot s = a.f->glyph;
  g.advance = floorf(s->advance.x / 64.f + 0.5f);
  if (s->format == FT_GLYPH_FORMAT_OUTLINE) {
    if (a.slant) { FT_Matrix m = {0x10000, 0x3700, 0, 0x10000}; FT_Outline_Transform(&s->outline, &m); }
    if (a.bold) { FT_Outline_Embolden(&s->outline, size * 64 / 24); g.advance += size > 18 ? 1 : 0; }
  }
  if (FT_Render_Glyph(s, FT_RENDER_MODE_NORMAL)) return g;
  g.w = (int)s->bitmap.width; g.h = (int)s->bitmap.rows; g.left = s->bitmap_left; g.top = s->bitmap_top;
  g.a.resize((size_t)g.w * g.h);
  for (int y = 0; y < g.h; ++y) memcpy(&g.a[(size_t)y * g.w], s->bitmap.buffer + (long)y * s->bitmap.pitch, g.w);
  return g;
}

Fl_Soft_Font_Descriptor *Fl_Soft_Graphics_Driver::face() {
  if (!font_descriptor()) font(FL_HELVETICA, FL_NORMAL_SIZE);
  return (Fl_Soft_Font_Descriptor *)font_descriptor();
}
// The descriptors are those of sizes in pixels
void Fl_Soft_Graphics_Driver::font(Fl_Font f, Fl_Fontsize s) {
  if (f == -1) { Fl_Graphics_Driver::font(0, 0); return; }   // (forget the current one)
  if (s < 1) s = 1;
  const Fl_Fontsize real = std::max(1, (int)(s * scale() + 0.01f));   // (downwards: what fits at 100 % does then)
  if (font_descriptor() && f == Fl_Graphics_Driver::font() && s == size() && font_descriptor()->size == real) return;
  Fl_Graphics_Driver::font(f, s);
  Fl_Fontdesc *t = fl_fonts + (f < FL_FREE_FONT && f >= 0 && fl_fonts[f].name ? f : 0);
  Fl_Font_Descriptor *d = t->first;
  while (d && d->size != real) d = d->next;
  if (!d) { d = new Fl_Soft_Font_Descriptor((Fl_Font)(t - fl_fonts), real); d->next = t->first; t->first = d; }
  font_descriptor(d);
}
void Fl_Soft_Graphics_Driver::scale(float f) {
  if (f == scale()) return;
  Fl_Graphics_Driver::scale(f);
  if (font_descriptor()) font(Fl_Graphics_Driver::font(), size());
  restore_clip();
}
int Fl_Soft_Graphics_Driver::height() { return (int)(face()->height / scale() + 0.5f); }
int Fl_Soft_Graphics_Driver::descent() { return (int)(face()->descent / scale() + 0.5f); }
double Fl_Soft_Graphics_Driver::width(unsigned int c) { return face()->glyph(c).advance / scale(); }
double Fl_Soft_Graphics_Driver::width(const char *s, int n) {
  double w = 0;
  Fl_Soft_Font_Descriptor *f = face();
  for (const char *e = s + n; s < e;) { int l = 1; const unsigned c = fl_utf8decode(s, e, &l); w += f->glyph(c).advance; s += l < 1 ? 1 : l; }
  return w / scale();
}
void Fl_Soft_Graphics_Driver::text_extents(const char *s, int n, int &dx, int &dy, int &w, int &h) {
  Fl_Soft_Font_Descriptor *f = face();
  float x = 0;
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool any = false;
  for (const char *e = s + n; s < e;) {
    int l = 1;
    const unsigned c = fl_utf8decode(s, e, &l);
    const SoftGlyph &g = f->glyph(c);
    if (g.w > 0) {
      const int a = (int)x + g.left, b = -g.top;
      if (!any) { x0 = a; y0 = b; x1 = a + g.w; y1 = b + g.h; any = true; }
      x0 = std::min(x0, a); y0 = std::min(y0, b); x1 = std::max(x1, a + g.w); y1 = std::max(y1, b + g.h);
    }
    x += g.advance;
    s += l < 1 ? 1 : l;
  }
  const double k = scale();
  dx = (int)floor(x0 / k); dy = (int)floor(y0 / k); w = (int)ceil(x1 / k) - dx; h = (int)ceil(y1 / k) - dy;
}
void Fl_Soft_Graphics_Driver::draw(const char *s, int n, int x, int y) { text(s, n, soft_px(x + ox_, scale()), soft_px(y + oy_, scale())); }
void Fl_Soft_Graphics_Driver::draw(const char *s, int n, float x, float y) { text(s, n, (int)floor((x + ox_) * scale() + 0.5), (int)floor((y + oy_) * scale() + 0.5)); }
void Fl_Soft_Graphics_Driver::text(const char *s, int n, int x, int y) {
  if (!cv_) return;
  Fl_Soft_Font_Descriptor *f = face();
  float at = 0;
  for (const char *e = s + n; s < e;) {
    int l = 1;
    const unsigned c = fl_utf8decode(s, e, &l);
    const SoftGlyph &g = f->glyph(c);
    if (g.w > 0) { const SoftRect r = {x + (int)at + g.left, y - g.top, g.w, g.h}; soft_mask(*cv_, clip_, &g.a[0], g.w, r, rgb_, alpha_); }
    at += g.advance;
    s += l < 1 ? 1 : l;
  }
}
void Fl_Soft_Graphics_Driver::draw(int angle, const char *s, int n, int x, int y) {   // turned to the left by quarters; other angles to the nearest
  angle = ((angle % 360) + 360 + 45) % 360 / 90;
  if (!angle) { draw(s, n, x, y); return; }
  if (!cv_) return;
  x = soft_px(x + ox_, scale()); y = soft_px(y + oy_, scale());
  Fl_Soft_Font_Descriptor *f = face();
  float at = 0;
  for (const char *e = s + n; s < e;) {
    int l = 1;
    const unsigned c = fl_utf8decode(s, e, &l);
    const SoftGlyph &g = f->glyph(c);
    if (g.w > 0) {
      const bool side = angle != 2;
      const int W = side ? g.h : g.w, H = side ? g.w : g.h, a = (int)at + g.left, b = -g.top;   // the glyph's box is (a, b, g.w, g.h) along the text
      std::vector<unsigned char> t((size_t)W * H);
      for (int v = 0; v < g.h; ++v)
        for (int u = 0; u < g.w; ++u)
          t[angle == 1 ? (size_t)(g.w - 1 - u) * W + v : angle == 3 ? (size_t)u * W + (g.h - 1 - v) : (size_t)(g.h - 1 - v) * W + (g.w - 1 - u)] = g.a[(size_t)v * g.w + u];
      const SoftRect r = {x + (angle == 1 ? b : angle == 3 ? -b - g.h : -a - g.w), y + (angle == 1 ? -a - g.w : angle == 3 ? a : -b - g.h), W, H};
      soft_mask(*cv_, clip_, &t[0], W, r, rgb_, alpha_);
    }
    at += g.advance;
    s += l < 1 ? 1 : l;
  }
}
const char *Fl_Soft_Graphics_Driver::get_font_name(Fl_Font f, int *ap) {
  const char *n = fl_fonts[f].name;
  if (ap) *ap = (strstr(n, "Bold") ? FL_BOLD : 0) | (strstr(n, "Italic") ? FL_ITALIC : 0);
  return n;
}
int Fl_Soft_Graphics_Driver::get_font_sizes(Fl_Font, int *&s) { static int any[1] = {0}; s = any; return 1; }
const char *Fl_Soft_Graphics_Driver::font_name(int n) { return fl_fonts[n].name; }
void Fl_Soft_Graphics_Driver::font_name(int n, const char *name) {
  if (n < 0 || n >= FL_FREE_FONT) return;
  fl_fonts[n].name = name;   // (what was made with the old one is still in use somewhere)
  fl_fonts[n].first = 0;
  font_descriptor(0);
}
Fl_Fontdesc *Fl_Soft_Graphics_Driver::calc_fl_fonts(void) { return built_in_table; }

// ---------------------------------------------------------------- the state
Fl_Soft_Graphics_Driver::Fl_Soft_Graphics_Driver() : cv_(0), thin_(true), rgb_(0), alpha_(255), ox_(0), oy_(0) {
  pen_.width = 1; pen_.cap = 2; pen_.join = 0;
  what = NONE;
  restore_clip();
}
void Fl_Soft_Graphics_Driver::shift(int x, int y) {
  const SoftPoint p = {(double)x, (double)y};
  shifts_.push_back(p);
  if (rstackptr < region_stack_max) ++rstackptr;   // the clip of before is that of other coordinates
  rstack[rstackptr] = 0;
  if (units_.r.size()) { SoftRegion *k = new SoftRegion(units_); rstack[rstackptr] = k; }   // clips are kept in those of the canvas
  ox_ += x; oy_ += y;
}
void Fl_Soft_Graphics_Driver::unshift() {
  if (shifts_.empty()) return;
  ox_ -= (int)shifts_.back().x; oy_ -= (int)shifts_.back().y;
  shifts_.pop_back();
  pop_clip();
}
void Fl_Soft_Graphics_Driver::color(uchar r, uchar g, uchar b) { Fl_Graphics_Driver::color(fl_rgb_color(r, g, b)); rgb_ = (uint32_t)r << 16 | (uint32_t)g << 8 | b; alpha_ = 255; }
extern FL_EXPORT unsigned fl_cmap[256];
void Fl_Soft_Graphics_Driver::color(Fl_Color i) {
  Fl_Graphics_Driver::color(i);
  if (i & 0xFFFFFF00) { rgb_ = i >> 8; alpha_ = 255; }
  else { const unsigned c = fl_cmap[i]; rgb_ = (c >> 8) & 0xFFFFFF; alpha_ = 255 - (int)(c & 0xFF); }   // (0 is opaque there)
}
void Fl_Soft_Graphics_Driver::line_style(int style, int width, char *dashes) {
  thin_ = !(style & 0xFF) && !(dashes && *dashes) && width <= 1;
  if (width < 1) width = 1;
  pen_.width = width;
  const int cap = style & 0xF00, join = style & 0xF000;
  pen_.cap = cap == FL_CAP_ROUND ? 1 : cap == FL_CAP_SQUARE || (thin_ && !style) ? 2 : 0;
  pen_.join = join == FL_JOIN_ROUND ? 1 : join == FL_JOIN_BEVEL ? 2 : 0;
  pen_.dash.clear();
  if (dashes && *dashes) for (; *dashes; ++dashes) pen_.dash.push_back((unsigned char)*dashes);
  else {
    static const double flat[5][7] = {{0}, {3, 1, 0}, {1, 1, 0}, {3, 1, 1, 1, 0}, {3, 1, 1, 1, 1, 1, 0}};
    static const double caps[5][7] = {{0}, {2, 2, 0}, {0.01, 1.99, 0}, {2, 2, 0.01, 1.99, 0}, {2, 2, 0.01, 1.99, 0.01, 1.99, 0}};
    const int s = style & 0xFF;
    if (s > 0 && s < 5) for (const double *d = pen_.cap ? caps[s] : flat[s]; *d > 0; ++d) pen_.dash.push_back(*d * width);
  }
  if (pen_.dash.size() % 2) { const std::vector<double> once = pen_.dash; pen_.dash.insert(pen_.dash.end(), once.begin(), once.end()); }
}

// ---------------------------------------------------------------- clipping: in the coordinates of the canvas
Fl_Region Fl_Soft_Graphics_Driver::XRectangleRegion(int x, int y, int w, int h) { SoftRegion *r = new SoftRegion; const SoftRect a = {x, y, w, h}; r->add(a); return r; }
void Fl_Soft_Graphics_Driver::add_rectangle_to_region(Fl_Region r, int x, int y, int w, int h) { const SoftRect a = {x, y, w, h}; ((SoftRegion *)r)->add(a); }
void Fl_Soft_Graphics_Driver::XDestroyRegion(Fl_Region r) { delete (SoftRegion *)r; }
void Fl_Soft_Graphics_Driver::restore_clip() {
  fl_clip_state_number++;
  const SoftRect all = {-30000, -30000, 60000, 60000};
  if (rstack[rstackptr]) units_ = *(SoftRegion *)rstack[rstackptr]; else units_.r.assign(1, all);
  clip_ = units_;
  if (scale() != 1) for (size_t i = 0; i < clip_.r.size(); ++i) clip_.r[i] = soft_px(clip_.r[i], scale());
}
void Fl_Soft_Graphics_Driver::push_clip(int x, int y, int w, int h) {
  SoftRegion *r = new SoftRegion;
  const SoftRect a = {x + ox_, y + oy_, w, h};
  if (w > 0 && h > 0) *r = units_.cut(a);
  if (rstackptr < region_stack_max) rstack[++rstackptr] = r;
  else { Fl::warning("Fl_Soft_Graphics_Driver::push_clip: clip stack overflow!\n"); delete r; }
  restore_clip();
}
int Fl_Soft_Graphics_Driver::clip_box(int x, int y, int w, int h, int &X, int &Y, int &W, int &H) {
  X = x; Y = y; W = w; H = h;
  const SoftRect a = {x + ox_, y + oy_, w, h}, b = units_.cut(a).box();
  if (b.w < 1 || b.h < 1) { W = H = 0; return 2; }
  X = b.x - ox_; Y = b.y - oy_; W = b.w; H = b.h;
  return X != x || Y != y || W != w || H != h;
}
int Fl_Soft_Graphics_Driver::not_clipped(int x, int y, int w, int h) {
  const SoftRect a = {x + ox_, y + oy_, w, h};
  if (cv_ && (a.x + a.w <= 0 || a.y + a.h <= 0 || a.x * scale() >= cv_->w || a.y * scale() >= cv_->h)) return 0;
  return !units_.cut(a).r.empty();
}

// ---------------------------------------------------------------- lines and shapes
void Fl_Soft_Graphics_Driver::point(int x, int y) { rectf(x, y, 1, 1); }
void Fl_Soft_Graphics_Driver::rectf(int x, int y, int w, int h) {
  if (!cv_ || w < 1 || h < 1) return;
  SoftRect r = px(x, y, w, h);
  if (r.w < 1) r.w = 1;   // (below 100 % a thin line stays one)
  if (r.h < 1) r.h = 1;
  soft_rect(*cv_, clip_, r, rgb_, alpha_);
}
void Fl_Soft_Graphics_Driver::rect(int x, int y, int w, int h) {
  if (w < 1 || h < 1) return;
  if (!thin_) { loop(x, y, x + w - 1, y, x + w - 1, y + h - 1, x, y + h - 1); return; }
  rectf(x, y, w, 1);
  if (h > 1) rectf(x, y + h - 1, w, 1);
  if (h > 2) { rectf(x, y + 1, 1, h - 2); if (w > 1) rectf(x + w - 1, y + 1, 1, h - 2); }
}
// The frame of a selection. FLTK puts back what was under it, unit by unit: nothing may go over these
void Fl_Soft_Graphics_Driver::overlay_rect(int x, int y, int w, int h) {
  if (w < 1 || h < 1) return;
  if (thin_ || pen_.dash.size() < 2) { rect(x, y, w, h); return; }
  const int on = std::max(1, (int)(pen_.dash[0] + 0.5)), step = on + std::max(1, (int)(pen_.dash[1] + 0.5));
  for (int i = 0; i < w; i += step) { rectf(x + i, y, std::min(on, w - i), 1); if (h > 1) rectf(x + i, y + h - 1, std::min(on, w - i), 1); }
  for (int i = 0; i < h; i += step) { rectf(x, y + i, 1, std::min(on, h - i)); if (w > 1) rectf(x + w - 1, y + i, 1, std::min(on, h - i)); }
}
void Fl_Soft_Graphics_Driver::line(int x, int y, int x1, int y1) {
  if (!cv_) return;
  if (thin_ && (x == x1 || y == y1)) { rectf(std::min(x, x1), std::min(y, y1), abs(x1 - x) + 1, abs(y1 - y) + 1); return; }
  if (thin_ && scale() == 1) { soft_line(*cv_, clip_, x + ox_, y + oy_, x1 + ox_, y1 + oy_, rgb_, alpha_); return; }
  path_.assign(1, SoftPath()); add(x, y); add(x1, y1); stroke(false);
}
void Fl_Soft_Graphics_Driver::line(int x, int y, int x1, int y1, int x2, int y2) {
  if (thin_) { line(x, y, x1, y1); line(x1, y1, x2, y2); return; }
  path_.assign(1, SoftPath()); add(x, y); add(x1, y1); add(x2, y2); stroke(false);
}
void Fl_Soft_Graphics_Driver::loop(int x0, int y0, int x1, int y1, int x2, int y2) { path_.assign(1, SoftPath()); add(x0, y0); add(x1, y1); add(x2, y2); stroke(true); }
void Fl_Soft_Graphics_Driver::loop(int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3) {
  path_.assign(1, SoftPath()); add(x0, y0); add(x1, y1); add(x2, y2); add(x3, y3); stroke(true);
}
void Fl_Soft_Graphics_Driver::polygon(int x0, int y0, int x1, int y1, int x2, int y2) { path_.assign(1, SoftPath()); add(x0, y0); add(x1, y1); add(x2, y2); fill(false); }
void Fl_Soft_Graphics_Driver::polygon(int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3) {
  path_.assign(1, SoftPath()); add(x0, y0); add(x1, y1); add(x2, y2); add(x3, y3); fill(false);
}
void Fl_Soft_Graphics_Driver::stroke(bool closed) {
  if (cv_) {
    SoftPen real = pen_;
    real.width = std::max(1.0, pen_.width * scale());
    for (size_t i = 0; i < real.dash.size(); ++i) real.dash[i] *= scale();
    soft_stroke(*cv_, clip_, path_, closed, real, rgb_, alpha_);
  }
  path_.assign(1, SoftPath());
}
void Fl_Soft_Graphics_Driver::fill(bool evenodd) { if (cv_) soft_fill(*cv_, clip_, path_, evenodd, rgb_, alpha_); path_.assign(1, SoftPath()); }

void Fl_Soft_Graphics_Driver::transformed_vertex(double x, double y) { if (path_.empty()) path_.assign(1, SoftPath()); add(x, y); }
void Fl_Soft_Graphics_Driver::vertex(double x, double y) { transformed_vertex(x * m.a + y * m.c + m.x, x * m.b + y * m.d + m.y); }
void Fl_Soft_Graphics_Driver::gap() { if (!path_.empty() && !path_.back().empty()) path_.push_back(SoftPath()); }
void Fl_Soft_Graphics_Driver::curve(double X0, double Y0, double X1, double Y1, double X2, double Y2, double X3, double Y3) {
  const double L = hypot(transform_dx(X1 - X0, Y1 - Y0), transform_dy(X1 - X0, Y1 - Y0)) + hypot(transform_dx(X2 - X1, Y2 - Y1), transform_dy(X2 - X1, Y2 - Y1)) +
                   hypot(transform_dx(X3 - X2, Y3 - Y2), transform_dy(X3 - X2, Y3 - Y2));
  const int k = std::min(200, 4 + (int)(sqrt(L * scale()) * 1.5));
  for (int i = 0; i <= k; ++i) {
    const double t = (double)i / k, u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
    vertex(a * X0 + b * X1 + c * X2 + d * X3, a * Y0 + b * Y1 + c * Y2 + d * Y3);
  }
}
void Fl_Soft_Graphics_Driver::arc(double x, double y, double r, double a1, double a2) {   // counted from three o'clock, against the clock
  const double R = std::max(hypot(transform_dx(r, 0), transform_dy(r, 0)), hypot(transform_dx(0, r), transform_dy(0, r)));
  const int k = std::max(2, (int)(fabs(a2 - a1) / 360 * (12 + 6 * sqrt(R * scale()))));
  for (int i = 0; i <= k; ++i) { const double a = (a1 + (a2 - a1) * i / k) * M_PI / 180; vertex(x + r * cos(a), y - r * sin(a)); }
}
void Fl_Soft_Graphics_Driver::circle(double x, double y, double r) {
  if (what == NONE) { path_.assign(1, SoftPath()); arc(x, y, r, 0, 360); path_.back().pop_back(); stroke(true); }
  else { arc(x, y, r, 0, 360); if (what == LINE || what == LOOP) {} }
}
void Fl_Soft_Graphics_Driver::arc(int x, int y, int w, int h, double a1, double a2) {
  if (w <= 1 || h <= 1) return;
  const std::vector<SoftPath> keep = path_;
  path_.assign(1, SoftPath());
  const double cx = x + w / 2.0 - 0.5, cy = y + h / 2.0 - 0.5, rx = (w - 1) / 2.0, ry = (h - 1) / 2.0;
  const bool whole = fabs(a2 - a1) >= 360;
  const int k = std::max(2, (int)(std::min(1.0, fabs(a2 - a1) / 360) * (12 + 6 * sqrt(std::max(rx, ry) * scale()))));
  for (int i = 0; i < k + (whole ? 0 : 1); ++i) { const double a = (a1 + (a2 - a1) * i / k) * M_PI / 180; add(cx + rx * cos(a), cy - ry * sin(a)); }
  stroke(whole);
  path_ = keep;
}
void Fl_Soft_Graphics_Driver::pie(int x, int y, int w, int h, double a1, double a2) {
  if (w < 1 || h < 1) return;
  const std::vector<SoftPath> keep = path_;
  path_.assign(1, SoftPath());
  const double cx = x + w / 2.0 - 0.5, cy = y + h / 2.0 - 0.5, rx = w / 2.0, ry = h / 2.0;
  const int k = std::max(2, (int)(std::min(1.0, fabs(a2 - a1) / 360) * (12 + 6 * sqrt(std::max(rx, ry) * scale()))));
  if (fabs(a2 - a1) < 360) add(cx, cy);
  for (int i = 0; i <= k; ++i) { const double a = (a1 + (a2 - a1) * i / k) * M_PI / 180; add(cx + rx * cos(a), cy - ry * sin(a)); }
  fill(false);
  path_ = keep;
}
void Fl_Soft_Graphics_Driver::end_points() {
  for (size_t i = 0; i < path_.size(); ++i)
    for (size_t k = 0; k < path_[i].size(); ++k) {
      const int d = std::max(1, (int)(scale() + 0.5f));
      const SoftRect r = {(int)floor(path_[i][k].x - (d - 1) / 2.0), (int)floor(path_[i][k].y - (d - 1) / 2.0), d, d};
      if (cv_) soft_rect(*cv_, clip_, r, rgb_, alpha_);
    }
  start(NONE);
}
void Fl_Soft_Graphics_Driver::end_line() { stroke(false); what = NONE; }
void Fl_Soft_Graphics_Driver::end_loop() { stroke(true); what = NONE; }
void Fl_Soft_Graphics_Driver::end_polygon() { fill(false); what = NONE; }
void Fl_Soft_Graphics_Driver::end_complex_polygon() { fill(true); what = NONE; }

// ---------------------------------------------------------------- pictures
namespace {
struct Cached { int w, h; std::vector<uint32_t> argb; };
void line_of(const uchar *s, int d, int w, uint32_t *o) {   // d: 1 grey, 2 grey and alpha, 3 RGB, 4 RGBA; the distance too
  for (int x = 0; x < w; ++x, s += d)
    switch (d) {
      case 1: o[x] = 0xFF000000u | s[0] * 0x10101u; break;
      case 2: o[x] = (uint32_t)s[1] << 24 | s[0] * 0x10101u; break;
      case 3: o[x] = 0xFF000000u | (uint32_t)s[0] << 16 | (uint32_t)s[1] << 8 | s[2]; break;
      default: o[x] = (uint32_t)s[3] << 24 | (uint32_t)s[0] << 16 | (uint32_t)s[1] << 8 | s[2]; break;
    }
}
Cached *convert(const Fl_RGB_Image *i) {
  Cached *c = new Cached;
  c->w = i->data_w(); c->h = i->data_h();
  c->argb.resize((size_t)c->w * c->h);
  const int L = i->ld() ? i->ld() : c->w * i->d();
  if (i->array) for (int y = 0; y < c->h; ++y) line_of(i->array + (long)y * L, i->d(), c->w, &c->argb[(size_t)y * c->w]);
  return c;
}
}  // namespace

void Fl_Soft_Graphics_Driver::show(const std::vector<uint32_t> &argb, int w, int h, int X, int Y, int W, int H, int cx, int cy) {
  if (!cv_ || argb.empty()) return;
  if (cx < 0) { W += cx; X -= cx; cx = 0; }
  if (cy < 0) { H += cy; Y -= cy; cy = 0; }
  if (W < 1 || H < 1) return;
  SoftRect r = px(X, Y, W, H);
  const int sx = r.x - soft_px(X + ox_ - cx, scale()), sy = r.y - soft_px(Y + oy_ - cy, scale());
  if (sx + r.w > w) r.w = w - sx;
  if (sy + r.h > h) r.h = h - sy;
  if (r.w < 1 || r.h < 1) return;
  soft_image(*cv_, clip_, &argb[(size_t)sy * w + sx], w, r);
}
// smooth between the pixels of the picture
static uint32_t between(uint32_t a, uint32_t b, unsigned k) {   // k: 0..256 of b
  uint32_t r = 0;
  for (int s = 0; s < 32; s += 8) r |= (((a >> s & 255) * (256 - k) + (b >> s & 255) * k) >> 8) << s;
  return r;
}
void Fl_Soft_Graphics_Driver::put(const std::vector<uint32_t> &o, int X, int Y, int W, int H) {
  if (scale() == 1) { show(o, W, H, X, Y, W, H, 0, 0); return; }
  const SoftRect r = px(X, Y, W, H);
  if (r.w < 1 || r.h < 1 || !cv_) return;
  std::vector<uint32_t> n((size_t)r.w * r.h);
  for (int y = 0; y < r.h; ++y) {
    const double v = std::max(0.0, std::min(H - 1.0, (y + 0.5) * H / r.h - 0.5));
    const int j = (int)v, j1 = std::min(H - 1, j + 1);
    const unsigned kv = (unsigned)((v - j) * 256);
    for (int x = 0; x < r.w; ++x) {
      const double u = std::max(0.0, std::min(W - 1.0, (x + 0.5) * W / r.w - 0.5));
      const int i = (int)u, i1 = std::min(W - 1, i + 1);
      const unsigned ku = (unsigned)((u - i) * 256);
      n[(size_t)y * r.w + x] = between(between(o[(size_t)j * W + i], o[(size_t)j * W + i1], ku), between(o[(size_t)j1 * W + i], o[(size_t)j1 * W + i1], ku), kv);
    }
  }
  soft_image(*cv_, clip_, &n[0], r.w, r);
}

void Fl_Soft_Graphics_Driver::draw_rgb(Fl_RGB_Image *img, int XP, int YP, int WP, int HP, int cx, int cy) {
  if (!img->d() || (!img->array && !img->as_svg_image())) { draw_empty(img, XP, YP); return; }
  if (scale() != 1 && img->array && cx == 0 && cy == 0 && WP == img->w() && HP == img->h()) {   // as many pixels as this very place has: it was read there
    const SoftRect r = px(XP, YP, WP, HP);
    if (r.w == img->data_w() && r.h == img->data_h() && cv_) {
      Cached *k = convert(img);
      soft_image(*cv_, clip_, &k->argb[0], k->w, r);
      delete k;
      return;
    }
  }
  Cached *c = (Cached *)*id(img);
  const int w = across(img->w()), h = across(img->h());   // in pixels: a picture with more of them than units is sharper for it, and so is SVG
  if (c && (c->w != w || c->h != h)) { img->uncache(); c = 0; }
  if (!c) {
    if (w == img->data_w() && h == img->data_h() && !img->as_svg_image()) c = convert(img);
    else {
      const Fl_RGB_Scaling keep = Fl_Image::RGB_scaling();
      Fl_Image::RGB_scaling(Fl_Image::scaling_algorithm());
      Fl_RGB_Image *s = (Fl_RGB_Image *)img->copy(w, h);
      s->normalize();
      Fl_Image::RGB_scaling(keep);
      c = convert(s);
      delete s;
      if (c->w != w || c->h != h) { delete c; return; }
    }
    *id(img) = (fl_uintptr_t)c;
    int *pw, *ph;
    cache_w_h(img, pw, ph);
    *pw = c->w; *ph = c->h;
  }
  show(c->argb, c->w, c->h, XP, YP, WP, HP, cx, cy);
}
void Fl_Soft_Graphics_Driver::uncache(Fl_RGB_Image *, fl_uintptr_t &id_, fl_uintptr_t &mask_) { delete (Cached *)id_; id_ = 0; mask_ = 0; }

void Fl_Soft_Graphics_Driver::draw_pixmap(Fl_Pixmap *pm, int XP, int YP, int WP, int HP, int cx, int cy) {
  if (!pm->data() || !pm->w()) { draw_empty(pm, XP, YP); return; }
  Cached *c = (Cached *)*id(pm);
  const int w = across(pm->w()), h = across(pm->h());
  if (c && (c->w != w || c->h != h)) { pm->uncache(); c = 0; }
  if (!c) {
    Fl_Pixmap *s = pm->w() == pm->data_w() && pm->h() == pm->data_h() ? 0 : (Fl_Pixmap *)pm->copy(pm->w(), pm->h());
    Fl_RGB_Image *rgb = new Fl_RGB_Image(s ? s : pm);
    if (w != rgb->data_w() || h != rgb->data_h()) {
      const Fl_RGB_Scaling keep = Fl_Image::RGB_scaling();
      Fl_Image::RGB_scaling(Fl_Image::scaling_algorithm());
      Fl_RGB_Image *k = (Fl_RGB_Image *)rgb->copy(w, h);
      Fl_Image::RGB_scaling(keep);
      delete rgb;
      rgb = k;
    }
    c = convert(rgb);
    delete rgb;
    delete s;
    *id(pm) = (fl_uintptr_t)c;
    int *pw, *ph;
    cache_w_h(pm, pw, ph);
    *pw = c->w; *ph = c->h;
  }
  show(c->argb, c->w, c->h, XP, YP, WP, HP, cx, cy);
}
void Fl_Soft_Graphics_Driver::uncache_pixmap(fl_uintptr_t p) { delete (Cached *)p; }

void Fl_Soft_Graphics_Driver::draw_bitmap(Fl_Bitmap *bm, int XP, int YP, int WP, int HP, int cx, int cy) {
  if (!bm->array || bm->w() < 1 || bm->h() < 1) { draw_empty(bm, XP, YP); return; }
  if (!cv_) return;
  const int w = across(bm->w()), h = across(bm->h());
  std::vector<unsigned char> a((size_t)w * h);
  const int L = (bm->data_w() + 7) / 8;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const int u = (int)((long)x * bm->data_w() / w), v = (int)((long)y * bm->data_h() / h);
      a[(size_t)y * w + x] = bm->array[v * L + u / 8] >> (u & 7) & 1 ? 255 : 0;
    }
  if (cx < 0) { WP += cx; XP -= cx; cx = 0; }
  if (cy < 0) { HP += cy; YP -= cy; cy = 0; }
  SoftRect r = px(XP, YP, WP, HP);
  const int sx = r.x - soft_px(XP + ox_ - cx, scale()), sy = r.y - soft_px(YP + oy_ - cy, scale());
  r.w = std::min(r.w, w - sx); r.h = std::min(r.h, h - sy);
  if (r.w > 0 && r.h > 0) soft_mask(*cv_, clip_, &a[(size_t)sy * w + sx], w, r, rgb_, alpha_);
}

void Fl_Soft_Graphics_Driver::draw_image(const uchar *buf, int X, int Y, int W, int H, int D, int L) {
  if (W < 1 || H < 1 || !cv_) return;
  bool alpha = false;
  if (abs(D) & FL_IMAGE_WITH_ALPHA) { alpha = true; D = D < 0 ? -(abs(D) & ~FL_IMAGE_WITH_ALPHA) : D & ~FL_IMAGE_WITH_ALPHA; }
  if (!L) L = W * abs(D);
  std::vector<uint32_t> o((size_t)W * H);
  for (int y = 0; y < H; ++y) {
    const uchar *s = buf + (long)y * L;
    for (int x = 0; x < W; ++x, s += D) o[(size_t)y * W + x] = (alpha ? (uint32_t)s[3] << 24 : 0xFF000000u) | (uint32_t)s[0] << 16 | (uint32_t)s[abs(D) < 3 ? 0 : 1] << 8 | s[abs(D) < 3 ? 0 : 2];
  }
  put(o, X, Y, W, H);
}
void Fl_Soft_Graphics_Driver::draw_image_mono(const uchar *buf, int X, int Y, int W, int H, int D, int L) {
  if (W < 1 || H < 1 || !cv_) return;
  if (!L) L = W * abs(D);
  std::vector<uint32_t> o((size_t)W * H);
  for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) o[(size_t)y * W + x] = 0xFF000000u | buf[(long)y * L + (long)x * D] * 0x10101u;
  put(o, X, Y, W, H);
}
void Fl_Soft_Graphics_Driver::draw_image(Fl_Draw_Image_Cb cb, void *data, int X, int Y, int W, int H, int D) {
  const bool alpha = (abs(D) & FL_IMAGE_WITH_ALPHA) != 0;
  const int d = abs(D) & ~FL_IMAGE_WITH_ALPHA;
  if (W < 1 || H < 1) return;
  std::vector<uchar> b((size_t)W * H * d + 16);
  for (int y = 0; y < H; ++y) cb(data, 0, y, W, &b[(size_t)y * W * d]);
  draw_image(&b[0], X, Y, W, H, alpha ? d | FL_IMAGE_WITH_ALPHA : d, W * d);
}
void Fl_Soft_Graphics_Driver::draw_image_mono(Fl_Draw_Image_Cb cb, void *data, int X, int Y, int W, int H, int D) {
  if (W < 1 || H < 1) return;
  std::vector<uchar> b((size_t)W * H * abs(D) + 16);
  for (int y = 0; y < H; ++y) cb(data, 0, y, W, &b[(size_t)y * W * abs(D)]);
  draw_image_mono(&b[0], X, Y, W, H, abs(D), W * abs(D));
}
void Fl_Soft_Graphics_Driver::copy_offscreen(int x, int y, int w, int h, Fl_Offscreen from, int sx, int sy) {
  if (!cv_ || !from) return;
  const SoftCanvas &f = *(SoftCanvas *)from;
  const SoftRect r = px(x, y, w, h);
  if (fabs(f.scale - scale()) < 1e-4) { soft_copy(*cv_, clip_, f, r, soft_px(sx, scale()), soft_px(sy, scale())); return; }
  const SoftRect want = {soft_px(sx, f.scale), soft_px(sy, f.scale), r.w, r.h};   // drawn at another scale
  std::vector<uint32_t> o((size_t)std::max(0, r.w) * std::max(0, r.h));
  for (int j = 0; j < r.h; ++j)
    for (int i = 0; i < r.w; ++i) {
      const int u = want.x + (int)(i * f.scale / scale()), v = want.y + (int)(j * f.scale / scale());
      o[(size_t)j * r.w + i] = u >= 0 && v >= 0 && u < f.w && v < f.h ? f.p[(size_t)v * f.w + u] | 0xFF000000u : 0;
    }
  if (!o.empty()) soft_image(*cv_, clip_, &o[0], r.w, r);
}
