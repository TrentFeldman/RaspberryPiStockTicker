// scenes/aurora_fjord.h - aurora curtains rippling over a fjord between snowy mountains.
//
// Ported from ascii.rest's "aurora fjord" (MIT, Copyright (c) 2026 bas3line).
// The still water holds a broken shimmer of the aurora, and a red cabin on the
// far shore keeps its lamps lit. The land is built once (constructor); each
// frame shades the sky, then mirrors it into the water.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

#include "scene.h"

namespace scene {

class AuroraFjord : public Scene {
 public:
  AuroraFjord()
      : mat_(kW * kH, AIR), sr_(kW * kH), sg_(kW * kH), sb_(kW * kH), rec_(kW * kH), rim_(kW * kH),
        lamp_land_(kWL * kW), haze_(kWL * kW), star_(kWL * kW), gap_(kH, 0),
        base_a_(kW), tall_a_(kW), env_a_(kW), base_b_(kW), env_b_(kW), rays_a_(kRays + 2), rays_b_(kRays + 2),
        R_(kWL * kW), G_(kWL * kW), B_(kWL * kW), light_x_(kW) {
    BuildLand();
    BuildCabin();
    // the warm light the panes throw on the snow and the air around them
    for (int r = 0; r < kWL; ++r)
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x, m = mat_[k];
        if (m == PANE || m == WALL || m == ROOF || m == DOOR) continue;
        double g = 0;
        for (const Lamp &l : kLamps) {
          const double wx = x + 0.5 - l.x, wy = r + 0.5 - (kCabBase - 2.5);
          const double d = std::sqrt(wx * wx * 0.6 + wy * wy * 2.2);
          g += l.s * std::exp(-d / 5.5) * 0.6;
        }
        lamp_land_[k] = (float)(g * (m == AIR ? 0.3 : m == TREE ? 0.4 : 0.75 + 0.5 * Hash(x, r + 31)));
      }
    // the sky's unevenness and its stars
    for (int k = 0; k < kWL * kW; ++k) {
      haze_[k] = (float)Fbm((k % kW) * 0.04, (k / kW) * 0.07, 3);
      const double h = Hash(k % kW, k / kW + 101);
      if (h > 0.986) star_[k] = (float)(0.35 + (h - 0.986) * 45);
    }
    // rows of the water that break the reflection into strips
    for (int r = kWL; r < kH; ++r) gap_[r] = Hash(r, 404) < 0.3 ? 1 : 0;
  }

  void Render(double t, float *rgb) override {
    Curtains(t);
    const double flick = 0.92 + 0.05 * std::sin(t * 2.3) + 0.03 * std::sin(t * 7.1);
    SkyAndLand(t, flick);
    // Copy the sky and land out, and mirror them into the water below.
    for (int r = 0; r < kH; ++r) {
      const double y = r + 0.5;
      const double dw = y - kWL;
      const double deep = r >= kWL ? Mix(1, 0.45, dw / (kH - kWL)) : 1;
      const int ry = kWL - 1 - (r - kWL) - (int)Round(0.4 * std::sin(r * 0.9 + t * 0.6));
      const int r0 = std::max(0, ry) * kW, r1 = std::max(0, ry - 1) * kW, r2 = std::max(0, ry - 2) * kW;
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x;
        double cr, cg, cb;
        if (r < kWL) {
          cr = R_[k], cg = G_[k], cb = B_[k];
        } else {
          // still water: the mirror image, stretched and broken by slow ripples
          const double wave = Noise(x * 0.04 + t * 0.05, r * 0.55 - t * 0.35);
          const double sx = x + (0.5 + dw * 0.12) * std::sin(r * 1.3 + t * 1.6 + wave * 4);
          int ix = (int)std::floor(sx);
          const double fx = sx - ix;
          ix = std::max(0, std::min(kW - 2, ix));
          const int a0 = r0 + ix, a1 = r1 + ix, a2 = r2 + ix;
          const bool sky = mat_[a0] == AIR;
          double kr = (sky ? 0.55 : 0.64) * (0.82 + 0.3 * wave) * deep;
          if (sky && gap_[r] && wave < 0.45) kr *= 0.12;
          // the cabin's own image is soft; the lamplight road below carries it
          const int ms = mat_[a0];
          if (ms == PANE) kr *= 0.4;
          else if (ms == WALL || ms == ROOF || ms == DOOR) kr *= 0.7;
          const double gx = 1 - fx;
          auto pick = [&](const std::vector<float> &C) {
            return ((C[a0] * gx + C[a0 + 1] * fx) * 0.5 + (C[a1] * gx + C[a1 + 1] * fx) * 0.3 +
                    (C[a2] * gx + C[a2 + 1] * fx) * 0.2) * kr;
          };
          cr = pick(R_), cg = pick(G_), cb = pick(B_);
          if (ms != WALL && ms != DOOR) cr += 0.02, cg += 0.035, cb += 0.065;
          // a pale line where the water meets the shore
          if (r == kWL) {
            const double e = 0.3 * (0.3 + 0.7 * Smooth(0.25, 0.75, Noise(x * 0.3, t * 0.4)));
            cr += e * 0.6, cg += e * 0.85, cb += e;
          }
          // the lamplight laid on the water as a broken golden road
          if (dw < 14 && x > 138 && x < 166) {
            const double rip = Noise(x * 0.5 - t * 0.2, r * 1.4 - t * 1.5);
            for (const Lamp &l : kLamps) {
              const double lw = 1 + dw * 0.1;
              const double q = (x + 0.5 - l.x) / lw;
              const double g = std::exp(-q * q) * std::exp(-dw / 8) * Smooth(0.3, 0.65, rip) * l.s * 1.6 * flick;
              cr += g, cg += g * 0.68, cb += g * 0.28;
            }
          }
        }
        float *o = rgb + k * 3;
        o[0] = (float)cr, o[1] = (float)cg, o[2] = (float)cb;
      }
    }
  }

 private:
  static constexpr int kWL = 62;  // the waterline
  static constexpr int kRays = 4 * kW;
  static constexpr int kCab0 = 142, kCab1 = 161;  // the cabin's walls, x from and to
  static constexpr int kDoor0 = 150, kDoor1 = 152;
  static constexpr double kCabBase = kWL - 2.2;
  static constexpr double kEave = kCabBase - 7;
  enum : uint8_t { AIR, NEAR, FAR, SHORE, WALL, ROOF, PANE, TREE, DOOR };
  struct Lamp { double x, s; };              // pane centre and its strength
  static constexpr Lamp kLamps[2] = {{147, 1}, {158, 0.8}};
  struct Peak { double x, h, slope; };       // ranges as tent peaks, roughened

  // Height of a mountain range at x, and which peak it belongs to.
  static void Range(double x, const Peak *peaks, double seed, double rough, double *height, double *peak_x) {
    double m = -99, px = 0;
    for (int i = 0; i < 4; ++i) {
      const double v = peaks[i].h - std::fabs(x - peaks[i].x) * peaks[i].slope;
      if (v > m) m = v, px = peaks[i].x;
    }
    const double j = rough * (Fbm(x * 0.09, seed, 3) - 0.5) + rough * 0.45 * (Noise(x * 0.45, seed + 5) - 0.5);
    *height = m + j * std::min(1.0, std::max(0.0, m) / 6);
    *peak_x = px;
  }

  static double ShoreTop(double x) {
    return kWL - 2.2 * Smooth(134, 140, x) * Smooth(178, 168, x) - 0.6 * Noise(x * 0.3, 2);
  }

  void BuildLand() {
    static const Peak kLeft[4] = {{25, 38, 1.3}, {6, 29, 0.9}, {50, 25, 1.0}, {72, 13, 0.6}};
    static const Peak kRight[4] = {{172, 30, 1.15}, {194, 24, 0.85}, {151, 16, 1.0}, {212, 22, 0.6}};
    static const Peak kDistant[4] = {{100, 10, 0.5}, {119, 12, 0.55}, {86, 7, 0.45}, {134, 8, 0.5}};
    std::vector<double> near_top(kW), far_top(kW), peak_x(kW);
    for (int x = 0; x < kW; ++x) {
      double hl, pl, hr, pr, hd, pd;
      Range(x + 0.5, kLeft, 3.1, 4, &hl, &pl);
      Range(x + 0.5, kRight, 7.7, 4, &hr, &pr);
      Range(x + 0.5, kDistant, 11.3, 2.2, &hd, &pd);
      near_top[x] = kWL - std::max({hl, hr, 0.0});
      peak_x[x] = hl > hr ? pl : pr;
      far_top[x] = kWL - std::max(hd, 0.0);
    }

    for (int r = 0; r < kWL; ++r) {
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x;
        const double y = r + 0.5;
        if (y >= near_top[x]) {
          mat_[k] = NEAR;
          const double px = peak_x[x];
          const double side = x + 0.5 - px;
          const double depth = y - near_top[x];
          const double height = kWL - near_top[x];
          // Faces turned toward the fjord catch the aurora; the ridge between
          // the faces wanders as it comes down from the peak.
          const double ridge = px + (depth + 1) * 0.6 * (Noise(y * 0.1, px) - 0.5);
          const double inward = px < 100 ? 1 : -1;
          const double face = Smooth(-4, 4, (x + 0.5 - ridge) * inward);
          // ribs and couloirs running down the fall line, each with a lit side
          const double u = x + depth * 0.45 * (side > 0 ? 1 : side < 0 ? -1 : 1);
          auto rib = [&](double v) { return Fbm(v * 0.13, px * 0.37, 3); };
          const double grad = (rib(u + 1) - rib(u - 1)) * 7 * inward;
          // the snow reaches further down the ribs than the couloirs, in fingers
          const double reach = 3 + height * (0.62 + 0.42 * rib(u + 40));
          const double streak = Smooth(0.56, 0.64, Fbm(u * 0.32, y * 0.035 + px, 3)) * Smooth(1, 5, depth);
          // a stand of spruce climbing the slope behind the cabin, jagged on top
          const double cx = x + 0.5 - 152;
          const double wood = kWL - 18.5 + 9 * Sq(cx / 19) + 1.5 * (Noise(x * 0.7, 9) - 0.5) -
                              2.6 * Hash(x, 77) * ((x & 1) ? 1 : 0.3);
          const double snow = Smooth(reach + 1.6, reach - 1.6, depth) * (1 - Smooth(kWL - 3, kWL - 0.5, y)) * (1 - 0.5 * streak);
          const double lit = Clamp(0.35 + 0.55 * face + grad * 0.5);
          // blue-grey rock below the snow, a little lighter on the lit faces
          const double rv = 0.75 + 0.5 * Fbm(x * 0.4, y * 0.4, 2);
          const double rr = (0.05 + 0.03 * lit) * rv, rg = (0.065 + 0.035 * lit) * rv, rb = (0.11 + 0.05 * lit) * rv;
          const double s = 0.34 + 0.66 * std::pow(lit, 1.5);
          sr_[k] = (float)Mix(rr, 0.62 * s + 0.04, snow);
          sg_[k] = (float)Mix(rg, 0.7 * s + 0.05, snow);
          sb_[k] = (float)Mix(rb, 0.86 * s + 0.09, snow);
          rec_[k] = (float)(snow * (0.25 + 0.75 * lit) + 0.06);
          rim_[k] = (float)(Smooth(2.2, 0.3, depth) * 0.5);
          if (y > wood && cx > -14 - 2 * Hash(r, 3) && cx < 13 + 2 * Hash(r, 4)) {
            mat_[k] = TREE;
            const double h = Hash(x * 13 + r, 5);
            sr_[k] = (float)(0.02 + 0.03 * h), sg_[k] = (float)(0.045 + 0.045 * h), sb_[k] = (float)(0.06 + 0.04 * h);
            rec_[k] = 0.05f;
            rim_[k] = (float)(Smooth(wood + 1.6, wood + 0.2, y) * (0.7 + 0.3 * h));
          }
        } else if (y >= far_top[x]) {
          mat_[k] = FAR;
          const double depth = y - far_top[x];
          const double snow = Smooth(0.5, 0.62, Fbm(x * 0.18, y * 0.25, 3) * 0.6 + (1 - depth / 7) * 0.55);
          const double lit = 0.5 + 0.3 * (Noise(x * 0.25, y * 0.1) - 0.5);
          sr_[k] = (float)Mix(0.075, 0.22 * lit + 0.12, snow);
          sg_[k] = (float)Mix(0.1, 0.27 * lit + 0.15, snow);
          sb_[k] = (float)Mix(0.17, 0.36 * lit + 0.24, snow);
          rec_[k] = (float)(0.2 + 0.3 * snow);
        }
        // the shelf the cabin stands on, snowed over
        if (x > 132 && x < 180 && y >= ShoreTop(x)) {
          mat_[k] = SHORE;
          const double f = 0.6 + 0.3 * Fbm(x * 0.3, y * 0.5, 2);
          sr_[k] = (float)(0.26 * f), sg_[k] = (float)(0.3 * f), sb_[k] = (float)(0.42 * f);
          rec_[k] = 0.4f;
          rim_[k] = 0;
        }
      }
    }

    // a spruce treeline along the foot of both ranges, open where the fjord runs in
    auto solid = [&](int k) {
      const int m = mat_[k];
      return m == WALL || m == ROOF || m == PANE || m == DOOR || m == SHORE;
    };
    for (double x = -1; x < kW + 2;) {
      const double h = Hash(std::floor(x * 7), 21);
      const double open = Smooth(96, 80, x) + Smooth(122, 136, x);
      const bool on_shelf = x > 132 && x < 180;
      if (open > 0.05 && !(x > 136 && x < 166)) {
        const double th = (3.2 + Hash(std::floor(x * 3), 5) * 3 + (Hash(std::floor(x * 5), 8) > 0.7 ? 2.4 : 0)) *
                          std::min(1.0, open) * (on_shelf ? 0.7 : 1);
        if (th > 1.5)
          Spruce(x + Hash(std::floor(x), 2), th, 1 + Hash(std::floor(x), 4) * 0.6,
                 on_shelf ? ShoreTop(x) - 0.4 : kWL + 0.3, on_shelf ? std::function<bool(int)>(solid) : nullptr);
      }
      x += 2 + 2.2 * h;
    }
  }

  // One spruce, its tip at (tx, tb - th), tw wide at the base. `guard`: cells to leave alone.
  void Spruce(double tx, double th, double tw, double tb, const std::function<bool(int)> &guard) {
    for (int r = std::max(0, (int)std::floor(tb - th)); r < kWL; ++r) {
      const double y = r + 0.5, dy = y - (tb - th);
      if (dy < 0 || y >= tb + 0.5) continue;
      const double tier = (dy + th * 0.3) / 1.8;
      const double w = (dy / th) * tw * (0.7 + 0.45 * (tier - std::floor(tier))) + 0.35;
      for (int x = std::max(0, (int)std::floor(tx - tw - 1)); x <= std::min(kW - 1.0, tx + tw + 1); ++x) {
        const int k = r * kW + x;
        const double ex = x + 0.5 - tx;
        if (std::fabs(ex) > w || (guard && guard(k))) continue;
        mat_[k] = TREE;
        const double h = Hash(x * 13 + r, 5);
        const double s = ex < 0 ? 0.7 : 0.3;  // the aurora is up and left
        sr_[k] = (float)(0.02 + 0.03 * s * h), sg_[k] = (float)(0.04 + 0.05 * s), sb_[k] = (float)(0.055 + 0.045 * s);
        rec_[k] = 0.05f;
        rim_[k] = (float)std::max(Smooth(1.6, 0.2, dy), ex < 0 && ex < -w + 1 ? 0.45 * Smooth(th, 0, dy) : 0.0);
      }
    }
  }

  // The cabin: red boards, a snowed roof, two warm panes, a door, a chimney.
  void BuildCabin() {
    const double roof_top = kEave - 8;
    const int chim = kCab1 - 5;
    const double chim_top = kEave - 8.5;
    const double cx = (kCab0 + kCab1 + 1) / 2.0;
    for (int r = 0; r < kWL; ++r) {
      for (int x = kCab0 - 3; x <= kCab1 + 3; ++x) {
        const int k = r * kW + x;
        const double y = r + 0.5;
        if (x >= kCab0 && x <= kCab1 && y >= kEave && y < kCabBase + 0.5) {
          mat_[k] = WALL;
          const double boards = (r & 1) ? 0.82 : 1;
          const double s = (0.5 + 0.5 * ((double)(kCab1 - x) / (kCab1 - kCab0))) * boards;
          sr_[k] = (float)(0.7 * s), sg_[k] = (float)(0.14 * s), sb_[k] = (float)(0.11 * s);
          rim_[k] = 0;
          if (((x >= 145 && x <= 148) || (x >= 156 && x <= 159)) && y >= kEave + 1.5 && y < kCabBase - 2) mat_[k] = PANE;
          if (x >= kDoor0 && x <= kDoor1 && y >= kEave + 1.5) {
            mat_[k] = DOOR;
            sr_[k] = 0.16f, sg_[k] = 0.06f, sb_[k] = 0.05f;
          }
        }
        const double half = 12.5 - (kEave - y) * 1.45;
        if (y >= roof_top && y < kEave && std::fabs(x + 0.5 - cx) <= half) {
          mat_[k] = ROOF;
          const bool snowy = y < kEave - 1;
          const double s = 0.78 + 0.22 * ((cx - x - 0.5) / 12);
          if (snowy) sr_[k] = (float)(0.78 * s), sg_[k] = (float)(0.84 * s), sb_[k] = (float)(0.96 * s);
          else sr_[k] = 0.12f, sg_[k] = 0.05f, sb_[k] = 0.06f;
          rec_[k] = snowy ? 0.5f : 0;
          rim_[k] = 0;
        }
        if (x >= chim && x <= chim + 1 && y >= chim_top && y < kEave - 4) {
          mat_[k] = WALL;
          const double s = x == chim ? 1 : 0.55;
          sr_[k] = (float)(0.2 * s), sg_[k] = (float)(0.21 * s), sb_[k] = (float)(0.27 * s);
          rim_[k] = 0;
        }
      }
    }
    // a few spruce on the shelf, beside the cabin
    auto building = [&](int k) {
      const int m = mat_[k];
      return m == WALL || m == ROOF || m == PANE || m == DOOR;
    };
    static const double kShelf[5][2] = {{134, 7}, {137.8, 10}, {166.5, 9}, {170, 6}, {174.5, 8}};
    for (const auto &s : kShelf) Spruce(s[0], s[1], 2.2, ShoreTop(s[0]) + 0.5, building);
  }

  // The two aurora curtains for this frame: where each hangs, how tall, how bright.
  void Curtains(double t) {
    for (int x = 0; x < kW; ++x) {
      const double u = (double)x / kW;
      // the main curtain sweeps down from the upper left, low over the fjord,
      // and lifts again to the right; ripples travel along it and fold it
      base_a_[x] = (float)(5 + 40 * std::pow(std::sin(std::min(1.0, u / 0.6) * kPi / 2), 1.5) - 13 * Smooth(0.6, 0.95, u) +
                           2.6 * std::sin(x * 0.07 - t * 0.55) + 1.4 * std::sin(x * 0.17 + t * 0.9 + 1.3) +
                           2.2 * std::sin(x * 0.22 + t * 1.2) + 4 * (Fbm(x * 0.015 + t * 0.03, 4.2, 2) - 0.5));
      tall_a_[x] = (float)(11 + 8 * Fbm(x * 0.03 - t * 0.05, 1.7, 2));
      env_a_[x] = (float)(Smooth(0.0, 0.2, u) * Smooth(0.98, 0.72, u) * (0.4 + 0.8 * Fbm(x * 0.022 - t * 0.07, 8.8, 3)));
      // a fainter curtain behind, higher up, on the right
      base_b_[x] = (float)(14 + 4 * std::sin(x * 0.035 + t * 0.3 + 2) + 1.6 * std::sin(x * 0.11 - t * 0.7));
      env_b_[x] = (float)(Smooth(0.45, 0.7, u) * Smooth(1.05, 0.85, u) * (0.25 + 0.5 * Fbm(x * 0.03 + t * 0.05, 3.3, 2)));
    }
    for (int i = 0; i <= kRays + 1; ++i) {
      const double u = i / 4.0;
      rays_a_[i] = (float)(0.14 + std::pow(Fbm(u * 0.6 + t * 0.35, t * 0.12, 3), 2.4) * 2.5);
      rays_b_[i] = (float)(0.1 + std::pow(Fbm(u * 0.45 - t * 0.2, 5 + t * 0.1, 3), 2.2) * 2.0);
    }
    for (int x = 0; x < kW; ++x) {  // the aurora's light falling on the land below
      double s = 0;
      for (int d = -24; d <= 24; d += 6) {
        const int xx = std::min(kW - 1, std::max(0, x + d));
        s += env_a_[xx] + 0.4 * env_b_[xx];
      }
      light_x_[x] = (float)(s / 9);
    }
  }

  double Ray(const std::vector<float> &arr, double u) const {
    const double s = u * 4;
    int i = (int)std::floor(s);
    const double f = s - i;
    i = ((i % kRays) + kRays) % kRays;
    return arr[i] + (arr[i + 1] - arr[i]) * f;
  }

  void SkyAndLand(double t, double flick) {
    for (int r = 0; r < kWL; ++r) {
      const double y = r + 0.5;
      const double v = y / kWL;
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x;
        const int m = mat_[k];
        double cr, cg, cb;
        if (m == AIR) {
          const double hz = 0.85 + 0.3 * haze_[k];
          cr = (0.025 + 0.03 * v * v) * hz;
          cg = (0.04 + 0.07 * v * v) * hz;
          cb = (0.1 + 0.11 * v * v) * hz;
          // curtain A: a sharp lower hem, rays rising and fading to violet
          double a = 0;
          const double d = base_a_[x] - y;
          if (d > -4 && d < 46) {
            const double bend = std::fabs(base_a_[std::min(kW - 1, x + 1)] - base_a_[std::max(0, x - 1)]);
            const double hc = tall_a_[x];
            const double lean = Ray(rays_a_, x + d * 0.22);
            const double prof = d < 0 ? std::exp(-d * d * 0.9) : (1 - std::exp(-(d + 0.4) * 1.1)) * std::exp(-d / hc);
            // the rays, over a continuous bright band along the hem
            const double band = d < 0 ? std::exp(-d * d) : std::exp(-d / 3);
            a = (prof * lean + 0.3 * band * (0.55 + 0.45 * std::min(1.4, lean))) * env_a_[x] * (1.15 + 0.35 * bend);
            const double up = Clamp(d / (hc * 1.6));
            const double gk = 1 - Smooth(0, 0.5, up), vk = Smooth(0.4, 0.9, up);
            const double tk = 1 - gk - vk;
            cr += a * (0.18 * gk + 0.06 * tk + 0.42 * vk);
            cg += a * (1.0 * gk + 0.78 * tk + 0.16 * vk);
            cb += a * (0.48 * gk + 0.7 * tk + 0.75 * vk);
            // pink at the very hem where it is brightest
            const double hem = std::exp(-Sq(d + 0.6) * 1.2) * Smooth(0.3, 0.8, a) * 0.8 * (0.45 + 0.55 * std::min(1.0, lean));
            cr += hem * 0.95, cg *= 1 - 0.55 * std::min(1.0, hem * 1.6), cb += hem * 0.4;
          }
          // curtain B, further away, thinning out toward the top of the frame
          const double db = base_b_[x] - y;
          if (db > -3 && db < 30) {
            const double prof = db < 0 ? std::exp(-db * db) : (1 - std::exp(-(db + 0.4))) * std::exp(-db / 9);
            const double b = prof * Ray(rays_b_, x + db * 0.18) * env_b_[x] * 0.85 * Smooth(0, 8, y);
            const double up = Clamp(db / 12);
            cr += b * (0.1 + 0.4 * up);
            cg += b * (0.75 - 0.5 * up);
            cb += b * (0.7 + 0.2 * up);
            a += b;
          }
          // a little glow round the curtain, kept tight under the hem so the
          // hem reads as an edge over dark sky
          const double below = y - base_a_[x];
          const double gl = env_a_[x] * (below > 0 ? std::exp(-below / 6) * 0.1 : std::exp(below / 8) * 0.18);
          cr += gl * 0.12, cg += gl * 0.62, cb += gl * 0.52;
          // airglow on the horizon
          const double ag = std::exp(-(kWL - y) / 10) * (0.1 + 0.16 * light_x_[x]);
          cg += ag * 0.7, cb += ag * 0.75, cr += ag * 0.2;
          const double st = star_[k];
          if (st > 0) {
            const double tw = 0.7 + 0.3 * std::sin(t * (1.3 + 3 * Hash(x, r)) + 6.28 * Hash(r, x));
            const double s = st * tw * Clamp(1 - a * 1.6) * Smooth(kWL - 2, 30, y);
            cr = std::max(cr, s * 0.9), cg = std::max(cg, s * 0.94), cb = std::max(cb, s);
          }
        } else {
          cr = sr_[k], cg = sg_[k], cb = sb_[k];
          const double L = light_x_[x] * rec_[k];
          cr += L * 0.03, cg += L * 0.14, cb += L * 0.1;
          const double e = rim_[k];
          if (e > 0) {
            const double q = e * (m == TREE ? 0.2 + 0.45 * light_x_[x] : 0.05 + 0.22 * light_x_[x]);
            cr += q * 0.25, cg += q * 0.95, cb += q * 0.7;
          }
          if (m == PANE) {
            const double f = flick + 0.04 * std::sin(t * 5.3 + x);
            cr = f, cg = 0.76 * f, cb = 0.38 * f;
          } else if (m == DOOR && x == kDoor1 && r > kEave + 1) {  // light through the crack of the door
            cr = 0.55 * flick, cg = 0.36 * flick, cb = 0.14 * flick;
          }
        }
        const double lg = lamp_land_[k] * flick;
        if (lg > 0) cr += lg, cg += lg * 0.62, cb += lg * 0.26;
        R_[k] = (float)cr, G_[k] = (float)cg, B_[k] = (float)cb;
      }
    }
  }

  std::vector<uint8_t> mat_;
  std::vector<float> sr_, sg_, sb_;  // the land's own colour
  std::vector<float> rec_;           // how much aurora light a cell picks up
  std::vector<float> rim_;           // aurora light caught on ridgelines and treetops
  std::vector<float> lamp_land_, haze_, star_;
  std::vector<uint8_t> gap_;         // water rows that break the reflection into strips
  std::vector<float> base_a_, tall_a_, env_a_, base_b_, env_b_, rays_a_, rays_b_;  // per frame
  std::vector<float> R_, G_, B_;     // sky and land this frame, mirrored into the water
  std::vector<float> light_x_;
};

}  // namespace scene
