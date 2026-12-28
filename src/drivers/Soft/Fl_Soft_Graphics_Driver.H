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

// FLTK's drawing on a SoftCanvas, with FreeType for the letters
#ifndef FLTK_SOFT_GRAPHICS_H
#define FLTK_SOFT_GRAPHICS_H
#include <FL/Fl_Graphics_Driver.H>

#include <math.h>

#include <map>
#include <string>
#include <vector>

#include "canvas.h"

struct SoftGlyph { int w, h, left, top; float advance; std::vector<unsigned char> a; };

class Fl_Soft_Font_Descriptor : public Fl_Font_Descriptor {
public:
  Fl_Soft_Font_Descriptor(Fl_Font face, Fl_Fontsize size);
  const SoftGlyph &glyph(unsigned code);
  int height;
private:
  Fl_Font face_;
  std::map<unsigned, SoftGlyph> cache_;
};

class Fl_Soft_Graphics_Driver : public Fl_Graphics_Driver {
public:
  Fl_Soft_Graphics_Driver();
  void canvas(SoftCanvas *c) { cv_ = c; }
  SoftCanvas *canvas() const { return cv_; }
  void shift(int x, int y);              // the origin moves (Fl_Widget_Surface)
  void unshift();
  void scale(float f) FL_OVERRIDE;
  float scale() { return Fl_Graphics_Driver::scale(); }

  void point(int x, int y) FL_OVERRIDE;
  void rect(int x, int y, int w, int h) FL_OVERRIDE;
  void rectf(int x, int y, int w, int h) FL_OVERRIDE;
  void overlay_rect(int x, int y, int w, int h) FL_OVERRIDE;
  void line(int x, int y, int x1, int y1) FL_OVERRIDE;
  void line(int x, int y, int x1, int y1, int x2, int y2) FL_OVERRIDE;
  void loop(int x0, int y0, int x1, int y1, int x2, int y2) FL_OVERRIDE;
  void loop(int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3) FL_OVERRIDE;
  void polygon(int x0, int y0, int x1, int y1, int x2, int y2) FL_OVERRIDE;
  void polygon(int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3) FL_OVERRIDE;
  void push_clip(int x, int y, int w, int h) FL_OVERRIDE;
  int clip_box(int x, int y, int w, int h, int &X, int &Y, int &W, int &H) FL_OVERRIDE;
  int not_clipped(int x, int y, int w, int h) FL_OVERRIDE;
  void restore_clip() FL_OVERRIDE;
  void add_rectangle_to_region(Fl_Region r, int x, int y, int w, int h) FL_OVERRIDE;
  Fl_Region XRectangleRegion(int x, int y, int w, int h) FL_OVERRIDE;
  void XDestroyRegion(Fl_Region r) FL_OVERRIDE;
  void begin_points() FL_OVERRIDE { start(POINTS); }
  void begin_line() FL_OVERRIDE { start(LINE); }
  void begin_loop() FL_OVERRIDE { start(LOOP); }
  void begin_polygon() FL_OVERRIDE { start(POLYGON); }
  void begin_complex_polygon() FL_OVERRIDE { start(COMPLEX_POLYGON); }
  void transformed_vertex(double xf, double yf) FL_OVERRIDE;
  void vertex(double x, double y) FL_OVERRIDE;
  void curve(double X0, double Y0, double X1, double Y1, double X2, double Y2, double X3, double Y3) FL_OVERRIDE;
  void circle(double x, double y, double r) FL_OVERRIDE;
  void arc(double x, double y, double r, double start, double end) FL_OVERRIDE;
  void arc(int x, int y, int w, int h, double a1, double a2) FL_OVERRIDE;
  void pie(int x, int y, int w, int h, double a1, double a2) FL_OVERRIDE;
  void end_points() FL_OVERRIDE;
  void end_line() FL_OVERRIDE;
  void end_loop() FL_OVERRIDE;
  void end_polygon() FL_OVERRIDE;
  void end_complex_polygon() FL_OVERRIDE;
  void gap() FL_OVERRIDE;
  void line_style(int style, int width = 0, char *dashes = 0) FL_OVERRIDE;
  void color(Fl_Color c) FL_OVERRIDE;
  Fl_Color color() FL_OVERRIDE { return Fl_Graphics_Driver::color(); }
  void color(uchar r, uchar g, uchar b) FL_OVERRIDE;
  void font(Fl_Font face, Fl_Fontsize size) FL_OVERRIDE;
  Fl_Font font() FL_OVERRIDE { return Fl_Graphics_Driver::font(); }
  void draw(const char *str, int n, int x, int y) FL_OVERRIDE;
  void draw(const char *str, int n, float x, float y) FL_OVERRIDE;
  void draw(int angle, const char *str, int n, int x, int y) FL_OVERRIDE;
  double width(const char *str, int n) FL_OVERRIDE;
  double width(unsigned int c) FL_OVERRIDE;
  void text_extents(const char *, int n, int &dx, int &dy, int &w, int &h) FL_OVERRIDE;
  int height() FL_OVERRIDE;
  int descent() FL_OVERRIDE;
  const char *get_font_name(Fl_Font f, int *ap) FL_OVERRIDE;
  int get_font_sizes(Fl_Font f, int *&sizep) FL_OVERRIDE;
  Fl_Font set_fonts(const char *) FL_OVERRIDE { return FL_FREE_FONT; }
  const char *font_name(int num) FL_OVERRIDE;
  void font_name(int num, const char *name) FL_OVERRIDE;
  char can_do_alpha_blending() FL_OVERRIDE { return 1; }
  int has_feature(driver_feature f) FL_OVERRIDE { return f & NATIVE; }
  void draw_image(const uchar *buf, int X, int Y, int W, int H, int D = 3, int L = 0) FL_OVERRIDE;
  void draw_image_mono(const uchar *buf, int X, int Y, int W, int H, int D = 1, int L = 0) FL_OVERRIDE;
  void draw_image(Fl_Draw_Image_Cb cb, void *data, int X, int Y, int W, int H, int D = 3) FL_OVERRIDE;
  void draw_image_mono(Fl_Draw_Image_Cb cb, void *data, int X, int Y, int W, int H, int D = 1) FL_OVERRIDE;
  void draw_rgb(Fl_RGB_Image *rgb, int XP, int YP, int WP, int HP, int cx, int cy) FL_OVERRIDE;
  void draw_pixmap(Fl_Pixmap *pxm, int XP, int YP, int WP, int HP, int cx, int cy) FL_OVERRIDE;
  void draw_bitmap(Fl_Bitmap *bm, int XP, int YP, int WP, int HP, int cx, int cy) FL_OVERRIDE;
  void uncache(Fl_RGB_Image *img, fl_uintptr_t &id_, fl_uintptr_t &mask_) FL_OVERRIDE;
  void uncache_pixmap(fl_uintptr_t p) FL_OVERRIDE;
  void copy_offscreen(int x, int y, int w, int h, Fl_Offscreen from, int srcx, int srcy) FL_OVERRIDE;
  Fl_Fontdesc *calc_fl_fonts(void) FL_OVERRIDE;
  unsigned font_desc_size() FL_OVERRIDE { return (unsigned)sizeof(Fl_Fontdesc); }

private:
  void start(SHAPE s) { what = s; path_.assign(1, SoftPath()); n = 0; }
  void add(double x, double y) { const SoftPoint p = {(x + ox_ + 0.5) * scale(), (y + oy_ + 0.5) * scale()}; path_.back().push_back(p); }   // in pixels
  SoftRect px(int x, int y, int w, int h) { const SoftRect r = {x + ox_, y + oy_, w, h}; return soft_px(r, scale()); }
  void text(const char *str, int n, int px, int py);   // from this pixel
  void stroke(bool closed);
  void fill(bool evenodd);
  Fl_Soft_Font_Descriptor *face();
  void show(const std::vector<uint32_t> &argb, int w, int h, int X, int Y, int W, int H, int cx, int cy);   // argb: in pixels already
  void put(const std::vector<uint32_t> &argb, int X, int Y, int W, int H);                                 // argb: a pixel for each unit
  int across(int w) { return scale() == 1 ? w : (int)ceil(w * (double)scale() - 0.01); }
  SoftCanvas *cv_;
  SoftRegion clip_, units_;   // the same region: in pixels, and in the units of FLTK, as are those of the stack
  std::vector<SoftPath> path_;
  SoftPen pen_;
  bool thin_;
  uint32_t rgb_;
  int alpha_, ox_, oy_;
  std::vector<SoftPoint> shifts_;
};
#endif
