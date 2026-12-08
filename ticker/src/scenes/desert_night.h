// scenes/desert_night.h - the milky way over a lone acacia on moonless dunes.
//
// Ported from ascii.rest's "desert night" (MIT, Copyright (c) 2026 bas3line).
// The galaxy's bright core sits low over the acacia and arches across the sky,
// split by its dust lane; a distant town warms the horizon and the dunes'
// faces. Stars twinkle, sand glints along the ridges, and now and then a
// meteor crosses. The dunes are raymarched once (constructor, ~1 s on a Pi 4);
// each frame only adds what moves.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "scene.h"

namespace scene {

class DesertNight : public Scene {
 public:
  static constexpr double kMeteorEvery = 7;  // seconds: one meteor somewhere in each slot this long

  DesertNight()
      : mat_(kW * kH, SKY), depth_(kW * kH), sR_(kW * kH), sG_(kW * kH), sB_(kW * kH), crest_(kW * kH),
        bark_(kW * kH), kR_(kW * kH), kG_(kW * kH), kB_(kW * kH), air_(kW * kH), band_(kW * kH), top_(kW, kH) {
    BuildDunes();
    BuildAcacia();
    // the town's lights, a few pinpricks along the far horizon
    for (int x = kTownX - 9; x <= kTownX + 9 && lamps_.size() < 5; ++x) {
      const int r = top_[x];
      if (r >= kH || depth_[r * kW + x] < 140 || Hash(x, 91) > 0.45) continue;
      bool close = false;
      for (const Lamp &l : lamps_) close |= std::abs(l.k % kW - x) < 2;
      if (close) continue;
      lamps_.push_back({r * kW + x, Hash(x, 92) * 6.28, 0.7 + Hash(x, 93) * 1.4});
    }
    BuildSky();
    BuildStars();
  }

  void Render(double t, float *rgb) override {
    const int N = kW * kH;
    std::vector<float> &F = frame_;
    F.resize(N * 3);
    for (int k = 0; k < N; ++k) F[k * 3] = kR_[k], F[k * 3 + 1] = kG_[k], F[k * 3 + 2] = kB_[k];
    // the airglow drifts slowly along the horizon
    for (int r = (int)std::floor(kHZ * 0.3); r < kHZ + 2; ++r)
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x;
        if (mat_[k] != SKY) continue;
        const double a = air_[k] * (0.86 + 0.28 * Noise((x - t * 0.3) * 0.03, r * 0.08));
        F[k * 3] += a * 0.3, F[k * 3 + 1] += a * 0.5, F[k * 3 + 2] += a * 1.2;
      }
    for (int k = 0; k < N; ++k) {
      if (mat_[k] == SAND) {
        F[k * 3] = sR_[k], F[k * 3 + 1] = sG_[k], F[k * 3 + 2] = sB_[k];
        const double c = crest_[k];
        if (c > 0) {
          // sand glinting along the brink of each slip face
          const double h = Hash(k, 5);
          const double g = c * std::pow(std::max(0.0, std::sin(t * (0.8 + 2.2 * h) + h * 40)), 8) * 0.5;
          F[k * 3] += g, F[k * 3 + 1] += g * 0.85, F[k * 3 + 2] += g * 0.7;
        }
      } else if (mat_[k] == TREE) {
        const double e = bark_[k];
        F[k * 3] = e * 0.42, F[k * 3 + 1] = e * 0.3, F[k * 3 + 2] = e * 0.2;
      }
    }
    for (const Star &s : stars_) {
      const double tw = s.bright > 0.35 ? 0.72 + 0.28 * std::sin(t * s.rate + s.phase)
                                        : 0.6 + 0.4 * std::sin(t * s.rate + s.phase);
      const double v = s.bright * tw;
      F[s.k * 3] += v * s.tint[0], F[s.k * 3 + 1] += v * s.tint[1], F[s.k * 3 + 2] += v * s.tint[2];
    }
    for (const Lamp &l : lamps_) {
      const double g = 0.42 + 0.14 * std::sin(t * l.rate + l.phase) * std::sin(t * l.rate * 2.3 + l.phase * 3);
      F[l.k * 3] = g, F[l.k * 3 + 1] = 0.85 * g, F[l.k * 3 + 2] = 0.66 * g;
    }
    // a meteor, if one is crossing
    const int n = (int)std::floor((t - 2.5) / kMeteorEvery) + 1;
    for (int i = std::max(0, n - 1); i <= n + 1; ++i) {
      const double start = i == 0 ? -0.35 : kMeteorEvery * (i - 1) + 2.5 + Hash(i, 71) * 2.5;
      const double x0 = i == 0 ? 199 : 30 + Hash(i, 72) * 140;
      const double y0 = i == 0 ? 4 : 4 + Hash(i, 73) * 18;
      // each one heads across the sky rather than straight off its nearer edge
      const double a = i == 0 ? 2.65 : (x0 > 100 ? 2.6 : 0.55) + (Hash(i, 75) - 0.5) * 0.4;
      const double dx = std::cos(a), dy = std::sin(a), speed = 52 + Hash(i, 76) * 30;
      const double age = t - start;
      if (age < 0 || age > 0.9) continue;
      const double fade_in = Smooth(0, 0.12, age), fade_out = Smooth(0.9, 0.6, age);
      const double hx = x0 + dx * speed * age, hy = y0 + dy * speed * age * 0.75;
      const double len = std::min(28.0, speed * age);
      for (int j = 0; j < len * 2; ++j) {
        const double f = j / (len * 2);
        const int px = (int)Round(hx - dx * f * len), py = (int)Round(hy - dy * f * len * 0.75);
        if (px < 0 || px >= kW || py < 0 || py >= kH) continue;
        const int k = py * kW + px;
        if (mat_[k] != SKY) continue;
        const double s = (1 - f) * fade_in * fade_out * 1.25;
        F[k * 3] = std::max<float>(F[k * 3], s * 0.9);
        F[k * 3 + 1] = std::max<float>(F[k * 3 + 1], s * 0.96);
        F[k * 3 + 2] = std::max<float>(F[k * 3 + 2], s);
      }
    }
    std::copy(F.begin(), F.end(), rgb);
  }

 private:
  static constexpr double kK = 0.62;  // the camera's field of view
  static constexpr int kHZ = 64;      // eye level, in rows
  static constexpr double kCam = 6, kHMax = 16;  // camera height; no dune is taller than kHMax
  static constexpr int kTownX = 30;
  static constexpr double kTownY = 66;            // the far glow, just under the horizon
  static constexpr double kCoreX = 152, kCoreY = 38;  // the galaxy's bright centre
  static constexpr double kArcX = 50, kArcY = 209.8, kArcR = 199.8;  // the milky way's arch: centre and radius
  static constexpr double kArcA = -1.035, kArcSweep = 0.8;  // its angle at the core, and the sweep to the west edge
  static constexpr int kAcacia = 150;
  enum : uint8_t { SKY, SAND, TREE };
  struct Lamp { int k; double phase, rate; };
  struct Star { int k; double bright; double tint[3]; double rate, phase; };

  // This scene's own noise layers: each octave is shifted a little sideways.
  static double DFbm(double x, double y, int octaves) {
    double s = 0, n = 0, amp = 0.5, f = 1;
    for (int i = 0; i < octaves; ++i) {
      s += amp * Noise(x * f + i * 31.7, y * f);
      n += amp;
      amp *= 0.5;
      f *= 2;
    }
    return s / n;
  }

  // Where a point sits across the dunes' wave: 0 at a trough, rising gently up
  // the windward side to the crest at 0.72, then dropping down the slip face.
  static double Phase(double x, double z) {
    const double p = x * 0.9 + z * 0.42 + 26 * DFbm(x * 0.014, z * 0.014, 3);
    const double q = p / 19;
    return q - std::floor(q);
  }

  // The tall dune the acacia stands on: a sharp crest that snakes toward us
  // from its summit, a gentle face on the town's side and a steep one on the other.
  static double CrestX(double z) {
    const double k = Clamp((z - 22) / 52);
    return -4 + 26 * k * k * (3 - 2 * k) + 5 * std::sin((z - 22) * 0.09);
  }
  static double Ridge(double x, double z) {
    if (z < 8) return 0;
    const double hc = z <= 74 ? 0.5 + 13 * std::pow(Clamp((z - 12) / 62), 1.25) : 13.5 * (1 - (z - 74) / 9);
    const double dx = x - CrestX(z);
    return hc - (dx < 0 ? -dx * 0.36 : dx * 0.8);
  }

  static double Dunes(double x, double z) {
    const double u = Phase(x, z);
    const double prof = u < 0.72 ? std::pow(u / 0.72, 1.5) : std::pow((1 - u) / 0.28, 0.75);
    const double rg = Ridge(x, z);
    // the field lies low around the big dune so its faces stay clean
    const double amp = (1 + 4.5 * DFbm(x * 0.008 + 5, z * 0.008, 2)) * (1 - 0.8 * Smooth(-3, 3, rg));
    return std::max(prof * amp, rg) + 0.3 * DFbm(x * 0.05, z * 0.05, 2);
  }

  // Distance along the view ray (u, v) to the sand, or 0 if it hits the sky.
  static double March(double u, double v) {
    double z = 3, prev = z;
    for (int i = 0; i < 300 && z < 600; ++i) {
      const double y = kCam + v * z;
      if (v > 0 && y > kHMax) return 0;
      const double gap = y - Dunes(u * z, z);
      if (gap < 0) {
        double a = prev, b = z;
        for (int j = 0; j < 7; ++j) {
          const double m = (a + b) / 2;
          if (kCam + v * m - Dunes(u * m, m) < 0) b = m;
          else a = m;
        }
        return b;
      }
      prev = z;
      z += std::max(0.25, gap * 0.5) + z * 0.004;
    }
    return 0;
  }

  void BuildDunes() {
    auto unit = [](double x, double y, double z) {
      const double n = std::sqrt(x * x + y * y + z * z);
      return std::vector<double>{x / n, y / n, z / n};
    };
    const std::vector<double> L = unit(-0.8, 0.32, 0.5);  // the town's light, low from ahead and to the left
    const std::vector<double> G = unit(0.6, 0.5, 0.4);    // the galaxy's cool fill, from up and to the right
    for (int r = 0; r < kH; ++r) {
      const double v = ((kHZ - (r + 0.5)) / 100) * kK;
      for (int x = 0; x < kW; ++x) {
        const double u = ((x + 0.5 - 100) / 100) * kK;
        const double z = March(u, v);
        if (z == 0) continue;
        const int k = r * kW + x;
        mat_[k] = SAND;
        depth_[k] = (float)z;
        if (r < top_[x]) top_[x] = r;
        const double px = u * z, py = kCam + v * z;
        const double e = 0.2;
        const double hx = (Dunes(px + e, z) - Dunes(px - e, z)) / (2 * e);
        const double hz = (Dunes(px, z + e) - Dunes(px, z - e)) / (2 * e);
        const double nl = std::sqrt(hx * hx + 1 + hz * hz);
        const double nx = -hx / nl, ny = 1 / nl, nz = -hz / nl;
        double lit = std::max(0.0, nx * L[0] + ny * L[1] + nz * L[2]);
        if (lit > 0) {
          // a soft shadow: how close the ray to the light passes over the sand
          double sh = 1;
          for (double s = 0.6; s < 90; s += 0.5 + s * 0.05) {
            const double qx = px + L[0] * s, qy = py + L[1] * s + 0.05, qz = z + L[2] * s;
            if (qy > kHMax) break;
            sh = std::min(sh, (qy - Dunes(qx, qz)) / (0.08 * s));
            if (sh <= 0) break;
          }
          lit *= Clamp(sh);
        }
        lit = std::min(1.0, std::pow(lit, 1.4) * 1.45);  // faces square to the light stand out
        // brightest along the crests, shading down each face into the trough
        const double ph = Phase(px, z);
        const bool on_ridge = Ridge(px, z) >= Dunes(px, z) - 0.35;
        const double dxc = px - CrestX(z);
        const double fall = on_ridge ? 0.5 + 0.5 * std::exp(-std::fabs(dxc) / 7) : 0.55 + 0.45 * Smooth(0.2, 0.72, ph);
        const double near = 0.72 + 0.28 * Smooth(5, 25, z);
        const double reach = (0.55 + 0.45 * std::exp(-std::fabs(x - kTownX) / 90.0)) * fall * near * Smooth(300, 120, z);
        // starlight from the galaxy's side, and wind ripples across every slope
        const double fill = 0.045 * std::max(0.0, nx * G[0] + ny * G[1] + nz * G[2]);
        const double ripple = (DFbm(px * 0.6 + z * 0.2, z * 0.6, 2) - 0.5) * 0.05;
        const double amb = (0.02 + 0.03 * ny + ripple) * near;
        double cr = amb * 0.7 + fill * 0.45 + lit * 1.0 * reach;
        double cg = amb * 0.62 + fill * 0.65 + lit * 0.63 * reach;
        double cb = amb * 1.35 + fill * 1.2 + lit * 0.53 * reach;
        // the big dune's shadowed brink catches a line of starlight
        if (on_ridge && z < 76 && dxc > 0) {
          const double cell_w = z * kK * 0.01;
          const double rim = Smooth(2.2 * cell_w, 0.6 * cell_w, dxc) * Smooth(10, 20, z);
          cr += 0.1 * rim, cg += 0.14 * rim, cb += 0.24 * rim;
        }
        // distance thins the light into the horizon's haze
        const double haze = Clamp(1 - std::exp(-z / 260)) * Mix(0.7, 0.92, Smooth(120, 300, z));
        const double hg = std::exp(-std::fabs(x - kTownX) / 40.0) * 0.18;
        sR_[k] = (float)Mix(cr, 0.07 + hg, haze);
        sG_[k] = (float)Mix(cg, 0.085 + hg * 0.6, haze);
        sB_[k] = (float)Mix(cb, 0.15 + hg * 0.3, haze);
        const double big = Ridge(px, z) > 0.5 && z < 76 ? Smooth(0.9, 0, std::fabs(dxc)) : 0;
        crest_[k] = (float)(std::max(Smooth(0.07, 0, std::fabs(ph - 0.72)) * Smooth(260, 30, z), big) *
                            (0.3 + 0.7 * Smooth(0, 0.2, lit)));
      }
    }
  }

  // The acacia on the crest under the galaxy's core: an umbrella canopy on limbs.
  void BuildAcacia() {
    const int base = top_[kAcacia];
    const int canopy_top = base - 16;
    const double span = 17;
    auto canopy = [&](int x, double px, double py) {
      const double q = (px - kAcacia) / span;
      if (std::fabs(q) > 1.08) return false;
      const double top_y = canopy_top + 0.4 + 2.6 * q * q + 1.3 * (Noise(px * 0.3, 7.1) - 0.5);
      const double bot_y = canopy_top + 3.8 + 1.4 * (1 - q * q) - 1.4 * Smooth(0.8, 1.08, std::fabs(q)) +
                           1.2 * (Noise(px * 0.45, 3.3) - 0.5) + (Hash(x, 51) < 0.2 ? 0.9 : 0);
      return py > top_y && py < bot_y;
    };
    // limbs: from the fork up and out to the canopy (from x, y, to x, y, width)
    const double fx = kAcacia + 0.3, fy = base - 5;
    const double limbs[7][5] = {
        {kAcacia, base + 1.0, fx, fy, 1.3},
        {fx, fy, kAcacia - 9.0, canopy_top + 3.0, 0.8},
        {fx, fy, kAcacia + 1.5, canopy_top + 2.0, 0.75},
        {fx, fy, kAcacia + 10.0, canopy_top + 3.2, 0.8},
        {fx, fy, kAcacia - 4.0, canopy_top + 2.6, 0.55},
        {kAcacia - 4.0, base - 9.0, kAcacia - 14.0, canopy_top + 3.5, 0.55},
        {kAcacia + 3.0, base - 8.0, kAcacia + 15.0, canopy_top + 3.6, 0.5},
    };
    for (int r = std::max(0, canopy_top - 3); r <= base + 1 && r < kH; ++r) {
      for (int x = kAcacia - 26; x <= kAcacia + 26; ++x) {
        if (x < 0 || x >= kW) continue;
        const double px = x + 0.5, py = r + 0.5;
        bool on = canopy(x, px, py);
        for (const auto &l : limbs) {
          const double lx = l[2] - l[0], ly = l[3] - l[1];
          const double t = Clamp(((px - l[0]) * lx + (py - l[1]) * ly) / (lx * lx + ly * ly));
          const double dx = px - (l[0] + lx * t), dy = py - (l[1] + ly * t);
          if (dx * dx + dy * dy < Sq(l[4] * (1 - 0.4 * t))) on = true;
        }
        if (on) mat_[r * kW + x] = TREE;
      }
    }
    // the canopy's upper edge, rimmed by the bulge behind it
    for (int r = 1; r < kH; ++r)
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x;
        if (mat_[k] != TREE || mat_[k - kW] != SKY) continue;
        const double dx = x + 0.5 - kCoreX, dy = (r - kCoreY) * 1.3;
        bark_[k] = (float)(0.25 + 0.75 * std::exp(-std::sqrt(dx * dx + dy * dy) / 18));
      }
  }

  // The sky: gradient, the town's glow, the airglow and the milky way.
  void BuildSky() {
    for (int r = 0; r < kH; ++r) {
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x;
        const double y = r + 0.5;
        const double v = Clamp(y / kHZ);
        double cr = 0.02 + 0.03 * v * v, cg = 0.035 + 0.045 * v * v, cb = 0.1 + 0.08 * v * v;
        // the town: an amber dome rising from below the horizon, its warmth
        // taking over from the navy rather than greying it
        const double tx = x + 0.5 - kTownX, ty = (y - kTownY) * 1.9;
        const double td = std::sqrt(tx * tx + ty * ty);
        const double glow = std::exp(-td / 16) * 0.4 + std::exp(-td / 60) * 0.22;
        const double cool = 1 - 0.85 * Clamp(std::exp(-td / 22) * 1.5);
        cr = cr * cool + glow;
        cg = cg * cool + glow * 0.5;
        cb = cb * cool + glow * 0.16;
        // airglow, a faint blue sheen low down, kept off the town; it peaks a
        // little above the horizon and varies along the skyline
        const double along = 0.72 + 0.5 * DFbm(x * 0.025 + 3, y * 0.04, 2);
        air_[k] = (float)(std::pow(Smooth(0.3, 0.94, v), 3) * (1 - 0.3 * Smooth(0.92, 1.02, v)) * 0.32 * cool * along);
        // the milky way, along an arc from the core up and over to the west
        const double ax = x + 0.5 - kArcX, ay = y - kArcY;
        const double d = std::sqrt(ax * ax + ay * ay) - kArcR;
        const double s_raw = (kArcA - std::atan2(ay, ax)) / kArcSweep;  // 0 at the core end
        const double s = Clamp(s_raw);
        const double end = s_raw < 0 ? std::exp(-Sq(s_raw / 0.05)) : 1;  // the band ends at the core
        const double lane_end = s_raw < 0 ? std::exp(-Sq(s_raw / 0.11)) : 1;
        const double w = 9 + 8 * std::pow(1 - s, 1.4);
        const double lane0 = (Noise(s * 9, 3.3) - 0.5) * w * 0.5 * Smooth(0, 0.25, s);
        double b = std::exp(-Sq(d / w));
        b *= 0.35 + 1.1 * Smooth(0.3, 0.75, DFbm(x * 0.09, y * 0.09, 4));
        b *= (0.55 + 0.55 * (1 - s)) * end;
        // the core's bulge
        const double cx = x + 0.5 - kCoreX, cy = (y - kCoreY) * 1.3;
        const double cd = std::sqrt(cx * cx + cy * cy);
        const double core = std::exp(-cd / 6) * 0.5 + std::exp(-cd / 22) * 0.25;
        b += core;
        // the dust lane, a crisp rift through the bulge, and its filaments
        const double near_core = std::exp(-cd / 16);
        const double lane = std::exp(-Sq((d - lane0) / (w * 0.12))) *
                            Mix((0.55 + 0.6 * DFbm(x * 0.12, y * 0.12, 3)) * (0.55 + 0.45 * (1 - s)), 1, near_core) * lane_end;
        const double fil = Smooth(0.58, 0.78, DFbm(x * 0.16 + 9, y * 0.16, 3)) * 0.6;
        b *= Clamp(1 - Mix(0.92, 0.97, near_core) * lane) * (1 - fil * std::exp(-Sq(d / (w * 1.3))));
        band_[k] = (float)(std::exp(-Sq(d / (w * 1.2))) * end + core);
        // warm toward the core, cool along the arm
        const double warm = Clamp(std::exp(-cd / 26) * 1.2 + (1 - s) * 0.25);
        kR_[k] = (float)(cr + b * Mix(0.62, 1.0, warm) * 0.75);
        kG_[k] = (float)(cg + b * Mix(0.68, 0.9, warm) * 0.75);
        kB_[k] = (float)(cb + b * Mix(0.95, 0.74, warm) * 0.75);
      }
    }
  }

  // Stars: thick in the band, a few bright ones everywhere.
  void BuildStars() {
    for (int r = 0; r < kHZ + 2; ++r)
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x;
        if (mat_[k] != SKY) continue;
        const double p = 0.015 + 0.12 * Clamp(band_[k]);
        if (Hash(x * 7 + 3, r * 13 + 1) > p) continue;
        const double m = std::pow(Hash(x * 5 + 1, r * 3 + 7), 12);
        const double bright = (0.2 + 0.95 * m) * Smooth(kHZ + 1, kHZ - 6, r + 0.5);
        const double c = Hash(x * 11, r * 17 + 5);
        Star s{k, bright, {1, 1, 1}, 1.5 + Hash(x, r * 9) * 4, Hash(r, x * 3) * 6.28};
        if (c < 0.2) s.tint[0] = 0.78, s.tint[1] = 0.86;  // blue-white
        else if (c >= 0.9) s.tint[1] = 0.82, s.tint[2] = 0.6;  // amber
        stars_.push_back(s);
      }
  }

  std::vector<uint8_t> mat_;
  std::vector<float> depth_;
  std::vector<float> sR_, sG_, sB_;  // the lit sand
  std::vector<float> crest_;         // how much each cell glints (dune crests)
  std::vector<float> bark_;          // warm light from the core on the canopy's top
  std::vector<float> kR_, kG_, kB_;  // the still sky
  std::vector<float> air_, band_;
  std::vector<int> top_;             // first sand row in each column
  std::vector<Lamp> lamps_;
  std::vector<Star> stars_;
  std::vector<float> frame_;         // this frame
};

}  // namespace scene
