// scenes/night_coast.h - a lighthouse on a wooded headland under moonlit clouds.
//
// Ported from ascii.rest's "night coast" (MIT, Copyright (c) 2026 bas3line).
// The beam turns every 8 seconds, the clouds drift, and the sea carries the
// moon's road and the lamp's reflection. The land and the clouds are worked
// out once (constructor); each frame shades the sky, sea and light.
#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

#include "scene.h"

namespace scene {

class NightCoast : public Scene {
 public:
  NightCoast() : mat_(kW * kH, AIR), shade_(kW * kH, 0), haze_(kW * kH), cover_(kCW * kHorizon), lit_(kCW * kHorizon) {
    BuildLand();
    for (int k = 0; k < kW * kH; ++k) haze_[k] = (float)Fbm((k % kW) * 0.05, (k / kW) * 0.08, 3);  // faint unevenness in the clear sky
    BuildClouds();
  }

  void Render(double t, float *rgb) override {
    const double beam = (t / 8) * kPi * 2 - 0.75;  // starts out over the sea
    const double cb = std::cos(beam), sb = std::sin(beam);
    const double flash = std::pow(std::max(0.0, sb), 14) * 2.2;  // pointed at us
    const double lamp_y = tower_top_ - 4;
    const double drift = t * 1.4;

    for (int r = 0; r < kH; ++r) {
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x;
        const double y = r + 0.5;
        const int m = mat_[k];
        double cr = 0, cg = 0, cbl = 0;
        const double dmx = x + 0.5 - kMoonX, dmy = y - kMoonY;
        const double dm = std::sqrt(dmx * dmx + dmy * dmy);

        if (y < kHorizon && m == AIR) {
          // sky: deep navy up top to a hazy horizon, brighter round the moon
          const double v = y / kHorizon;
          const double halo = std::exp(-dm / 24) * 0.35 + std::exp(-dm / 9) * 0.45;
          const double glow_h = std::pow(v, 3) * 0.24;  // the horizon's last light
          const double veil = 0.85 + 0.3 * haze_[k];
          cr = (0.04 + 0.1 * v * v + glow_h * 0.9) * veil + 0.3 * halo;
          cg = (0.07 + 0.13 * v * v + glow_h) * veil + 0.35 * halo;
          cbl = (0.17 + 0.2 * v * v + glow_h * 1.1) * veil + 0.42 * halo;
          const double sx = x + drift;
          const long ix = (long)std::floor(sx);
          const double fx = sx - ix;
          const long i0 = r * kCW + ix % kCW, i1 = r * kCW + (ix + 1) % kCW;
          // a break in the cloud round the moon
          const double c = (cover_[i0] + (cover_[i1] - cover_[i0]) * fx) * (0.15 + 0.85 * Smooth(7, 24, dm));
          const double l = lit_[i0] + (lit_[i1] - lit_[i0]) * fx;
          if (dm < 6) {
            // the moon, dimmed where cloud crosses it
            const double face = 0.86 + 0.14 * Fbm(x * 0.5, y * 0.5, 2);
            const double a = (1 - c * 0.8) * Smooth(6, 5, dm);
            cr = Mix(cr, 0.96 * face, a);
            cg = Mix(cg, 0.97 * face, a);
            cbl = Mix(cbl, 1.0 * face, a);
          } else if (c < 0.05 && Hash(x, r * 3 + 11) > 0.982) {
            const double tw = 0.6 + 0.4 * std::sin(t * (1.5 + Hash(x, r) * 3) + Hash(r, x) * 6.28);
            const double s = (0.5 + 0.5 * tw) * (1 - halo) * Smooth(kHorizon, 20, y);
            cr = std::max(cr, s * 0.92), cg = std::max(cg, s * 0.94), cbl = std::max(cbl, s);
          }
          if (c > 0.01) {
            // shadow slate, through moonlit grey, to a silver rim near the moon;
            // low cloud is lit from below by the horizon and stays hazy
            const double near = std::exp(-dm / 30);
            const double b = Clamp(l * (0.5 + 0.6 * near) + 0.25 * Smooth(30, kHorizon, y));
            const double kr = b < 0.5 ? Mix(0.1, 0.36, b * 2) : Mix(0.36, 0.95, (b - 0.5) * 2);
            const double kg = b < 0.5 ? Mix(0.13, 0.42, b * 2) : Mix(0.42, 0.96, (b - 0.5) * 2);
            const double kb = b < 0.5 ? Mix(0.25, 0.58, b * 2) : Mix(0.58, 1.0, (b - 0.5) * 2);
            const double a = std::min(1.0, c * 1.1);
            cr = Mix(cr, kr, a);
            cg = Mix(cg, kg, a);
            cbl = Mix(cbl, kb, a);
          }
        } else if (y >= kHorizon && (m == AIR || m == LAND) && !(m == LAND && y < kHorizon + 4)) {
          // sea: cold, darker toward us, waves stretched along the swell
          const double v = (y - kHorizon) / (kH - kHorizon);
          const double w = 0.6 * Noise(x * 0.07 + t * 0.12, y * 0.45 - t * 0.6) +
                           0.4 * Noise(x * 0.2 - t * 0.25, y * 0.9 - t * 1.1);
          const double swell = 0.45 + 0.95 * w;
          cr = (0.08 - 0.04 * v) * swell;
          cg = (0.13 - 0.06 * v) * swell;
          cbl = (0.28 - 0.12 * v) * swell;
          // the moon's road: wider toward us, broken into glints
          const double road_w = 3 + (y - kHorizon) * 0.55;
          const double road = std::exp(-Sq((x + 0.5 - kMoonX) / road_w));
          const double glint = Smooth(0.5, 0.8, w) * road;
          cr += 0.95 * glint + 0.07 * road;
          cg += 0.95 * glint + 0.09 * road;
          cbl += 0.95 * glint + 0.15 * road;
          // the lamp's reflection, warm, under the tower
          const double lw = 1.3 + (y - kHorizon) * 0.22;
          const double refl = std::exp(-Sq((x + 0.5 - kLampX) / lw)) * Smooth(0.45, 0.8, w) * (0.75 + 0.6 * flash);
          cr += refl;
          cg += 0.72 * refl;
          cbl += 0.32 * refl;
          // surf where the headland meets the water
          if (y < kHorizon + 8 && x < 90) {
            const double edge = Smooth(90, 74, x) * Smooth(kHorizon + 8, kHorizon + 3, y);
            const double foam = Smooth(0.5, 0.85, Noise(x * 0.45 - t * 0.6, y * 0.8 + t * 0.4)) * edge;
            cr += 0.65 * foam, cg += 0.7 * foam, cbl += 0.75 * foam;
          }
          const double haze = std::exp(-(y - kHorizon) / 2.5) * 0.16;
          cr += haze * 0.8, cg += haze * 0.9, cbl += haze;
        } else if (m == LAND) {
          const double s = shade_[k];
          cr = 0.05 + 0.14 * s, cg = 0.09 + 0.2 * s, cbl = 0.1 + 0.18 * s;
        } else if (m == TREE) {
          const double s = shade_[k];
          cr = 0.03 + 0.07 * s, cg = 0.07 + 0.14 * s, cbl = 0.07 + 0.1 * s;
        } else if (m == ISLE) {
          cr = 0.06, cg = 0.08, cbl = 0.15;
          if (x == 184 && r == 55) {
            // a buoy light out on the point, blinking
            const bool on = std::sin(t * 2.2) > 0.55;
            cr = on ? 1 : 0.35, cg = on ? 0.36 : 0.12, cbl = on ? 0.3 : 0.1;
          }
        } else if (m == TOWER || m == CAP) {
          const double s = shade_[k];
          cr = 0.4 + 0.58 * s, cg = 0.42 + 0.56 * s, cbl = 0.48 + 0.52 * s;
          if (m == CAP) cr *= 0.7, cg *= 0.66, cbl *= 0.68;
        } else if (m == LANTERN) {
          const double g = 0.85 + 0.15 * std::min(1.0, flash);
          cr = g, cg = 0.84 * g, cbl = 0.5 * g;
        } else if (m == WALL) {
          const double s = shade_[k];
          cr = 0.3 + 0.4 * s, cg = 0.32 + 0.4 * s, cbl = 0.38 + 0.4 * s;
        } else if (m == PANE) {
          const double g = 0.85 + 0.15 * std::sin(t * 3 + x);
          cr = g, cg = 0.72 * g, cbl = 0.32 * g;
        } else if (m == ROOF) {
          cr = 0.4, cg = 0.17, cbl = 0.14;
        }

        // The beam: a soft cone from the lamp to one side, shortened as it
        // turns toward or away from us, and a glow that flares when it faces us.
        const double bx = x + 0.5 - kLampX, by = y - lamp_y;
        if (m != TOWER && m != CAP && m != LANTERN) {
          if (bx * cb > 0) {
            const double along = std::fabs(bx) / (std::fabs(cb) * 115 + 1);
            if (along < 1) {
              const double spread = 1.4 + std::fabs(bx) * 0.11;
              const double b = std::pow(1 - along, 1.8) * std::exp(-Sq(by / spread)) * 0.85;
              cr += b, cg += b * 0.84, cbl += b * 0.5;
            }
          }
          const double dl = std::sqrt(bx * bx + by * by);
          const double glow = std::exp(-dl / (3.5 + 3 * flash)) * (0.5 + 0.6 * flash) + std::exp(-dl / 14) * 0.12;
          cr += glow, cg += glow * 0.82, cbl += glow * 0.5;
        }

        float *o = rgb + k * 3;
        o[0] = (float)cr, o[1] = (float)cg, o[2] = (float)cbl;
      }
    }
  }

 private:
  static constexpr int kHorizon = 60, kLampX = 30;
  static constexpr int kCW = 640;  // the cloud field's width: it wraps, so the clouds drift forever
  static constexpr double kMoonX = 150, kMoonY = 19;
  enum : uint8_t { AIR, LAND, TREE, TOWER, LANTERN, CAP, WALL, PANE, ROOF, ISLE };

  // Height of the headland's top edge at x.
  static double Top(double x) {
    return kHorizon - 15 * Smooth(86, 50, x) * (1 - 0.12 * Smooth(24, 0, x)) - 1.6 * Fbm(x * 0.15, 3.7, 3);
  }

  void BuildLand() {
    const double base = Top(kLampX);
    tower_top_ = base - 15;
    struct Tree { double x, h, w, base; };
    std::vector<Tree> trees;
    for (double x = 1; x < 76; x += 2.6 + Hash(x * 7, 1) * 2.6) {
      if (x > 22 && x < 49) continue;  // the clearing for the tower and the cottage
      const double tx = x + Hash(x, 2) * 1.2;
      trees.push_back({tx, (4 + Hash(x, 3) * 7) * Smooth(78, 56, x), 2 + Hash(x, 4) * 1.6, Top(tx)});
    }
    const double cottage = Top(41);
    for (int r = 0; r < kH; ++r) {
      for (int x = 0; x < kW; ++x) {
        const int k = r * kW + x;
        const double y = r + 0.5;
        const double t0 = Top(x);
        const double isle = kHorizon - 4.5 * std::max(0.0, 1 - Sq((x - 180) / 26.0)) - 1.4 * Fbm(x * 0.2, 9, 2);
        if (y >= t0 && y < kHorizon + 4 && x < 90) {
          mat_[k] = LAND;
          // rock and scrub, the brow of the slope catching the moon
          shade_[k] = (float)(0.2 + 0.45 * Fbm(x * 0.35, y * 0.35, 3) + 0.5 * Smooth(t0 + 3, t0, y) -
                              0.2 * Smooth(kHorizon - 4, kHorizon + 4, y));
        } else if (x > 148 && y >= isle && y < kHorizon) {
          mat_[k] = ISLE;
        }
        for (const Tree &tr : trees) {
          if (tr.h < 1) continue;
          const double dy = y - (tr.base - tr.h);
          if (dy >= 0 && y < tr.base + 2 && std::fabs(x + 0.5 - tr.x) <= (dy / tr.h) * tr.w + 0.4) {
            mat_[k] = TREE;
            shade_[k] = (float)(0.1 + 0.35 * Hash(x * 13 + r, 5) + (x + 0.5 > tr.x ? 0.35 : 0));
          }
        }
        // the tower: tapered, white, lit from the moon on its right
        const double dx = x + 0.5 - kLampX;
        if (y >= tower_top_ && y < base + 2) {
          const double hw = 3 - 1.1 * Smooth(base, tower_top_, y);
          if (std::fabs(dx) <= hw) {
            mat_[k] = TOWER;
            shade_[k] = (float)(0.45 + 0.5 * (dx / hw));
          }
        }
        if (y >= tower_top_ - 1 && y < tower_top_ + 1 && std::fabs(dx) <= 3.6) mat_[k] = CAP, shade_[k] = 0.55f;
        if (y >= tower_top_ - 7 && y < tower_top_ - 1 && std::fabs(dx) <= 2) mat_[k] = LANTERN;
        if (y >= tower_top_ - 10 && y < tower_top_ - 7 && std::fabs(dx) <= 2.8 - (tower_top_ - 7 - y) * 0.8)
          mat_[k] = CAP, shade_[k] = 0.4f;
        // the keeper's cottage, lit inside
        if (x >= 36 && x <= 47 && y >= cottage - 5 && y < cottage + 1) {
          mat_[k] = WALL;
          shade_[k] = (float)(0.3 + 0.4 * (x - 36) / 11);
          if ((x == 39 || x == 44) && y >= cottage - 4 && y < cottage - 1.5) mat_[k] = PANE;
        }
        if (y >= cottage - 10 && y < cottage - 5 && std::fabs(x + 0.5 - 42) <= 7.5 - (cottage - 5 - y) * 1.2)
          mat_[k] = ROOF;
      }
    }
  }

  // The clouds: heaps of noise that wrap, so they can drift forever.
  static double Density(double x, double y) {
    const double q = Fbm(x * 0.008, y * 0.02, 3, kCW * 0.008);
    const double d = Fbm(x * 0.018 + q * 2.4, y * 0.036 + q * 1.1, 5, kCW * 0.018);
    // heaped mid-sky, thinner overhead, wisps at the horizon
    return d + 0.05 * Smooth(8, 22, y) - 0.04 * Smooth(10, 0, y) - 0.16 * Smooth(36, kHorizon - 4, y);
  }

  void BuildClouds() {
    for (int r = 0; r < kHorizon; ++r) {
      for (int x = 0; x < kCW; ++x) {
        const double y = r + 0.5;
        const double d = Density(x, y);
        cover_[r * kCW + x] = (float)Smooth(0.52, 0.63, d);
        // Lit on the side facing the moon (up and right), shadowed underneath,
        // a little darker deep inside.
        const double toward = Density(x + 2.5, y - 3);
        lit_[r * kCW + x] = (float)Clamp(0.5 + (d - toward) * 11 - (d - 0.6) * 1.2);
      }
    }
  }

  std::vector<uint8_t> mat_;  // what each cell is (AIR, LAND, ...)
  std::vector<float> shade_;  // light on the land, trees and buildings
  std::vector<float> haze_;
  std::vector<float> cover_, lit_;  // cloud cover and cloud light, kCW x kHorizon
  double tower_top_ = 0;
};

}  // namespace scene
