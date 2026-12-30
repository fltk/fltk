//
// Drawing into a picture in memory, for the platform "Soft"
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

// A picture in memory and the drawing in it: rectangles, lines, filled shapes with smooth edges, pictures with alpha. No FLTK, no system.
#ifndef FLTK_SOFT_CANVAS_H
#define FLTK_SOFT_CANVAS_H
#include <stddef.h>
#include <stdint.h>
#include <vector>

struct SoftRect { int x, y, w, h; };             // w or h below 1: nothing
struct SoftRegion {                              // rectangles that do not overlap
  std::vector<SoftRect> r;
  void add(SoftRect a);
  SoftRegion cut(SoftRect a) const;
  SoftRect box() const;
};
inline SoftRect soft_cut(const SoftRect &a, const SoftRect &b) {
  int x = a.x > b.x ? a.x : b.x, y = a.y > b.y ? a.y : b.y;
  int r = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w, t = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
  SoftRect c = {x, y, r - x, t - y};
  return c;
}

struct SoftPoint { double x, y; };
typedef std::vector<SoftPoint> SoftPath;

struct SoftCanvas {
  int w, h;
  double scale;                                  // pixels for one unit of FLTK, when it was drawn
  std::vector<uint32_t> p;                       // 0x00RRGGBB
  SoftRect drawn;                                // all that was drawn since this was set to nothing
  SoftCanvas(int W, int H, double s = 1) : w(W < 1 ? 1 : W), h(H < 1 ? 1 : H), scale(s), p((size_t)(W < 1 ? 1 : W) * (H < 1 ? 1 : H), 0xFFFFFF) { drawn.x = drawn.y = drawn.w = drawn.h = 0; }
  bool touch(const SoftRect &r) {
    if (r.w < 1 || r.h < 1) return false;
    if (drawn.w < 1 || drawn.h < 1) { drawn = r; return true; }
    const int x1 = drawn.x + drawn.w > r.x + r.w ? drawn.x + drawn.w : r.x + r.w, y1 = drawn.y + drawn.h > r.y + r.h ? drawn.y + drawn.h : r.y + r.h;
    if (r.x < drawn.x) drawn.x = r.x;
    if (r.y < drawn.y) drawn.y = r.y;
    drawn.w = x1 - drawn.x; drawn.h = y1 - drawn.y;
    return true;
  }
  uint32_t *at(int x, int y) { return &p[(size_t)y * w + x]; }
};

// All of these keep to the clip; alpha 0..255
void soft_rect(SoftCanvas &c, const SoftRegion &clip, SoftRect r, uint32_t colour, int alpha);
void soft_line(SoftCanvas &c, const SoftRegion &clip, int x0, int y0, int x1, int y1, uint32_t colour, int alpha);   // one pixel wide, both ends included
// Filled. A pixel's centre is at (x + 0.5, y + 0.5). evenodd: a shape inside a shape is a hole, else everything inside any of them is filled.
void soft_fill(SoftCanvas &c, const SoftRegion &clip, const std::vector<SoftPath> &s, bool evenodd, uint32_t colour, int alpha);
struct SoftPen { double width; int cap; int join; std::vector<double> dash; };   // cap: 0 flat, 1 round, 2 square; join: 0 miter, 1 round, 2 bevel
void soft_stroke(SoftCanvas &c, const SoftRegion &clip, const std::vector<SoftPath> &s, bool closed, const SoftPen &pen, uint32_t colour, int alpha);
void soft_mask(SoftCanvas &c, const SoftRegion &clip, const unsigned char *a, int stride, SoftRect r, uint32_t colour, int alpha);       // a glyph
void soft_image(SoftCanvas &c, const SoftRegion &clip, const uint32_t *argb, int stride, SoftRect r);   // r: where; the picture begins at its corner
void soft_copy(SoftCanvas &to, const SoftRegion &clip, const SoftCanvas &from, SoftRect r, int sx, int sy);
// A unit of FLTK is "scale" pixels, also 1.25: where the unit begins that has this number. What is one behind the other stays so, without gaps
inline int soft_px(int v, double scale) {
  if (scale == 1) return v;
  const double d = v * scale + 1e-4;
  const int i = (int)d;
  return d < i ? i - 1 : i;
}
inline SoftRect soft_px(const SoftRect &r, double s) {
  const int x = soft_px(r.x, s), y = soft_px(r.y, s);
  const SoftRect o = {x, y, r.w < 1 ? 0 : soft_px(r.x + r.w, s) - x, r.h < 1 ? 0 : soft_px(r.y + r.h, s) - y};
  return o;
}
#endif
