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

#include "canvas.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

void SoftRegion::add(SoftRect a) {
  if (a.w < 1 || a.h < 1) return;
  std::vector<SoftRect> todo(1, a);
  for (size_t i = 0; i < r.size() && !todo.empty(); ++i) {   // what is not there yet
    std::vector<SoftRect> next;
    for (size_t k = 0; k < todo.size(); ++k) {
      const SoftRect t = todo[k], c = soft_cut(t, r[i]);
      if (c.w < 1 || c.h < 1) { next.push_back(t); continue; }
      const SoftRect part[4] = {{t.x, t.y, t.w, c.y - t.y}, {t.x, c.y + c.h, t.w, t.y + t.h - c.y - c.h}, {t.x, c.y, c.x - t.x, c.h},
                                {c.x + c.w, c.y, t.x + t.w - c.x - c.w, c.h}};
      for (int n = 0; n < 4; ++n) if (part[n].w > 0 && part[n].h > 0) next.push_back(part[n]);
    }
    todo.swap(next);
  }
  r.insert(r.end(), todo.begin(), todo.end());
  if (r.size() > 64) { const SoftRect b = box(); r.assign(1, b); }
}
SoftRegion SoftRegion::cut(SoftRect a) const {
  SoftRegion n;
  for (size_t i = 0; i < r.size(); ++i) { const SoftRect c = soft_cut(r[i], a); if (c.w > 0 && c.h > 0) n.r.push_back(c); }
  return n;
}
SoftRect SoftRegion::box() const {
  SoftRect b = {0, 0, 0, 0};
  for (size_t i = 0; i < r.size(); ++i) {
    if (!i) { b = r[0]; continue; }
    const int x = std::min(b.x, r[i].x), y = std::min(b.y, r[i].y);
    b.w = std::max(b.x + b.w, r[i].x + r[i].w) - x;
    b.h = std::max(b.y + b.h, r[i].y + r[i].h) - y;
    b.x = x; b.y = y;
  }
  return b;
}

static inline uint32_t mix(uint32_t d, uint32_t s, unsigned a) {   // a 0..255
  a += a >> 7;                                                     // 0..256
  const uint32_t rb = ((s & 0xFF00FF) * a + (d & 0xFF00FF) * (256 - a)) >> 8, g = ((s & 0xFF00) * a + (d & 0xFF00) * (256 - a)) >> 8;
  return (rb & 0xFF00FF) | (g & 0xFF00);
}

#define EACH_CLIP(c, clip, rect, q)                                                                   \
  const SoftRect whole_ = {0, 0, (c).w, (c).h}, wanted_ = soft_cut(whole_, rect);                      \
  if (wanted_.w > 0 && wanted_.h > 0)                                                                  \
    for (size_t ci_ = 0; ci_ < (clip).r.size(); ++ci_)                                                 \
      for (SoftRect q = soft_cut(wanted_, (clip).r[ci_]), *once_ = &q; once_ && q.w > 0 && q.h > 0; once_ = 0)

void soft_rect(SoftCanvas &c, const SoftRegion &clip, SoftRect r, uint32_t colour, int alpha) {
  if (alpha <= 0) return;
  EACH_CLIP(c, clip, r, q)
    for (int y = q.y; y < q.y + q.h; ++y) {
      uint32_t *d = c.at(q.x, y);
      if (alpha >= 255) std::fill(d, d + q.w, colour);
      else for (int x = 0; x < q.w; ++x) d[x] = mix(d[x], colour, alpha);
    }
}

void soft_line(SoftCanvas &c, const SoftRegion &clip, int x0, int y0, int x1, int y1, uint32_t colour, int alpha) {
  if (x0 == x1 || y0 == y1) {
    const SoftRect r = {std::min(x0, x1), std::min(y0, y1), abs(x1 - x0) + 1, abs(y1 - y0) + 1};
    soft_rect(c, clip, r, colour, alpha);
    return;
  }
  const SoftRect all = {std::min(x0, x1), std::min(y0, y1), abs(x1 - x0) + 1, abs(y1 - y0) + 1};
  EACH_CLIP(c, clip, all, q) {
    long dx = labs((long)x1 - x0), dy = -labs((long)y1 - y0), e = dx + dy;
    const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    for (int x = x0, y = y0;;) {
      if (x >= q.x && x < q.x + q.w && y >= q.y && y < q.y + q.h) { uint32_t *d = c.at(x, y); *d = mix(*d, colour, alpha); }
      if (x == x1 && y == y1) break;
      const long e2 = 2 * e;
      if (e2 >= dy) { e += dy; x += sx; }
      if (e2 <= dx) { e += dx; y += sy; }
    }
  }
}

namespace {
// The signed area of every pixel to the right of an edge, as differences along the line: the sum from the left is how much is covered.
struct Cover {
  int w, h;
  std::vector<float> a;
  Cover(int W, int H) : w(W), h(H), a((size_t)(W + 2) * H, 0.f) {}
  void edge(double x0, double y0, double x1, double y1) {
    if (y0 == y1) return;
    float dir = 1;
    if (y0 > y1) { std::swap(x0, x1); std::swap(y0, y1); dir = -1; }
    if (y1 <= 0 || y0 >= h) return;
    const double dxdy = (x1 - x0) / (y1 - y0);
    double x = x0;
    if (y0 < 0) { x -= y0 * dxdy; y0 = 0; }
    const int last = (int)ceil(std::min((double)h, y1));
    for (int y = (int)y0; y < last; ++y) {
      float *l = &a[(size_t)y * (w + 2)];
      const double dy = std::min((double)(y + 1), y1) - std::max((double)y, y0);
      const double xn = x + dxdy * dy;
      const float d = (float)dy * dir;
      double l0 = std::min(x, xn), l1 = std::max(x, xn);
      x = xn;
      if (l0 >= w) continue;
      if (l0 < 0) l0 = 0;
      if (l1 < l0) l1 = l0;
      if (l1 > w) l1 = w;
      const double f0 = floor(l0);
      const int i0 = (int)f0;
      const double c1 = ceil(l1);
      const int i1 = (int)c1;
      if (i1 <= i0 + 1) {
        const float m = (float)(0.5 * (l0 + l1) - f0);
        l[i0] += d - d * m;
        l[i0 + 1] += d * m;
      } else {
        const float s = (float)(1.0 / (l1 - l0)), x0f = (float)(l0 - f0), a0 = 0.5f * s * (1 - x0f) * (1 - x0f), x1f = (float)(l1 - c1 + 1), am = 0.5f * s * x1f * x1f;
        l[i0] += d * a0;
        if (i1 == i0 + 2) l[i0 + 1] += d * (1 - a0 - am);
        else {
          const float a1 = s * (1.5f - x0f);
          l[i0 + 1] += d * (a1 - a0);
          for (int i = i0 + 2; i < i1 - 1; ++i) l[i] += d * s;
          const float a2 = a1 + (i1 - i0 - 3) * s;
          l[i1 - 1] += d * (1 - a2 - am);
        }
        l[i1] += d * am;
      }
    }
  }
};

SoftRect bounds(const std::vector<SoftPath> &s) {
  double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
  for (size_t i = 0; i < s.size(); ++i)
    for (size_t k = 0; k < s[i].size(); ++k) {
      x0 = std::min(x0, s[i][k].x); x1 = std::max(x1, s[i][k].x);
      y0 = std::min(y0, s[i][k].y); y1 = std::max(y1, s[i][k].y);
    }
  SoftRect r = {0, 0, 0, 0};
  if (x0 > x1 || x1 < -30000 || y1 < -30000 || x0 > 30000 || y0 > 30000) return r;
  x0 = std::max(x0, -30000.); y0 = std::max(y0, -30000.); x1 = std::min(x1, 30000.); y1 = std::min(y1, 30000.);
  r.x = (int)floor(x0); r.y = (int)floor(y0); r.w = (int)ceil(x1) - r.x; r.h = (int)ceil(y1) - r.y;
  return r;
}
}  // namespace

void soft_fill(SoftCanvas &c, const SoftRegion &clip, const std::vector<SoftPath> &s, bool evenodd, uint32_t colour, int alpha) {
  const SoftRect whole = {0, 0, c.w, c.h}, b = soft_cut(soft_cut(bounds(s), whole), clip.box());
  if (b.w < 1 || b.h < 1 || alpha <= 0) return;
  Cover v(b.w, b.h);
  for (size_t i = 0; i < s.size(); ++i)
    for (size_t k = 0, n = s[i].size(); n > 2 && k < n; ++k) {
      const SoftPoint &p = s[i][k], &q = s[i][(k + 1) % n];
      v.edge(p.x - b.x, p.y - b.y, q.x - b.x, q.y - b.y);
    }
  std::vector<unsigned char> m((size_t)b.w * b.h);
  for (int y = 0; y < b.h; ++y) {
    const float *l = &v.a[(size_t)y * (b.w + 2)];
    float sum = 0;
    for (int x = 0; x < b.w; ++x) {
      sum += l[x];
      float t = fabsf(sum);
      if (evenodd) { t = fmodf(t, 2.f); if (t > 1) t = 2 - t; } else if (t > 1) t = 1;
      m[(size_t)y * b.w + x] = (unsigned char)(t * 255 + 0.5f);
    }
  }
  soft_mask(c, clip, &m[0], b.w, b, colour, alpha);
}

void soft_stroke(SoftCanvas &c, const SoftRegion &clip, const std::vector<SoftPath> &s, bool closed, const SoftPen &pen, uint32_t colour, int alpha) {
  std::vector<SoftPath> out;
  const double r = pen.width / 2;
  struct Put {   // every piece in the same direction: overlapping ones then only add up
    static void shape(std::vector<SoftPath> &o, SoftPath p) {
      double a = 0;
      for (size_t i = 0; i < p.size(); ++i) { const SoftPoint &u = p[i], &v = p[(i + 1) % p.size()]; a += u.x * v.y - v.x * u.y; }
      if (a < 0) std::reverse(p.begin(), p.end());
      o.push_back(p);
    }
    static void disc(std::vector<SoftPath> &o, SoftPoint c, double r) {
      SoftPath p;
      const int n = 8 + (int)(r * 2);
      for (int i = 0; i < n; ++i) { const SoftPoint q = {c.x + r * cos(i * 2 * M_PI / n), c.y + r * sin(i * 2 * M_PI / n)}; p.push_back(q); }
      shape(o, p);
    }
  };
  for (size_t i = 0; i < s.size(); ++i) {
    SoftPath p;
    for (size_t k = 0; k < s[i].size(); ++k)   // no steps without a length
      if (p.empty() || fabs(p.back().x - s[i][k].x) > 1e-6 || fabs(p.back().y - s[i][k].y) > 1e-6) p.push_back(s[i][k]);
    if (closed && p.size() > 2) {
      if (fabs(p.back().x - p[0].x) < 1e-6 && fabs(p.back().y - p[0].y) < 1e-6) p.pop_back();
      p.push_back(p[0]);
    }
    const bool ring = closed && p.size() > 3;
    if (p.size() == 1) { if (pen.cap == 1) Put::disc(out, p[0], r); continue; }
    double at = 0;                // along the dashes
    size_t di = 0;
    const bool dashed = !pen.dash.empty();
    for (size_t k = 0; k + 1 < p.size(); ++k) {
      const SoftPoint a = p[k], b = p[k + 1];
      const double L = hypot(b.x - a.x, b.y - a.y), ux = (b.x - a.x) / L, uy = (b.y - a.y) / L;
      for (double t = 0; t < L;) {
        double e = L;
        bool on = true;
        if (dashed) {
          on = di % 2 == 0;
          e = std::min(L, t + pen.dash[di % pen.dash.size()] - at);
        }
        if (on) {
          const bool capA = dashed ? t > 0 || k == 0 || at > 0 : k == 0 && !ring, capB = dashed ? e < L || k + 2 == p.size() : k + 2 == p.size() && !ring;
          const double t0 = t - (capA && pen.cap == 2 ? r : 0), t1 = e + (capB && pen.cap == 2 ? r : 0);
          const SoftPoint q[4] = {{a.x + ux * t0 - uy * r, a.y + uy * t0 + ux * r}, {a.x + ux * t1 - uy * r, a.y + uy * t1 + ux * r},
                                  {a.x + ux * t1 + uy * r, a.y + uy * t1 - ux * r}, {a.x + ux * t0 + uy * r, a.y + uy * t0 - ux * r}};
          Put::shape(out, SoftPath(q, q + 4));
          if (pen.cap == 1) {
            const SoftPoint A = {a.x + ux * t, a.y + uy * t}, B = {a.x + ux * e, a.y + uy * e};
            if (capA) Put::disc(out, A, r);
            if (capB) Put::disc(out, B, r);
          }
        }
        if (dashed) { at += e - t; if (at >= pen.dash[di % pen.dash.size()] - 1e-9) { at = 0; ++di; } if (e - t <= 0) e = t + 1e-3; }
        t = e;
      }
      if (dashed || (k + 2 >= p.size() && !ring)) continue;
      const SoftPoint n = k + 2 < p.size() ? p[k + 2] : p[1];   // the corner at b
      const double M = hypot(n.x - b.x, n.y - b.y), vx = (n.x - b.x) / M, vy = (n.y - b.y) / M, turn = ux * vy - uy * vx, along = ux * vx + uy * vy;
      if (fabs(turn) < 1e-9 && along > 0) continue;
      if (pen.join == 1) { if (r > 0.8) Put::disc(out, b, r); continue; }
      const double g = turn > 0 ? -1 : 1;   // the outer side
      const SoftPoint o1 = {b.x - g * uy * r, b.y + g * ux * r}, o2 = {b.x - g * vy * r, b.y + g * vx * r};
      SoftPath w;
      w.push_back(b); w.push_back(o1);
      if (pen.join == 0 && along > -0.98) {   // (sharper ones are cut off)
        const double mx = o1.x + o2.x - 2 * b.x, my = o1.y + o2.y - 2 * b.y, f = 2 * r * r / (mx * mx + my * my);
        const SoftPoint m = {b.x + mx * f, b.y + my * f};
        w.push_back(m);
      }
      w.push_back(o2);
      Put::shape(out, w);
    }
  }
  soft_fill(c, clip, out, false, colour, alpha);
}

void soft_mask(SoftCanvas &c, const SoftRegion &clip, const unsigned char *a, int stride, SoftRect r, uint32_t colour, int alpha) {
  EACH_CLIP(c, clip, r, q)
    for (int y = q.y; y < q.y + q.h; ++y) {
      const unsigned char *m = a + (size_t)(y - r.y) * stride + (q.x - r.x);
      uint32_t *d = c.at(q.x, y);
      for (int x = 0; x < q.w; ++x) {
        const unsigned v = alpha >= 255 ? m[x] : m[x] * alpha / 255;
        if (v == 255) d[x] = colour; else if (v) d[x] = mix(d[x], colour, v);
      }
    }
}

void soft_image(SoftCanvas &c, const SoftRegion &clip, const uint32_t *argb, int stride, SoftRect r) {
  EACH_CLIP(c, clip, r, q)
    for (int y = q.y; y < q.y + q.h; ++y) {
      const uint32_t *s = argb + (size_t)(y - r.y) * stride + (q.x - r.x);
      uint32_t *d = c.at(q.x, y);
      for (int x = 0; x < q.w; ++x) {
        const unsigned a = s[x] >> 24;
        if (a == 255) d[x] = s[x] & 0xFFFFFF; else if (a) d[x] = mix(d[x], s[x] & 0xFFFFFF, a);
      }
    }
}

void soft_copy(SoftCanvas &to, const SoftRegion &clip, const SoftCanvas &from, SoftRect r, int sx, int sy) {
  const SoftRect src = {r.x - sx, r.y - sy, from.w, from.h}, rr = soft_cut(r, src);   // only what 'from' has
  const bool up = &to == &from && sy < r.y;                                           // within one picture: not over what is still to be read
  EACH_CLIP(to, clip, rr, q)
    for (int i = 0; i < q.h; ++i) {
      const int y = up ? q.y + q.h - 1 - i : q.y + i;
      memmove(to.at(q.x, y), &from.p[(size_t)(y - r.y + sy) * from.w + (q.x - r.x + sx)], (size_t)q.w * 4);
    }
}
