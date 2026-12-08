// scenes/scene.h - shared parts of the night scenes on the sleep screen.
//
// The scenes are ported from ascii.rest (https://ascii.rest, MIT licence,
// Copyright (c) 2026 bas3line; see LICENSE in this folder). There, each scene
// works out a full RGB colour for every cell of a 200x100 grid and then draws
// that colour as a dot of text. Here we keep the colour and skip the text:
//
//   scene's Render(t)       200 x 100 colours (floats, 0..1, light may add up past 1)
//        |  Downscale: average each panel pixel's 1.56 x 1.56 cells, keep the hue
//        v
//   panel                   128 x 64 pixels
//
// The maths helpers below are exact copies of the originals' (same hash, same
// noise), so a ported scene looks like the one on the website. One change: on
// the website the bottom rows fade into the page; here they don't, because at
// night brightness that fade pushed the moving water into the panel's lowest
// brightness steps, where it blinked between off and on.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "../led.h"

namespace scene {

constexpr int kW = 200, kH = 100;  // every scene's own grid
constexpr double kPi = 3.14159265358979323846;

// A picture that moves. Render fills rgb (kW * kH * 3 floats, row by row) for
// time t in seconds. Built once (the constructor does the slow, still parts).
class Scene {
 public:
  virtual ~Scene() = default;
  virtual void Render(double t, float *rgb) = 0;
};

// Pseudo-random 0..1 from two numbers, with the originals' 32-bit wrap-around
// arithmetic (JavaScript's Math.imul and `| 0`).
inline double Hash(double x, double y) {
  uint32_t h = (uint32_t)(int32_t)x * 374761393u + (uint32_t)(int32_t)y * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (h ^ (h >> 16)) / 4294967296.0;
}

// Smooth value noise, 0..1. With period > 0 it repeats every `period` in x
// (clouds that drift forever without a seam).
inline double Noise(double x, double y, double period = 0) {
  const double xi = std::floor(x), yi = std::floor(y);
  const double fx = x - xi, fy = y - yi;
  const double u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
  double x0 = xi, x1 = xi + 1;
  if (period != 0) {
    x0 = std::fmod(std::fmod(xi, period) + period, period);
    x1 = std::fmod(x0 + 1, period);
  }
  const double a = Hash(x0, yi), b = Hash(x1, yi), c = Hash(x0, yi + 1), d = Hash(x1, yi + 1);
  return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}

// Layers of noise, each twice as fine and half as strong ("fractal" noise).
inline double Fbm(double x, double y, int octaves, double period = 0) {
  double s = 0, n = 0, amp = 0.5, f = 1;
  for (int i = 0; i < octaves; ++i) {
    s += amp * Noise(x * f, y * f, period * f);
    n += amp;
    amp *= 0.5;
    f *= 2;
  }
  return s / n;
}

inline double Clamp(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
// 0 at a, 1 at b, eased in between (a may be greater than b: then it falls).
inline double Smooth(double a, double b, double v) {
  const double k = Clamp((v - a) / (b - a));
  return k * k * (3 - 2 * k);
}
inline double Mix(double a, double b, double k) { return a + (b - a) * k; }
inline double Sq(double v) { return v * v; }
// JavaScript's Math.round (halves go up).
inline double Round(double v) { return std::floor(v + 0.5); }

// Which source cells make up one panel pixel along one axis, and how much each counts.
struct Taps {
  int first = 0, n = 0;
  float w[3] = {0, 0, 0};
};

inline std::vector<Taps> MakeTaps(int src, int dst) {
  std::vector<Taps> taps(dst);
  const double s = (double)src / dst;
  for (int i = 0; i < dst; ++i) {
    const double a = i * s, b = (i + 1) * s;
    Taps &t = taps[i];
    t.first = (int)a;
    for (int j = t.first; j < b && j < src && t.n < 3; ++j)
      t.w[t.n++] = (float)((std::min(b, j + 1.0) - std::max(a, (double)j)) / s);
  }
  return taps;
}

// Shrink a rendered scene to the panel's w x h pixels (8-bit RGB, row by row).
// Light that adds up past 1 keeps its hue instead of washing out to white.
inline void Downscale(const float *rgb, int w, int h, std::vector<uint8_t> *out) {
  static const std::vector<Taps> tx = MakeTaps(kW, w), ty = MakeTaps(kH, h);
  out->assign(w * h * 3, 0);
  for (int oy = 0; oy < h; ++oy) {
    const Taps &ry = ty[oy];
    for (int ox = 0; ox < w; ++ox) {
      const Taps &rx = tx[ox];
      float c[3] = {0, 0, 0};
      for (int j = 0; j < ry.n; ++j)
        for (int i = 0; i < rx.n; ++i) {
          const float wt = ry.w[j] * rx.w[i];
          const float *p = rgb + ((ry.first + j) * kW + rx.first + i) * 3;
          c[0] += p[0] * wt, c[1] += p[1] * wt, c[2] += p[2] * wt;
        }
      const float peak = std::max({c[0], c[1], c[2]});
      const float k = peak > 1 ? 255 / peak : 255;
      uint8_t *o = &(*out)[(oy * w + ox) * 3];
      for (int ch = 0; ch < 3; ++ch) o[ch] = (uint8_t)std::lround(std::max(0.0f, c[ch]) * k);
    }
  }
}

}  // namespace scene
