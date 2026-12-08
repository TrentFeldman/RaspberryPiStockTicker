// scenes/marine_drive.h - Mumbai's "queen's necklace" at night, from Malabar Hill.
//
// Ported from ascii.rest's "marine drive" (MIT, Copyright (c) 2026 bas3line).
// A string of sodium lamps sweeps round the bay to the towers at Nariman
// Point, cars trail light along the road, the bay carries long wavering
// reflections, ships ride at anchor and one lamp near us is failing.
// Everything along the curve is placed by distance along it, so buildings,
// lamps and cars shrink together toward the point. The picture is built once
// (constructor); each frame adds clouds, water, cars and flickering lights.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "scene.h"

namespace scene {

class MarineDrive : public Scene {
 public:
  MarineDrive()
      : mat_(kW * kH, SKY), sR_(kW * kH), sG_(kW * kH), sB_(kW * kH), lane_(kW * kH), sky_glow_(kW * kH),
        lamp_i_(kW * kH), lamp_w_(kW * kH), flick_i_(kW * kH), flick_w_(kW * kH),
        refl_r_(kW * kH), refl_g_(kW * kH), refl_b_(kW * kH), refl_fl_(kW * kH),
        cover_(kCW * kHZ), clit_(kCW * kHZ), clear_(kW * kH), col_u_(kW), bld_at_(kW, -1) {
    BuildDrive();
    BuildPicture();
    BuildShips();
    BuildLampLight();
    BuildMirror();
    BuildClouds();
    BuildCars();
  }

  void Render(double t, float *rgb) override {
    const double drift = t * 1.3;
    MoveCars(t);
    // the failing lamp
    const bool sputter = std::sin(t * 0.7) > 0.45;
    const double lamp_on = sputter ? (Hash(std::floor(t * 9), 77) > 0.45 ? 1 : 0.15) : 1;

    for (int r = 0; r < kH; ++r) {
      const double y = r + 0.5;
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x;
        const int m = mat_[k];
        double cr = sR_[k], cg = sG_[k], cb = sB_[k];
        if (m == SKY) {
          const double sx = x + drift;
          const long ix = (long)std::floor(sx);
          const double fx = sx - ix;
          const long i0 = r * kCW + ix % kCW, i1 = r * kCW + (ix + 1) % kCW;
          const double c = (cover_[i0] + (cover_[i1] - cover_[i0]) * fx) * clear_[k];
          if (c > 0.01) {
            const double l = clit_[i0] + (clit_[i1] - clit_[i0]) * fx;
            const double g = sky_glow_[k];
            // grey-violet, warmed underneath by the city
            const double dmx = x + 0.5 - kMoonX, dmy = y - kMoonY;
            const double dm = std::sqrt(dmx * dmx + dmy * dmy);
            const double near = std::exp(-dm / 16);
            const double b = Clamp(0.1 + l * (0.42 + 0.9 * g + 0.5 * near));
            const double kr = b < 0.5 ? Mix(0.05, 0.22, b * 2) : Mix(0.22, 0.9, b * 2 - 1);
            const double kg = b < 0.5 ? Mix(0.06, 0.26, b * 2) : Mix(0.26, 0.88, b * 2 - 1);
            const double kb = b < 0.5 ? Mix(0.15, 0.44, b * 2) : Mix(0.44, 0.92, b * 2 - 1);
            // low cloud thins into the haze, so the horizon and the ships stay clear
            const double a = std::min(1.0, c * 1.1) * Smooth(kMoonR, kMoonR + 4, dm) * (1 - 0.8 * Smooth(27, 37, y));
            cr = Mix(cr, kr, a), cg = Mix(cg, kg, a), cb = Mix(cb, kb, a);
          } else if (y < kHZ - 14 && Hash(x, r * 3 + 11) > 0.993) {
            const double tw = 0.3 + 0.2 * std::sin(t * (1.3 + Hash(x, r) * 2.5) + Hash(r, x) * 6.28);
            cr = std::max(cr, tw * 0.9), cg = std::max(cg, tw * 0.9), cb = std::max(cb, tw);
          }
          const double li = lamp_i_[k], lw = lamp_w_[k];
          cr += li * kSodium[0] + lw, cg += li * kSodium[1] + lw * 0.95, cb += li * kSodium[2] + lw * 0.8;
        } else if (m == WATER) {
          const double v = (y - kHZ) / (kH - kHZ);
          const double w = 0.6 * Noise(x * 0.06 + t * 0.1, y * 0.5 - t * 0.5) + 0.4 * Noise(x * 0.18 - t * 0.2, y * 1.0 - t * 1.0);
          const double swell = 0.45 + 0.95 * w;
          // brighter toward the open sea and the moon
          const double open = 0.85 + 0.3 * ((double)x / kW);
          cr = (0.05 - 0.01 * v) * swell * open, cg = (0.095 - 0.015 * v) * swell * open, cb = (0.23 - 0.03 * v) * swell * open;
          // the moon's road on the open water
          const double road = std::exp(-Sq((x + 0.5 - kMoonX) / (0.8 + (y - kHZ) * 0.12)));
          const double glint = Smooth(0.52, 0.8, 0.45 * w + 0.55 * Noise(x * 0.3 + t * 0.3, y * 1.4 - t * 1.4)) * road;
          cr += 0.9 * glint + 0.03 * road, cg += 0.88 * glint + 0.035 * road, cb += 0.8 * glint + 0.05 * road;
          // the reflections, pushed sideways by the swell and broken into dashes
          const double wob = (Noise(x * 0.05 + 7, y * 0.32 - t * 0.7) - 0.5) * (1.4 + 4.5 * v);
          const double sx = std::min(kW - 1.001, std::max(0.0, x + wob));
          const int i0 = r * kW + (int)sx;
          const double fx = sx - (int)sx;
          const double dash = 0.45 + 0.9 * Smooth(0.2, 0.55, Noise(x * 0.16 + 3, y * 0.85 - t * 1.3));
          auto ref = [&](const std::vector<float> &a) { return (a[i0] + (a[i0 + 1] - a[i0]) * fx) * dash; };
          const double fl = ref(refl_fl_) * lamp_on;
          const double rr = ref(refl_r_) + fl * kSodium[0], rg = ref(refl_g_) + fl * kSodium[1], rb = ref(refl_b_) + fl * kSodium[2];
          // where the warm light lies on the water it replaces the blue, so the
          // streaks stay gold instead of mixing to pink
          const double kill = 1 - 0.9 * Clamp((rr - rb) * 3);
          cr = cr * kill + rr, cg = cg * kill + rg, cb = cb * kill + rb;
        } else if (m == ROAD) {
          const int L = lane_[k];
          const double a = (L & 1) ? col_a_[x] : 0, b = (L & 2) ? col_b_[x] : 0;
          cr += a * 0.8 + b * 1.0, cg += a * 0.1 + b * 0.9, cb += a * 0.08 + b * 0.72;
        }
        if (m != WATER) {
          const double f = flick_i_[k] * lamp_on, fw = flick_w_[k] * lamp_on;
          if (f != 0) cr += f * kSodium[0] + fw, cg += f * kSodium[1] + fw * 0.95, cb += f * kSodium[2] + fw * 0.8;
        }
        Put(rgb, k, cr, cg, cb);
      }
    }

    // rooms whose light changes, and the aviation lights
    for (const Room &w : rooms_) {
      if (w.tv) {
        // a television: cold light that jumps
        const double f = 0.5 + 0.5 * std::sin(t * 11 + w.phase) * std::sin(t * 4.3 + w.phase * 2);
        Put(rgb, w.k, sR_[w.k] - w.r + f * w.r * 0.45, sG_[w.k] - w.g + f * w.r * 0.6, sB_[w.k] - w.b + f * w.r);
      } else {
        // a light switched off for a while, then on again
        const double f = std::sin(t * w.rate * 0.5 + w.phase) > -0.6 ? 1 : 0;
        Put(rgb, w.k, sR_[w.k] - w.r * (1 - f), sG_[w.k] - w.g * (1 - f), sB_[w.k] - w.b * (1 - f));
      }
    }
    for (const Beacon &b : beacons_) {
      if (b.k < 0) continue;
      const bool on = std::sin(t * 2.4 + b.phase) > 0.3;
      Put(rgb, b.k, on ? 1 : 0.3, on ? 0.2 : 0.06, on ? 0.15 : 0.05);
    }
  }

 private:
  static constexpr int kHZ = 40;  // the sea horizon
  static constexpr double kTip = 176;  // Nariman Point, where the necklace ends
  static constexpr double kMoonX = 189, kMoonY = 13, kMoonR = 4.5;
  static constexpr int kCW = 800;  // the cloud field's width (it wraps)
  static constexpr int kFlick = 6;  // the failing lamp
  static constexpr double kSodium[3] = {1, 0.56, 0.18};
  static constexpr double kStep = 0.25;  // distance-table spacing, in columns
  static constexpr double kBin = 0.2, kU0 = -6;  // car-light bins along the drive
  enum : uint8_t { SKY, WATER, FAR, TOWER, FRONT, ROAD, WALL, POLE, SHIP };
  struct Building { double u0, u1; int floors; double tone; bool crown; };
  struct Lamp { double x, y, s; };
  struct Room { int k; double r, g, b; bool tv; double rate, phase; };
  struct Beacon { int k; double phase; };
  struct Car { double p0, v; int dir; };

  static void Put(float *rgb, int k, double r, double g, double b) {
    rgb[k * 3] = (float)std::max(0.0, r), rgb[k * 3 + 1] = (float)std::max(0.0, g), rgb[k * 3 + 2] = (float)std::max(0.0, b);
  }

  // The shoreline: steep and near at the left, flat and far toward the point.
  static double ShoreF(double x) { return 50 + 34 * std::pow(std::max(0.0, 1 - x / kTip), 2.2); }
  // How large one unit of distance along the drive looks at column x.
  static double ScF(double x) { return 0.5 + 1.9 * std::pow(std::max(0.0, 1 - x / kTip), 1.5); }
  static double SeaTop(double x) { return x <= kTip ? ShoreF(x) : std::max<double>(kHZ, 50 - (x - kTip) * 1.6); }
  static double WallTopF(double x) { return ShoreF(x) - std::max(1.0, ScF(x)); }
  static double RoadTopF(double x) { return WallTopF(x) - std::max(1.0, 1.5 * ScF(x)); }
  // The city's sodium glow in the sky, weaker out over the open sea.
  static double GlowF(double x, double y) {
    const double over = 0.5 + 0.5 * Smooth(kTip + 24, kTip - 16, x);
    const double h = std::max(0.0, kHZ - y);
    return over * (std::exp(-h / 4) * 0.5 + std::exp(-h / 12) * 0.12);
  }

  // Distance along the drive at column x, and back.
  double Uof(double x) const {
    const int nu = (int)u_tab_.size();
    const double f = std::max(0.0, std::min(nu - 1.001, x / kStep));
    const int i = (int)f;
    return u_tab_[i] + (u_tab_[i + 1] - u_tab_[i]) * (f - i);
  }
  double XofU(double u) const {
    double lo = 0, hi = kTip;
    for (int i = 0; i < 30; ++i) {
      const double m = (lo + hi) / 2;
      if (Uof(m) < u) lo = m;
      else hi = m;
    }
    return (lo + hi) / 2;
  }

  // The distance table, the lamps and the front row of art deco blocks.
  void BuildDrive() {
    const int nu = (int)std::ceil((kTip + 4) / kStep) + 2;
    u_tab_.assign(nu, 0);
    for (int i = 1; i < nu; ++i) {
      const double x = (i - 0.5) * kStep;
      const double sl = (ShoreF(x + 0.05) - ShoreF(x - 0.05)) / 0.1;
      u_tab_[i] = (float)(u_tab_[i - 1] + (std::sqrt(1 + sl * sl) * kStep) / ScF(x));
    }
    u_end_ = Uof(kTip);
    for (double u = 0.6; u < u_end_ - 0.4; u += 3.75) {
      const double lx = XofU(u), s = ScF(lx);
      lamps_.push_back({lx, WallTopF(lx) - 2.4 * s, s});
    }
    for (double u = -4; u < u_end_;) {
      const int i = (int)blds_.size();
      const double w = 7 + 7 * Hash(i, 21);
      // art deco blocks of five to eight storeys, and towers at the near, hilly end
      const int tall = (int)Round(7 * Smooth(26, 2, u) * (0.6 + 0.4 * Hash(i, 26)));
      blds_.push_back({u, u + w, 5 + (int)std::floor(Hash(i, 22) * 4) + tall, 0.75 + 0.5 * Hash(i, 23), Hash(i, 24) > 0.45});
      u += w + 0.4 + 1.8 * Hash(i, 25);
    }
    for (int x = 0; x < kW; ++x) {
      col_u_[x] = (float)Uof(x + 0.5);
      if (x + 0.5 > kTip) continue;
      for (int i = 0; i < (int)blds_.size(); ++i)
        if (col_u_[x] >= blds_[i].u0 && col_u_[x] < blds_[i].u1) bld_at_[x] = i;
    }
  }

  // Everything that stands still: far city, towers, buildings, road, sky, moon.
  void BuildPicture() {
    // towers behind, a cluster at the point: centre, half width, top row, warm light
    static const double kTowers[12][4] = {
        {24, 4.5, 21, 0}, {97, 2.5, 27, 1}, {107, 2, 22, 0}, {118, 3, 30, 0}, {126, 2, 25, 1}, {136, 3, 23, 0},
        {142.5, 2, 15, 1}, {149, 3.5, 27, 0}, {156, 2.5, 19, 0}, {162, 3, 12, 1}, {168.5, 2.5, 21, 0}, {173, 2, 28, 1},
    };
    static const double kMaria[3][3] = {{-1.4, -1.2, 1.6}, {1.3, 0.8, 1.4}, {-0.6, 2, 1.1}};  // darker seas on the moon
    for (int r = 0; r < kH; ++r) {
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x;
        const double xc = x + 0.5, y = r + 0.5;
        if (y >= SeaTop(xc)) {
          mat_[k] = WATER;
          continue;
        }
        int m = SKY;
        double cr = 0, cg = 0, cb = 0;

        const double blk = std::floor((x + 40 * Fbm(x * 0.02, 5, 2)) / 3);
        const double far_top = kHZ - 0.4 - (0.4 + 5 * std::pow(Hash(blk, 7), 3)) * (0.5 + 0.5 * Fbm(x * 0.05, 2, 2));
        if (xc < kTip + 7 && y >= far_top) {
          // the far city: low blocks in the haze, pricked with tiny lights
          m = FAR;
          const double g = GlowF(xc, kHZ - 2);
          cr = 0.03 + 0.05 * g, cg = 0.04 + 0.03 * g, cb = 0.08 + 0.02 * g;
          if (Hash(x * 3 + 1, r * 7 + 2) < 0.035) {
            const double v = 0.25 + 0.45 * Hash(x, r * 5 + 9);
            const bool cool = Hash(x * 5, r) < 0.3;
            cr += v * (cool ? 0.8 : 1), cg += v * (cool ? 0.85 : 0.7), cb += v * (cool ? 1 : 0.4);
          }
        }

        for (int ti = 0; ti < 12; ++ti) {
          const double tx = kTowers[ti][0], hw = kTowers[ti][1], warm = kTowers[ti][3];
          const int top = (int)kTowers[ti][2];
          const double dx = xc - tx;
          if (std::fabs(dx) > hw || y < top) continue;
          m = TOWER;
          // dark glass, its moonward edge catching a little light
          cr = 0.015, cg = 0.018, cb = 0.035;
          if (dx > hw - 1) cr += 0.04, cg += 0.055, cb += 0.1;
          const double g = GlowF(xc, y) * 0.2;
          cr += g * 0.42, cg += g * 0.21, cb += g * 0.1;
          const int fr = r - top;
          if (fr == 0) {
            cr += 0.08, cg += 0.1, cb += 0.16;  // the rooftop's edge
          } else if (fr > 0 && fr % 2 == 1 && std::fabs(dx) < hw - 0.5) {
            const double seg = std::floor((xc - tx + hw) / 3);
            const double h = Hash(ti * 17 + seg, r * 13 + 3);
            if (h < 0.5) {
              const double v = 0.4 + 0.3 * Hash(ti * 7 + seg, r);
              const bool cool = warm != 0 ? h < 0.1 : h > 0.1;
              cr += v * (cool ? 0.72 : 1), cg += v * (cool ? 0.84 : 0.72), cb += v * (cool ? 1 : 0.42);
            }
          }
          if (fr == 0 && std::fabs(dx) < 0.6 && top < 20) beacons_.push_back({k - kW, ti * 1.7});
        }

        if (xc <= kTip) {
          const double s = ScF(xc), wt = WallTopF(xc), rt = RoadTopF(xc);
          const int bi = bld_at_[x];
          if (bi >= 0 && y < rt) {
            const Building &b = blds_[bi];
            const double uu = col_u_[x] - b.u0, bw = b.u1 - b.u0;
            const double f = (rt - y) / s;  // height above the road, in storeys of 1.7
            double hgt = b.floors * 1.7 + 1.1;
            if (b.crown && uu > bw * 0.32 && uu < bw * 0.68) hgt += 1.6;
            if (f < hgt) {
              m = FRONT;
              const bool edge = uu < 0.5 || uu > bw - 0.5;
              const double t0 = b.tone * (edge ? 1.35 : 1);
              // pale art deco plaster, warm where the street lamps reach it
              cr = 0.03 * t0, cg = 0.035 * t0, cb = 0.06 * t0;
              const double up = std::exp(-f / 2) * 0.16;
              cr += up * kSodium[0], cg += up * kSodium[1], cb += up * kSodium[2];
              const double sill = b.floors * 1.7 + 0.6;
              if (f > hgt - 0.6 / s || (f > sill && f < sill + 0.5 / s)) cr += 0.1, cg += 0.13, cb += 0.22;  // cornice, moonlit
              if (uu > bw - 0.7 / s - 0.2) cr += 0.04, cg += 0.06, cb += 0.12;  // the corner toward the moon
              const double fi = std::floor((f - 0.9) / 1.7);
              const double ff = (f - 0.9) - fi * 1.7;
              const double col = std::floor((uu - 0.3) / 1.5);
              const double cu = uu - 0.3 - col * 1.5;
              const bool fine = s * 1.7 >= 2.6;
              const bool in_win = fi >= 0 && fi < b.floors && uu > 0.7 && uu < bw - 0.7 &&
                                  (fine ? ff > 0.45 && ff < 1.35 && cu > 0.35 && cu < 1.15 : true);
              if (in_win && !fine) {
                // too far to count rooms: each storey reads as a band of light,
                // broken where rooms are dark
                const double v = 0.04 + 0.26 * Sq(Hash(bi * 13 + std::floor(uu / 3.2), fi * 7 + 1));
                cr += v, cg += v * 0.8, cb += v * 0.55;
                if (Hash(x * 7 + 3, r * 11) < 0.035) cr += 0.4, cg += 0.36, cb += 0.28;
              } else if (in_win) {
                const double h = Hash(bi * 97 + col, fi * 31 + 5);
                if (h < (fine ? 0.3 : 0.2)) {
                  const double v = (0.35 + 0.3 * Hash(bi * 13 + col, fi)) * (fine ? 1 : 0.7);
                  const double kind = Hash(bi * 7 + col, fi * 3 + 1);
                  double wr = 1, wg = 0.84, wb = 0.58;  // tungsten, paler than the lamps
                  if (kind < 0.25) wr = 0.82, wg = 0.9, wb = 1;  // tube light
                  cr += v * wr, cg += v * wg, cb += v * wb;
                  const double fk = Hash(bi * 5 + col, fi * 11 + 7);
                  if (fk < 0.07) rooms_.push_back({k, v * wr, v * wg, v * wb, fk < 0.025, 0.3 + fk * 9, fk * 400});
                } else if (fine) {
                  cr *= 0.7, cg *= 0.7, cb *= 0.8;
                }
              }
            }
          }
          if (y >= rt && y < wt) {
            m = ROAD;
            cr = 0.07, cg = 0.05, cb = 0.05;
            const double lf = (y - rt) / (wt - rt);
            lane_[k] = wt - rt < 1.8 ? 3 : lf < 0.5 ? 1 : 2;  // 1 far lane, 2 near lane, 3 both
          } else if (y >= wt) {
            m = WALL;  // the sea wall and the promenade along it
            cr = 0.1, cg = 0.09, cb = 0.1;
          }
          for (const Lamp &l : lamps_)
            if (l.s > 1.15 && std::fabs(xc - l.x) < 0.5 && y > l.y && y < wt) m = POLE, cr = 0.09, cg = 0.08, cb = 0.09;
        }

        if (m == SKY) {
          // navy overhead to a sodium haze on the horizon
          const double v = y / kHZ;
          // brighter over the point, so its towers stand dark against the haze
          const double g = GlowF(xc, y) * (1 + 0.6 * Smooth(84, 98, xc) * Smooth(186, 174, xc)) +
                           0.2 * std::exp(-std::max(0.0, kHZ - y) / 14) * Smooth(84, 104, xc) * Smooth(188, 172, xc);
          const double veil = 0.88 + 0.24 * Fbm(x * 0.05, r * 0.08, 3);
          // the last of the blue hour, deepening overhead
          const double vv = std::pow(v, 1.4);
          cr = (0.03 + 0.07 * vv) * veil + g * 0.42;
          cg = (0.05 + 0.12 * vv) * veil + g * 0.22;
          cb = (0.15 + 0.24 * vv) * veil + g * 0.1;
          // a pale sea haze on the open horizon, for the ships to sit against
          const double hzn = std::exp(-std::max(0.0, kHZ - y) / 3.5) * Smooth(172, 186, xc) * 0.16;
          cr += hzn * 0.6, cg += hzn * 0.7, cb += hzn * 0.95;
          // a hazy moon over the open sea
          const double dmx = xc - kMoonX, dmy = y - kMoonY;
          const double dm = std::sqrt(dmx * dmx + dmy * dmy);
          const double halo = std::exp(-dm / 22) * 0.13 + std::exp(-dm / 6) * 0.26;
          cr += halo * 0.9, cg += halo * 0.86, cb += halo * 0.8;
          // a darker ring just off the limb, so the disc's edge pops
          const double ring = 0.03 * Smooth(4.6, 5.6, dm) * Smooth(8.5, 6.5, dm);
          cr -= ring, cg -= ring, cb -= ring * 0.8;
          if (dm < kMoonR) {
            double face = 0.9 + 0.1 * Fbm(x * 0.6, r * 0.6, 2);
            for (const auto &mr : kMaria) {
              const double d2 = (Sq(dmx - mr[0]) + Sq(dmy - mr[1])) / (mr[2] * mr[2]);
              if (d2 < 1) face -= 0.14 * (1 - d2);
            }
            const double a = Smooth(kMoonR, kMoonR - 0.8, dm);
            cr = Mix(cr, face, a), cg = Mix(cg, face * 0.95, a), cb = Mix(cb, face * 0.86, a);
          }
          sky_glow_[k] = (float)g;
        }
        mat_[k] = m;
        sR_[k] = (float)cr, sG_[k] = (float)cg, sB_[k] = (float)cb;
      }
    }
  }

  // Ships riding at anchor beyond the point: a long freighter with its bridge
  // aft and a smaller boat further out; white mastheads, warm deck lights, a red port light.
  static constexpr double kShipLights[9][5] = {
      {184, 35, 1, 1, 1}, {190, 34, 1, 1, 1}, {185, 37, 1, 0.78, 0.45}, {187, 37, 1, 0.8, 0.5}, {189, 36, 1, 0.82, 0.5},
      {191, 36, 1, 0.8, 0.5}, {197, 36, 1, 1, 1}, {196, 38, 1, 0.78, 0.45}, {199, 38, 0.95, 0.22, 0.18},
  };
  void BuildShips() {
    auto hull = [](int x, int r) {
      return (r >= 38 && x >= 182 && x <= 192) || (r == 37 && x >= 183 && x <= 192) ||
             (r >= 35 && r <= 36 && x >= 189 && x <= 191) || (r >= 35 && r <= 36 && x == 184) ||
             (r >= 38 && x >= 195 && x <= 199) || (r == 37 && x >= 196 && x <= 197);
    };
    for (int r = 34; r < 40; ++r)
      for (int x = 180; x < kW; ++x) {
        if (!hull(x, r)) continue;
        const int k = r * kW + x;
        mat_[k] = SHIP, sR_[k] = 0.002f, sG_[k] = 0.002f, sB_[k] = 0.004f;
      }
    for (const auto &l : kShipLights) {
      const int k = (int)l[1] * kW + (int)l[0];
      mat_[k] = SHIP, sR_[k] = (float)l[2], sG_[k] = (float)l[3], sB_[k] = (float)l[4];
    }
  }

  // Lamp light: a hot core, a halo, a wide warm spill, and each lamp's
  // reflection, a long column broken by the swell, reaching toward us.
  void BuildLampLight() {
    for (int j = 0; j < (int)lamps_.size(); ++j) {
      const Lamp &l = lamps_[j];
      const double core = 0.34 + 0.3 * l.s, halo = 0.4 + 0.4 * l.s, spill = 1.2 + 1.5 * l.s;
      const double R = std::ceil(spill * 3.2);
      std::vector<float> &into = j == kFlick ? flick_i_ : lamp_i_;
      std::vector<float> &hot = j == kFlick ? flick_w_ : lamp_w_;
      for (int r = std::max(0, (int)std::floor(l.y - R)); r < std::min<double>(kH, l.y + R); ++r)
        for (int x = std::max(0, (int)std::floor(l.x - R)); x < std::min<double>(kW, l.x + R); ++x) {
          const int k = r * kW + x;
          if (mat_[k] == WATER) continue;
          const double dx = x + 0.5 - l.x, dy = r + 0.5 - l.y;
          const double d = std::sqrt(dx * dx + dy * dy);
          const double c = std::exp(-Sq(d / core)) * 2.2;
          into[k] += (float)(c * 0.7 + std::exp(-d / halo) * 0.24 + std::exp(-d / spill) * 0.02);
          hot[k] += (float)(c * 0.3);
        }
      const double sy = ShoreF(l.x);
      const double wj = 0.4 + 0.7 * l.s, len = 2 + 8 * l.s;
      for (int r = (int)std::floor(sy); r < kH; ++r) {
        const double dy = r + 0.5 - sy;
        if (dy < 0) continue;
        const double a = std::exp(-dy / (len * 1.7)) * (0.3 + 0.15 * l.s) * Smooth(-0.5, 1.5, dy);
        if (a < 0.004) break;
        for (int x = std::max(0, (int)std::floor(l.x - 3 * wj - 1)); x < std::min<double>(kW, l.x + 3 * wj + 1); ++x) {
          const int k = r * kW + x;
          if (mat_[k] != WATER) continue;
          const double g = a * std::exp(-Sq((x + 0.5 - l.x) / wj));
          if (j == kFlick) {
            refl_fl_[k] += (float)g;
          } else {
            refl_r_[k] += (float)(g * kSodium[0]), refl_g_[k] += (float)(g * kSodium[1]), refl_b_[k] += (float)(g * kSodium[2]);
          }
        }
      }
    }
    for (int k = 0; k < kW * kH; ++k) {
      const int m = mat_[k];
      if (m == WATER || m == SKY) continue;
      sR_[k] += (float)(lamp_i_[k] * kSodium[0] + lamp_w_[k]);
      sG_[k] += (float)(lamp_i_[k] * kSodium[1] + lamp_w_[k] * 0.95);
      sB_[k] += (float)(lamp_i_[k] * kSodium[2] + lamp_w_[k] * 0.8);
    }
    // the ships' lights stretch down the water too
    for (const auto &l : kShipLights) {
      const int x = (int)l[0];
      for (int r = kHZ; r < kHZ + 14; ++r) {
        const double a = std::exp(-(r - kHZ) / 5.0) * 0.35;
        for (int dx = -1; dx <= 1; ++dx) {
          const int k = r * kW + x + dx;
          if (x + dx >= kW || mat_[k] != WATER) continue;
          const double g = a * std::exp(-dx * dx * 2.5);
          refl_r_[k] += (float)(g * l[2]), refl_g_[k] += (float)(g * l[3]), refl_b_[k] += (float)(g * l[4]);
        }
      }
    }
  }

  // The mirror: each water cell sees the picture above the shore, flipped and
  // stretched toward us, dimmed. Only the lights carry across: the sky, the
  // towers' lit floors, the ships.
  void BuildMirror() {
    for (int r = 0; r < kH; ++r)
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x;
        if (mat_[k] != WATER) continue;
        const double sy = SeaTop(x + 0.5), d = r + 0.5 - sy;
        double ar = 0, ag = 0, ab = 0;
        int n = 0;
        for (int o = 0; o < 3; ++o) {
          const int ym = (int)std::floor(sy - d * 0.55 - 0.3 - o * 0.7);
          if (ym < 0) continue;
          const int q = ym * kW + x;
          if (mat_[q] == WATER) continue;
          ++n;
          if (mat_[q] == SKY) {
            ar += sR_[q], ag += sG_[q], ab += sB_[q];
          } else if (mat_[q] == TOWER || mat_[q] == SHIP) {
            ar += std::max(0.0, sR_[q] - 0.25) * 0.6, ag += std::max(0.0, sG_[q] - 0.25) * 0.6, ab += std::max(0.0, sB_[q] - 0.25) * 0.6;
          }
        }
        const double a = 0.32 * std::exp(-d / 30);
        if (n) refl_r_[k] += (float)(ar / n * a), refl_g_[k] += (float)(ag / n * a), refl_b_[k] += (float)(ab / n * a);
        // and a soft warm sheen off the whole lit shore
        if (x + 0.5 <= kTip + 4) {
          const double sh = 0.025 * std::exp(-d / 5) * Smooth(kTip + 4, kTip - 6, x + 0.5);
          refl_r_[k] += (float)(sh * kSodium[0]), refl_g_[k] += (float)(sh * kSodium[1]), refl_b_[k] += (float)(sh * kSodium[2]);
        }
      }
  }

  // Clouds: low stratus lit from beneath by the city, wrapping so they drift forever.
  static double Density(double x, double y) {
    const double q = Fbm(x * 0.01, y * 0.05, 3, 8);
    const double d = Fbm(x * 0.025 + q * 2.6, y * 0.07 + q * 1.3, 5, 20);
    const double yb = y + 14 * (Fbm(x * 0.005 + 3, 7, 2, 4) - 0.5);  // the bank's edge rises and falls
    return d + 0.05 * Smooth(2, 14, yb) - 0.1 * Smooth(6, 0, y) - 0.1 * Smooth(22, kHZ - 4, yb);
  }
  void BuildClouds() {
    for (int r = 0; r < kHZ; ++r)
      for (int x = 0; x < kCW; ++x) {
        const double y = r + 0.5;
        const double d = Density(x, y);
        cover_[r * kCW + x] = (float)(Smooth(0.47, 0.62, d) * 0.9);
        clit_[r * kCW + x] = (float)Clamp(0.5 + (d - Density(x - 1, y + 2.5)) * 9 - (d - 0.6) * 1.4);
      }
    // the sky behind the towers at the point is kept clear of low cloud, so
    // the dark glass reads against the city's haze
    for (int k = 0; k < kW * kH; ++k) {
      const double x = (k % kW) + 0.5, y = (k / kW) + 0.5;
      clear_[k] = (float)(1 - 0.9 * Smooth(84, 96, x) * Smooth(186, 176, x) * Smooth(20, 28, y));
    }
  }

  // Cars: tail lights heading out to the point, headlights coming home.
  void BuildCars() {
    nb_ = (int)std::ceil((u_end_ + 12) / kBin);
    lane_a_.assign(nb_, 0), lane_b_.assign(nb_, 0);
    for (int i = 0; i < 26; ++i) cars_.push_back({Hash(i, 51) * (u_end_ + 12), 4.2 + 1.6 * Hash(i, 52), i & 1});
    bin_lo_.resize(kW), bin_hi_.resize(kW), col_a_.resize(kW), col_b_.resize(kW);
    for (int x = 0; x < kW; ++x) {
      bin_lo_[x] = std::max(0, (int)std::floor((Uof(x) - kU0) / kBin));
      bin_hi_[x] = std::min(nb_ - 1, std::max(bin_lo_[x], (int)std::floor((Uof(x + 1) - kU0) / kBin)));
    }
  }
  void MoveCars(double t) {
    std::fill(lane_a_.begin(), lane_a_.end(), 0.0f);
    std::fill(lane_b_.begin(), lane_b_.end(), 0.0f);
    const double span = u_end_ + 12;
    for (const Car &c : cars_) {
      const double p = std::fmod(std::fmod(c.p0 + (c.dir ? -c.v : c.v) * t, span) + span, span);
      std::vector<float> &into = c.dir ? lane_b_ : lane_a_;
      const int head = (int)std::floor(p / kBin);
      for (int i = 0; i < 26; ++i) {
        const int b = c.dir ? head + i : head - i;
        if (b < 0 || b >= nb_) continue;
        const float e = (float)(std::exp(-i / 7.0) * (i < 2 ? 1.3 : 0.85));
        if (e > into[b]) into[b] = e;
      }
    }
    for (int x = 0; x < kW; ++x) {
      float a = 0, b = 0;
      for (int i = bin_lo_[x]; i <= bin_hi_[x]; ++i) a = std::max(a, lane_a_[i]), b = std::max(b, lane_b_[i]);
      col_a_[x] = a, col_b_[x] = b;
    }
  }

  std::vector<uint8_t> mat_;
  std::vector<float> sR_, sG_, sB_;  // the still picture, lamp light included
  std::vector<uint8_t> lane_;
  std::vector<float> sky_glow_;
  std::vector<float> lamp_i_, lamp_w_, flick_i_, flick_w_;  // lamp light and white-hot cores (flick_: the failing lamp)
  std::vector<float> refl_r_, refl_g_, refl_b_, refl_fl_;  // what the water reflects
  std::vector<float> cover_, clit_, clear_;
  std::vector<float> u_tab_, col_u_;
  std::vector<int> bld_at_;
  double u_end_ = 0;
  std::vector<Lamp> lamps_;
  std::vector<Building> blds_;
  std::vector<Room> rooms_;
  std::vector<Beacon> beacons_;
  std::vector<Car> cars_;
  int nb_ = 0;
  std::vector<float> lane_a_, lane_b_, col_a_, col_b_;
  std::vector<int> bin_lo_, bin_hi_;
};

}  // namespace scene
