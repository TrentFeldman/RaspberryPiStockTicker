// cards.h - the full-screen extras that take turns with the usual screens.
//
// Which card is up comes from the wall clock and display.txt's
// "cards CYCLE SPAN name ..." line (rules: fetcher/src/cards.py):
//
//     a card is on screen when   epoch % CYCLE >= CYCLE - SPAN
//     which card                 names[(epoch // CYCLE) % names]
//
// The cards, each drawn from its own display.txt line(s):
//
//   departures  countdowns (fetcher/src/countdowns.py), split-flap style
//   book        each holding's gain or loss today, as bars
//   chart       one symbol's day so far (the fetcher picks which)
//   vol         VIX on a dial; SPY's IV rank, IV30, HV30 either side
//   earnings    today's reporters and how far each has moved
//   curve       the Treasury yield curve, with the day before's dimmed
//   weather     a pixel icon, the temperature, today's high and low
//   heatmap     the 11 sector ETFs and the S&P as coloured tiles
//   movers      the 4 biggest gainers and losers
//   week        earnings and ex-dividend dates, Mon-Fri
//   futures     front-month S&P, Nasdaq, oil, gold
//   daylight    the sun's path today: sunrise, sunset, day length
//   forecast    3 days: icon, high/low, rain chance
//   life, orbit         (ambient.h)
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "ambient.h"
#include "clock.h"
#include "colors.h"
#include "display_file.h"
#include "fonts.h"
#include "format.h"
#include "led.h"
#include "widgets.h"

// The card on screen at epoch t, or "" (none listed, or not a card's time).
inline std::string CardAt(const Display &d, long long t) {
  if (d.cards.empty()) return "";
  if (t % d.card_cycle < d.card_cycle - d.card_span) return "";
  return d.cards[(t / d.card_cycle) % (long long)d.cards.size()];
}

// --- small helpers ------------------------------------------------------------

inline int Centered(Canvas *c, const Font &font, int cx, int base, const Color &col, const std::string &s) {
  const int w = TextWidth(font, s);
  DrawText(c, font, cx - w / 2, base, col, s.c_str());
  return w;
}

inline int RightText(Canvas *c, const Font &font, int right, int base, const Color &col, const std::string &s) {
  const int w = TextWidth(font, s);
  DrawText(c, font, right - w, base, col, s.c_str());
  return w;
}

// Label text at the top-left (and optional text top-right) in the tiny font.
inline void CardHeader(Canvas *c, const Fonts &f, const std::string &left, const std::string &right = "",
                       const Color &right_col = kFlat) {
  const int base = 1 + f.tiny->baseline();
  DrawText(c, *f.tiny, 2, base, kLabel, left.c_str());
  if (!right.empty()) RightText(c, *f.tiny, 126, base, right_col, right);
}

inline void Disc(Canvas *c, int cx, int cy, double r, const Color &col) {
  for (int y = (int)(cy - r - 1); y <= cy + r + 1; ++y)
    for (int x = (int)(cx - r - 1); x <= cx + r + 1; ++x)
      if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) c->SetPixel(x, y, col.r, col.g, col.b);
}

// "+$0.72" / "-$46.63" (cents when the biggest amount around is under $100), else "+$612".
inline std::string Dollars(double v, double biggest) {
  return (v < 0 ? "-$" : "+$") + WithCommas(std::fabs(v), biggest < 100 ? 2 : 0);
}

// strftime into a string, without the padding spaces of %e and %l ("DEC 6", "3:18").
inline std::string TimeText(const char *fmt, time_t t) {
  struct tm tm;
  localtime_r(&t, &tm);
  char buf[48];
  strftime(buf, sizeof(buf), fmt, &tm);
  std::string out;
  for (const char *p = buf; *p; ++p)
    if (!(*p == ' ' && (p[1] == ' ' || out.empty()))) out += *p;
  return out;
}

inline std::string Upper(std::string s) {
  for (char &ch : s) ch = toupper((unsigned char)ch);
  return s;
}

// --- weather icons (a 26 x 22 box) -------------------------------------------------

inline void Cloud(Canvas *c, int x, int y, const Color &col, const Color &shade) {
  Disc(c, x + 7, y + 7, 4.5, shade);  // back puff
  Disc(c, x + 13, y + 9, 5.0, col);
  Disc(c, x + 7, y + 11, 3.6, col);
  Disc(c, x + 19, y + 11, 3.6, col);
  FillRect(c, x + 7, y + 11, x + 19, y + 14, col);
}

inline void Sun(Canvas *c, int cx, int cy, double r) {
  const Color core(255, 200, 0), ray(255, 150, 0);
  for (int k = 0; k < 8; ++k) {
    const double a = k * kPi / 4;
    for (double d = r + 2; d <= r + 4; d += 1)
      c->SetPixel(cx + (int)std::lround(std::cos(a) * d), cy + (int)std::lround(std::sin(a) * d), ray.r, ray.g, ray.b);
  }
  Disc(c, cx, cy, r, core);
}

inline void Crescent(Canvas *c, int cx, int cy, double r) {
  for (int y = (int)(cy - r); y <= cy + r; ++y)
    for (int x = (int)(cx - r); x <= cx + r; ++x) {
      const double a = (x - cx) * (x - cx) + (y - cy) * (y - cy);
      const double b = (x - cx - r * 0.55) * (x - cx - r * 0.55) + (y - cy + r * 0.3) * (y - cy + r * 0.3);
      if (a <= r * r && b > r * r * 0.7) c->SetPixel(x, y, kMoonLit.r, kMoonLit.g, kMoonLit.b);
    }
}

// sun partly cloud fog rain snow storm; at night the sun is a crescent moon.
inline void WeatherIcon(Canvas *c, int x, int y, const std::string &kind, bool night) {
  const Color white(210, 215, 230), grey(120, 125, 140);
  if (kind == "sun") {
    if (night) Crescent(c, x + 12, y + 11, 7);
    else Sun(c, x + 12, y + 11, 5);
    return;
  }
  if (kind == "partly") {
    if (night) Crescent(c, x + 9, y + 7, 6);
    else Sun(c, x + 9, y + 7, 4);
    Cloud(c, x + 2, y + 6, white, grey);
    return;
  }
  if (kind == "fog") {
    for (int k = 0; k < 4; ++k) DrawLine(c, x + 3 + (k % 2) * 3, y + 6 + k * 4, x + 22 - (k % 2) * 3, y + 6 + k * 4, grey);
    return;
  }
  Cloud(c, x + 1, y + 1, kind == "storm" ? grey : white, grey);
  if (kind == "rain")
    for (int k = 0; k < 4; ++k) DrawLine(c, x + 7 + k * 4, y + 17, x + 6 + k * 4, y + 19, WeatherColor("rain"));
  if (kind == "snow")
    for (int k = 0; k < 3; ++k) {  // three little plus-shaped flakes
      const int fx = x + 8 + k * 5, fy = y + 18 + (k % 2) * 2;
      for (int d = -1; d <= 1; ++d) c->SetPixel(fx + d, fy, 230, 240, 255), c->SetPixel(fx, fy + d, 230, 240, 255);
    }
  if (kind == "storm") {
    const Color bolt(255, 210, 0);
    DrawLine(c, x + 14, y + 15, x + 11, y + 19, bolt);
    DrawLine(c, x + 11, y + 19, x + 15, y + 19, bolt);
    DrawLine(c, x + 15, y + 19, x + 12, y + 23, bolt);
  }
}

inline bool IsNight(const Display &d, time_t now) {
  return d.sunrise > 0 && (now < d.sunrise || now >= d.sunset);
}

// --- departures -------------------------------------------------------------------

inline const Color kFlapInk(255, 170, 20), kFlapTile(26, 24, 20);

// Passes on only the pixels in rows [y0, y1): draws half a flap.
class RowClip : public Canvas {
 public:
  RowClip(Canvas *target, int y0, int y1) : t_(target), y0_(y0), y1_(y1) {}
  int width() const override { return t_->width(); }
  int height() const override { return t_->height(); }
  void SetPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b) override {
    if (y >= y0_ && y < y1_) t_->SetPixel(x, y, r, g, b);
  }
  void Clear() override {}
  void Fill(uint8_t, uint8_t, uint8_t) override {}

 private:
  Canvas *t_;
  int y0_, y1_;
};

// A split-flap board, like a station's: each tile has a drum of characters
// and only ever flips forward, one character at a time, until it shows its
// target. A new board starts blank and fills in; when a text changes (the
// countdown every minute, a departure leaving), just those tiles flip on.
class FlapBoard {
 public:
  static constexpr const char *kDrum = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:?";
  static constexpr double kFlipSec = 0.06;  // per character: a full turn of the drum is ~2.3 s

  // Once per frame, before Text(). `age` 0 (sliding in, or the first frame)
  // clears the board: the flipping starts once it's in place.
  void Begin(double secs, double age) {
    if (age == 0) tiles_.clear();
    now_ = secs;
  }

  // `s` on tiles from (x, top), one per character, 6 px apart.
  void Text(Canvas *c, const Font &font, int x, int top, const std::string &s) {
    const int cw = 6, h = font.height(), n = (int)strlen(kDrum);
    for (size_t i = 0; i < s.size(); ++i) {
      const int tx = x + (int)i * cw;
      FillRect(c, tx, top, tx + cw - 2, top + h - 1, kFlapTile);
      DrawLine(c, tx, top + h / 2, tx + cw - 2, top + h / 2, Color(0, 0, 0));  // the split, behind the glyph
      const char *at = s[i] ? strchr(kDrum, s[i]) : nullptr;
      if (!at) {  // not on the drum: just print it
        Glyph(c, font, tx, top, s[i]);
        continue;
      }
      Tile &t = tiles_[{tx, top}];
      const int target = (int)(at - kDrum);
      if (t.target != target) {  // (a new tile has target -1: it starts blank)
        t.from = t.target < 0 ? 0 : Shown(t, n);
        t.target = target;
        t.start = now_ + (Hash(tx * 131 + top) % 100) / 400.0;  // up to 0.25 s apart: not all in step
      }
      const double run = std::max(0.0, (now_ - t.start) / kFlipSec);
      const int shown = Shown(t, n);
      if (shown != t.target && run - (int)run > 0.6) {  // a flap falling: the next character's top, this one's bottom
        RowClip upper(c, top, top + h / 2), lower(c, top + h / 2, top + h);
        Glyph(&upper, font, tx, top, kDrum[(shown + 1) % n]);
        Glyph(&lower, font, tx, top, kDrum[shown]);
      } else {
        Glyph(c, font, tx, top, kDrum[shown]);
      }
    }
  }

 private:
  struct Tile {
    int from = 0, target = -1;  // drum positions
    double start = 0;           // secs when it began flipping from `from`
  };
  int Shown(const Tile &t, int n) const {
    const int steps = (int)std::max(0.0, (now_ - t.start) / kFlipSec);
    return (t.from + std::min(steps, (t.target - t.from + n) % n)) % n;
  }
  static void Glyph(Canvas *c, const Font &font, int x, int top, char ch) {
    const char s[2] = {ch, 0};
    DrawText(c, font, x, top + font.baseline(), kFlapInk, s);
  }
  std::map<std::pair<int, int>, Tile> tiles_;  // by position on the panel
  double now_ = 0;
};

// "42M", "1H05", "17H", "2D", "11Y".
inline std::string DepartIn(long long s) {
  if (s >= 1000LL * 86400) return std::to_string(s / (365LL * 86400)) + "Y";
  if (s < 3600) return std::to_string(std::max(1LL, s / 60)) + "M";
  if (s < 10 * 3600) return Format("%.0fH", (double)(s / 3600)) + Format("%02.0f", (double)(s % 3600 / 60));
  if (s < 24 * 3600) return std::to_string(s / 3600) + "H";
  return std::to_string(s / 86400) + "D";
}

// "9:00P" within a day, else the date: "DEC 18"; a year or more away: "2038".
inline std::string DepartAt(long long t, time_t now) {
  if (t - now >= 365LL * 86400) return TimeText("%Y", t);
  if (t - now >= 24 * 3600) return Upper(TimeText("%b %e", t));
  std::string at = TimeText("%I:%M", t);
  if (at[0] == '0') at.erase(0, 1);
  return at + TimeText("%p", t)[0];
}

// DOOMSDAY's time left: lurches towards zero by random amounts every 3 s, and
// always starts over, days away again, before it gets there.
inline long long DoomIn(double secs) {
  const long beat = (long)(secs / 3), run = beat / 6;
  long long left = 3600 + Hash((uint32_t)run * 2 + 1) % (9 * 86400);
  for (long i = run * 6; i < beat; ++i) left = left * (25 + Hash((uint32_t)i * 2) % 50) / 100;
  return std::max(60LL, left);
}

// The jokes (epoch 0 in display.txt): their AT and time left, made up here.
//   DOOMSDAY  "??:??", lurching towards zero (DoomIn)
//   MARGIN    a margin call, "SOON": 4M, 3M, 2M, 1M... and back to 4M
//   RETIRE    a year further away every time it comes round (`seen`)
inline std::pair<std::string, long long> Joke(const std::string &name, double secs, int seen, time_t now) {
  if (name == "MARGIN") return {"SOON", (4 - (long)(secs / 4) % 4) * 60LL};
  if (name == "RETIRE") {
    const long long left = (29LL + std::min(seen, 970)) * 365 * 86400;  // at most "999Y"
    return {TimeText("%Y", now + left), left};
  }
  return {"??:??", DoomIn(secs)};
}

// `s` in exactly `slots` characters (spaces show as blank tiles): centred,
// any odd space on the right; or right-aligned.
inline std::string Slots(const std::string &s, size_t slots, bool right) {
  const std::string t = s.substr(0, slots);
  const size_t pad = slots - t.size();
  return right ? std::string(pad, ' ') + t : std::string(pad / 2, ' ') + t + std::string(pad - pad / 2, ' ');
}

// Which countdowns the three rows show. Three load in; then every quarter of
// the card's time the next one in the list flips in, top row first and on
// down, so one showing goes through six, and the next showing carries on
// down the list from there (all of it, in turn).
class DepartureRows {
 public:
  using List = std::vector<std::pair<std::string, long long>>;

  // Once per frame. `age` 0: the card is (re)appearing, so load three.
  void Step(const List &list, double secs, double age, double every) {
    const size_t n = list.size();
    if (age == 0) {
      if (!loading_)
        for (std::string &r : row_) n ? Put(&r, list) : r.clear();
      loading_ = true, turn_ = 0, last_ = secs;  // the swaps count from when it's in place
      return;
    }
    loading_ = false;
    if (n > 3 && secs - last_ >= every) {
      Put(&row_[turn_], list);
      turn_ = (turn_ + 1) % 3, last_ = secs;
    }
  }
  const std::string &Row(int i) const { return row_[i]; }
  int Seen(const std::string &name) const {  // how many times it has come round
    const auto it = seen_.find(name);
    return it == seen_.end() ? 0 : it->second;
  }

 private:
  void Put(std::string *row, const List &list) {
    *row = list[next_++ % list.size()].first;
    ++seen_[*row];
  }

  std::map<std::string, int> seen_;
  std::string row_[3];
  size_t next_ = 0;  // the next one to show (index into the list)
  int turn_ = 0;     // the row that swaps next
  double last_ = 0;  // secs of the last load or swap
  bool loading_ = false;
};

// The board's columns: where each starts, how many tiles, right-aligned?
struct FlapColumn {
  int x;
  size_t slots;
  bool right;
};
inline constexpr FlapColumn kDepartName{2, 9, false}, kDepartAt{60, 6, true}, kDepartIn{103, 4, true};

inline void DrawDepartures(Canvas *c, const Fonts &f, const Display &d, double secs, double age, FlapBoard *board,
                           DepartureRows *rows) {
  const time_t now = EffNow(d);
  DepartureRows::List list;  // still to come (epoch 0: a joke, always)
  for (const auto &dep : d.departures)
    if (dep.second == 0 || dep.second > now) list.push_back(dep);
  board->Begin(secs, age);
  rows->Step(list, secs, age, std::max(1, d.card_span) / 4.0);
  const int hb = 1 + f.tiny->baseline();
  Centered(c, *f.tiny, kDepartName.x + 27, hb, kLabel, "NEXT");
  RightText(c, *f.tiny, kDepartAt.x + 6 * kDepartAt.slots - 2, hb, kLabel, "AT");
  RightText(c, *f.tiny, 126, hb, kLabel, "IN");
  for (int r = 0; r < 3; ++r) {
    std::string name = rows->Row(r), at, in;
    for (const auto &dep : list) {
      if (dep.first != name) continue;
      long long left = dep.second - now;
      if (dep.second) {
        at = DepartAt(dep.second, now);
      } else {
        auto [joke_at, joke_left] = Joke(name, secs, rows->Seen(name), now);
        at = joke_at, left = joke_left;
      }
      in = DepartIn(left);
    }
    if (at.empty()) name.clear();  // gone (it was earlier than now): an empty row till its turn
    const int top = 10 + r * 14;
    const std::pair<FlapColumn, std::string> cells[] = {{kDepartName, name}, {kDepartAt, at}, {kDepartIn, in}};
    for (const auto &[col, text] : cells) board->Text(c, *f.small, col.x, top, Slots(text, col.slots, col.right));
  }
  Centered(c, *f.tiny, 64, 56 + f.tiny->baseline(), kFlat,
           Upper(TimeText("%a %b %e", now)) + "  " + TimeText("%l:%M %p", now));
}

// --- book: each holding's P&L today ---------------------------------------------------

inline void DrawBook(Canvas *c, const Fonts &f, const Display &d) {
  CardHeader(c, f, "TODAY'S BOOK", Dollars(d.book_total, std::fabs(d.book_total)), ChangeColor(d.book_total));
  std::vector<Named> rows = d.book;
  if (rows.size() > 6) rows.erase(rows.begin() + 3, rows.end() - 3);  // the 3 best and the 3 worst
  double most = 0.01;
  for (const Named &r : rows) most = std::max(most, std::fabs(r.value));
  const int zero = 60;
  for (int y = 11; y < 61; y += 2) c->SetPixel(zero, y, 45, 45, 45);
  for (size_t i = 0; i < rows.size(); ++i) {
    const int top = 11 + i * 8, base = top + f.tiny->baseline();
    const double v = rows[i].value;
    DrawText(c, *f.tiny, 2, base, kWhite, rows[i].name.c_str());
    const int len = (int)std::lround(std::fabs(v) / most * 26);
    const Color col = Scale(ChangeColor(v), 0.75);
    if (len && v > 0) FillRect(c, zero + 1, top + 1, zero + len, top + 5, col);
    if (len && v < 0) FillRect(c, zero - len, top + 1, zero - 1, top + 5, col);
    RightText(c, *f.tiny, 126, base, ChangeColor(v), Dollars(v, most));
  }
}

// --- chart: one symbol's day ------------------------------------------------------------

inline void DrawChart(Canvas *c, const Fonts &f, const Display &d) {
  const std::vector<double> &pts = d.chart;
  double last = NAN, lo = d.chart_prev, hi = d.chart_prev;
  for (double p : pts)
    if (!std::isnan(p)) lo = std::min(lo, p), hi = std::max(hi, p), last = p;
  if (std::isnan(last) || d.chart_prev <= 0) return;
  if (hi - lo < 1e-9) hi = lo + 1;
  const double pct = (last - d.chart_prev) / d.chart_prev * 100;

  const Font &m = *f.mid;
  const int b = 1 + m.baseline();
  const int name_w = DrawText(c, m, 2, b, kWhite, d.chart_name.c_str());
  const int price_w = RightText(c, m, 126, b, kWhite, "$" + FormatPrice(last));
  const std::string p = Format("%+.2f%%", pct);
  if (2 + name_w + 4 + TextWidth(*f.small, p) + 4 <= 126 - price_w)
    DrawText(c, *f.small, 2 + name_w + 4, b, ChangeColor(pct), p.c_str());

  const int x0 = 2, top = 17, h = 38;
  auto Y = [&](double v) { return top + h - 1 - (int)std::lround((v - lo) / (hi - lo) * (h - 1)); };
  const int by = Y(d.chart_prev);
  for (int x = x0; x < 126; x += 3) c->SetPixel(x, by, 60, 60, 60);  // yesterday's close, dotted
  int py = -1, lx = -1;
  for (size_t i = 0; i < pts.size(); ++i) {
    if (std::isnan(pts[i])) { py = -1; continue; }
    const int x = x0 + i, y = Y(pts[i]);
    const Color &col = pts[i] >= d.chart_prev ? kUp : kDown;
    const Color dim = Scale(col, 0.2);
    for (int fy = std::min(y, by) + 1; fy < std::max(y, by); ++fy) c->SetPixel(x, fy, dim.r, dim.g, dim.b);
    if (py >= 0) DrawLine(c, x - 1, py, x, y, col);
    else c->SetPixel(x, y, col.r, col.g, col.b);
    py = y, lx = x;
  }
  if (lx >= 0 && lx < 124 && py >= 0) Disc(c, lx, py, 1.2, kWhite);  // now (during the session)
  if (lx < 100) {  // room on the right for the day's range
    RightText(c, *f.micro, 126, top + f.micro->baseline(), kLabel, Compact(hi));
    RightText(c, *f.micro, 126, top + h - 6 + f.micro->baseline(), kLabel, Compact(lo));
  }
  const int ab = 58 + f.micro->baseline();
  DrawText(c, *f.micro, 2, ab, kLabel, ClockText(d.chart_open).c_str());
  Centered(c, *f.micro, 64, ab, kLabel, ClockText((d.chart_open + d.chart_close) / 2));
  RightText(c, *f.micro, 126, ab, kLabel, ClockText(d.chart_close));
}

// --- vol dial ---------------------------------------------------------------------------------

inline void DrawVol(Canvas *c, const Fonts &f, const Display &d) {
  if (d.vol.size() < 5) return;
  const double vix = d.vol[0];
  const int cx = 64, cy = 40;
  Color band[5];  // the dial: 10 (left) to 40 (right), cool to hot, a colour per 5 points
  const char *names[] = {"cool", "mild", "warm", "hot", "scorch"};
  for (int i = 0; i < 5; ++i) band[i] = Scale(WeatherColor(names[i]), 0.75);
  for (double a = 0; a <= kPi; a += 0.003) {
    const double v = 10 + 30 * (1 - a / kPi);
    const Color &col = band[std::min(4, std::max(0, (int)((v - 10) / 5)))];
    for (int r = 26; r <= 28; ++r)
      c->SetPixel(cx + (int)std::lround(std::cos(a) * r), cy - (int)std::lround(std::sin(a) * r), col.r, col.g, col.b);
  }
  const double a = kPi * (1 - (std::max(10.0, std::min(40.0, vix)) - 10) / 30);
  DrawLine(c, cx, cy, cx + (int)std::lround(std::cos(a) * 23), cy - (int)std::lround(std::sin(a) * 23), kWhite);
  Disc(c, cx, cy, 2, kWhite);
  Centered(c, *f.tiny, 64, 1 + f.tiny->baseline(), kLabel, "VIX");
  Centered(c, *f.big, 64, 45 + f.big->baseline(), kWhite, Format("%.2f", vix));
  const int lb = f.tiny->baseline(), vb = f.num->baseline();
  DrawText(c, *f.tiny, 2, 12 + lb, kLabel, "SPY IVR");
  DrawText(c, *f.num, 2, 21 + vb, kWhite, Format("%.0f", d.vol[2]).c_str());
  DrawText(c, *f.tiny, 2, 34 + lb, kLabel, "IV30");
  DrawText(c, *f.num, 2, 43 + vb, kWhite, Format("%.1f", d.vol[3]).c_str());
  RightText(c, *f.tiny, 126, 12 + lb, kLabel, "HV30");
  RightText(c, *f.num, 126, 21 + vb, kWhite, Format("%.1f", d.vol[4]));
  RightText(c, *f.tiny, 126, 34 + lb, kLabel, "IV-HV");
  RightText(c, *f.num, 126, 43 + vb, kFlat, Format("%+.1f", d.vol[3] - d.vol[4]));
  DrawText(c, *f.tiny, 2, 56 + lb, kLabel, "VIX CHG");
  RightText(c, *f.tiny, 126, 56 + lb, ChangeColor(-d.vol[1]), Format("%+.2f%%", d.vol[1]));  // VIX up = red
}

// --- earnings today ---------------------------------------------------------------------------

inline void DrawEarnings(Canvas *c, const Fonts &f, const Display &d) {
  CardHeader(c, f, "EARNINGS", Upper(TimeText("%a %b %e", EffNow(d))));
  for (size_t i = 0; i < d.earnings.size() && i < 5; ++i) {
    const auto &e = d.earnings[i];
    if (e.size() < 3) continue;
    const int base = 11 + i * 9 + f.tiny->baseline();
    DrawText(c, *f.tiny, 2, base, kWhite, e[0].c_str());
    DrawText(c, *f.tiny, 32, base, kLabel, e[1] == "BTO" ? "BEFORE OPEN" : "AFTER CLOSE");
    double pct;
    if (ParseNumber(e[2], &pct))
      RightText(c, *f.tiny, 126, base, std::fabs(pct) >= 5 ? kGold : ChangeColor(pct), Format("%+.2f%%", pct));
    else
      RightText(c, *f.tiny, 126, base, kLabel, "--");
  }
  Centered(c, *f.micro, 64, 58 + f.micro->baseline(), kLabel, "MOVE VS LAST CLOSE");
}

// --- yield curve ------------------------------------------------------------------------------

inline void DrawCurve(Canvas *c, const Fonts &f, const Display &d) {
  if (d.curve.size() < 22) return;
  const double *y = &d.curve[0], *prev = &d.curve[11];
  const int hb = 1 + f.num->baseline();
  int x = 2 + DrawText(c, *f.num, 2, hb, kLabel, "2Y");
  DrawText(c, *f.num, x + 3, hb, kWhite, Format("%.2f", y[4]).c_str());
  x = 46 + DrawText(c, *f.num, 46, hb, kLabel, "10Y");
  DrawText(c, *f.num, x + 3, hb, kWhite, Format("%.2f", y[8]).c_str());
  const double spread = (y[8] - y[4]) * 100;  // basis points; negative = inverted
  RightText(c, *f.num, 126, hb, spread >= 0 ? kUp : kDown, Format("%+.0fbp", spread));
  double lo = y[0], hi = y[0];
  for (int i = 0; i < 22; ++i) lo = std::min(lo, d.curve[i]), hi = std::max(hi, d.curve[i]);
  lo -= 0.05, hi += 0.05;
  auto P = [&](int i, double v) { return std::make_pair(8 + 11 * i, 50 - (int)std::lround((v - lo) / (hi - lo) * 36)); };
  for (int pass = 0; pass < 2; ++pass)
    for (int i = 0; i < 10; ++i) {
      const double *s = pass == 0 ? prev : y;
      const auto [ax, ay] = P(i, s[i]);
      const auto [bx, by] = P(i + 1, s[i + 1]);
      DrawLine(c, ax, ay, bx, by, pass == 0 ? Color(55, 55, 60) : Color(170, 175, 190));
    }
  for (int i = 0; i < 11; ++i) {
    const auto [px, py] = P(i, y[i]);
    FillRect(c, px - 1, py - 1, px + 1, py + 1, kWhite);
  }
  const char *labels[] = {"1M", "6M", "2Y", "5Y", "10Y", "30Y"};
  for (int k = 0; k < 6; ++k)
    Centered(c, *f.micro, std::min(122, 8 + 22 * k), 56 + f.micro->baseline(), kLabel, labels[k]);
}

// --- weather card, forecast, daylight -----------------------------------------------------------

inline void DrawWeather(Canvas *c, const Fonts &f, const Display &d) {
  const time_t now = EffNow(d);
  WeatherIcon(c, 3, 4, d.wx_now.icon, IsNight(d, now));
  const std::string t = std::to_string(d.wx_temp);
  const int tx = 36, tb = 2 + f.big->baseline();
  const int tw = DrawText(c, *f.big, tx, tb, WeatherColor(d.wx_temp_band), t.c_str());
  const int ring_top = tb - f.big->baseline() + 2;
  for (int k = 0; k < 4; ++k) {  // a small degree ring
    const int dx[] = {1, 2, 1, 0}, dy[] = {0, 1, 2, 1};
    c->SetPixel(tx + tw + 1 + dx[k], ring_top + dy[k], 200, 200, 200);
  }
  DrawText(c, *f.small, tx + tw + 6, tb, kFlat, d.wx_unit.c_str());
  // The description: one line in the small font if it fits, else two in the tiny one.
  int y = 22;
  if (TextWidth(*f.small, d.wx_desc) <= 126 - tx) {
    DrawText(c, *f.small, tx, y + f.small->baseline(), kWhite, d.wx_desc.c_str());
    y += f.small->height() + 2;
  } else {
    std::string line, rest = d.wx_desc;
    for (int n = 0; n < 2 && !rest.empty(); ++n) {
      size_t cut = rest.size();
      while (TextWidth(*f.tiny, rest.substr(0, cut)) > 126 - tx) cut = rest.rfind(' ', cut - 1);
      if (cut == std::string::npos || cut == 0) cut = (126 - tx) / 5;
      DrawText(c, *f.tiny, tx, y + f.tiny->baseline(), kWhite, rest.substr(0, cut).c_str());
      rest = cut < rest.size() ? rest.substr(cut + 1) : "";
      y += 8;
    }
    y += 2;
  }
  const int hb = std::max(y, 38) + f.small->baseline();
  int x = tx + DrawText(c, *f.small, tx, hb, kLabel, "H ");
  x += DrawText(c, *f.small, x, hb, WeatherColor(d.wx_now.hi_band), std::to_string(d.wx_now.hi).c_str());
  x += DrawText(c, *f.small, x, hb, kLabel, "  L ");
  x += DrawText(c, *f.small, x, hb, WeatherColor(d.wx_now.lo_band), std::to_string(d.wx_now.lo).c_str());
  if (d.wx_now.rain >= 20) RightText(c, *f.small, 126, hb, WeatherColor("rain"), std::to_string(d.wx_now.rain) + "%");
  const int sb = 56 + f.tiny->baseline();
  if (d.sunset > now && now >= d.sunrise) {
    x = 2 + DrawText(c, *f.tiny, 2, sb, kLabel, "SUNSET ");
    DrawText(c, *f.tiny, x, sb, WeatherColor("sunset"), ClockText(d.sunset).c_str());
  } else if (now < d.sunrise) {
    x = 2 + DrawText(c, *f.tiny, 2, sb, kLabel, "SUNRISE ");
    DrawText(c, *f.tiny, x, sb, WeatherColor("sunrise"), ClockText(d.sunrise).c_str());
  }
}

inline void DrawForecast(Canvas *c, const Fonts &f, const Display &d) {
  if (d.wx_days.empty()) return;
  const int n = std::min<int>(3, d.wx_days.size()), cw = 128 / n;
  for (int i = 0; i < n; ++i) {
    const WeatherDay &w = d.wx_days[i];
    const int x0 = i * cw, cx = x0 + cw / 2;
    if (i) DrawLine(c, x0 - 1, 2, x0 - 1, 61, kDim);
    Centered(c, *f.tiny, cx, 1 + f.tiny->baseline(), i == 0 ? kWhite : kFlat, i == 0 ? "TODAY" : Upper(w.label));
    WeatherIcon(c, cx - 13, 11, w.icon, false);
    const Font &s = *f.small;
    const std::string hi = std::to_string(w.hi), lo = std::to_string(w.lo);
    const int width = TextWidth(s, hi) + TextWidth(s, "/") + TextWidth(s, lo), base = 37 + s.baseline();
    int x = cx - width / 2;
    x += DrawText(c, s, x, base, WeatherColor(w.hi_band), hi.c_str());
    x += DrawText(c, s, x, base, kLabel, "/");
    DrawText(c, s, x, base, WeatherColor(w.lo_band), lo.c_str());
    if (w.rain >= 20) Centered(c, *f.tiny, cx, 53 + f.tiny->baseline(), WeatherColor("rain"), std::to_string(w.rain) + "%");
  }
}

// Days until the next solstice (taken as 21 June and 21 December).
inline int DaysToSolstice(time_t now) {
  struct tm today;
  localtime_r(&now, &today);
  today.tm_hour = 12, today.tm_min = today.tm_sec = 0, today.tm_isdst = -1;
  const time_t noon = mktime(&today);
  for (int y = today.tm_year; y <= today.tm_year + 1; ++y)
    for (int mon : {5, 11}) {
      struct tm s = {};
      s.tm_year = y, s.tm_mon = mon, s.tm_mday = 21, s.tm_hour = 12, s.tm_isdst = -1;
      const long days = std::lround((mktime(&s) - noon) / 86400.0);
      if (days >= 0) return (int)days;
    }
  return -1;
}

inline void DrawDaylight(Canvas *c, const Fonts &f, const Display &d) {
  if (d.sunset <= d.sunrise) return;
  const time_t now = EffNow(d);
  const double t = std::max(0.0, std::min(1.0, (double)(now - d.sunrise) / (d.sunset - d.sunrise)));
  const int x0 = 12, x1 = 115, hz = 41, peak = 30;
  auto P = [&](double k) { return std::make_pair(x0 + k * (x1 - x0), hz - peak * std::sin(kPi * k)); };
  for (int x = 2; x < 126; ++x) c->SetPixel(x, hz, 45, 45, 45);  // horizon
  for (int k = 0; k <= 400; ++k) {  // the sun's path: travelled part bright, the rest dotted
    const double s = k / 400.0;
    const auto [px, py] = P(s);
    const int ix = (int)std::lround(px), iy = (int)std::lround(py);
    if (s <= t) c->SetPixel(ix, iy, 150, 105, 0);
    else if (ix % 3 == 0) c->SetPixel(ix, iy, 70, 50, 0);
  }
  const auto [sx, sy] = P(t);
  Disc(c, (int)std::lround(sx), (int)std::lround(sy), 4.6, Color(90, 55, 0));  // glow
  Disc(c, (int)std::lround(sx), (int)std::lround(sy), 3.2, Color(255, 200, 0));
  const Font &s = *f.small;
  const int base = hz + 3 + s.baseline();
  DrawText(c, s, 2, base, WeatherColor("sunrise"), ClockText(d.sunrise).c_str());
  RightText(c, s, 126, base, WeatherColor("sunset"), ClockText(d.sunset));
  const long long len = d.sunset - d.sunrise;
  Centered(c, s, 64, base, kWhite, std::to_string(len / 3600) + "h " + std::to_string(len % 3600 / 60) + "m");
  const int days = DaysToSolstice(now);
  const std::string sol = days == 0 ? "SOLSTICE TODAY" : days == 1 ? "SOLSTICE TOMORROW"
                                                                  : "SOLSTICE IN " + std::to_string(days) + " DAYS";
  if (days >= 0) Centered(c, *f.tiny, 64, 56 + f.tiny->baseline(), kLabel, sol);
}

// --- heatmap, movers, futures ---------------------------------------------------------------------

inline void DrawHeatmap(Canvas *c, const Fonts &f, const Display &d) {
  const int cols = 4, tw = 32, th = 21;
  for (size_t i = 0; i < d.tiles.size() && i < 12; ++i) {
    const int x0 = (i % cols) * tw, y0 = (i / cols) * th + 1;
    const double pct = d.tiles[i].value;
    const double k = std::min(1.0, std::fabs(pct) / 2.0);  // 2% = full colour
    const Color bg = IsFlat(pct) ? Color(25, 25, 25) : Scale(pct > 0 ? kUp : kDown, 0.12 + 0.38 * k);
    FillRect(c, x0, y0, x0 + tw - 2, y0 + th - 2, bg);
    Centered(c, *f.tiny, x0 + (tw - 1) / 2, y0 + 1 + f.tiny->baseline(), Color(200, 200, 200), d.tiles[i].name);
    Centered(c, *f.num, x0 + (tw - 1) / 2, y0 + 9 + f.num->baseline(), kWhite, Format("%+.1f", pct));
  }
}

inline void DrawMovers(Canvas *c, const Fonts &f, const Display &d) {
  const Font &s = *f.small;
  DrawText(c, *f.tiny, 2, 1 + f.tiny->baseline(), kLabel, "TOP GAINERS");
  DrawText(c, *f.tiny, 66, 1 + f.tiny->baseline(), kLabel, "TOP LOSERS");
  DrawLine(c, 63, 2, 63, 61, kDim);
  for (int col = 0; col < 2; ++col) {
    const auto &list = col == 0 ? d.gainers : d.losers;
    for (size_t i = 0; i < list.size() && i < 4; ++i) {
      const int x0 = col * 64 + 2, base = 10 + i * 13 + s.baseline();
      DrawText(c, s, x0, base, std::fabs(list[i].value) >= 5 ? kGold : kWhite, list[i].name.c_str());
      RightText(c, s, x0 + 59, base, ChangeColor(list[i].value), Format("%+.1f", list[i].value));
    }
  }
}

inline void DrawFutures(Canvas *c, const Fonts &f, const Display &d) {
  const Font &s = *f.small;
  CardHeader(c, f, "FUTURES", "VS SETTLE");
  for (size_t i = 0; i < d.futures.size() && i < 4; ++i) {
    const auto &r = d.futures[i];
    double price, pct;
    if (r.size() < 3 || !ParseNumber(r[1], &price) || !ParseNumber(r[2], &pct)) continue;
    const int base = 11 + i * 13 + s.baseline();
    DrawText(c, s, 2, base, kFlat, r[0].c_str());
    RightText(c, s, 76, base, kWhite, WithCommas(price, price >= 1000 ? 0 : 2));
    const std::string ch = Format("%+.2f%%", pct);
    DrawChange(c, s, 126 - ChangeWidth(s, pct, ch), base, pct, ch);
  }
}

// --- the week ahead ---------------------------------------------------------------------------------

inline void DrawWeek(Canvas *c, const Fonts &f, const Display &d) {
  struct tm mon = {};
  if (sscanf(d.week_monday.c_str(), "%d-%d-%d", &mon.tm_year, &mon.tm_mon, &mon.tm_mday) != 3) return;
  mon.tm_year -= 1900, mon.tm_mon -= 1, mon.tm_hour = 12;
  const time_t monday = mktime(&mon), now = EffNow(d);
  const int today = (int)std::floor((now - (monday - 12 * 3600)) / 86400.0);  // 0 = Monday; <0 next week
  const Color am(255, 200, 0), pm(110, 160, 255);
  CardHeader(c, f, today < 0 ? "NEXT WEEK" : "THIS WEEK",
             Upper(TimeText("%b %e", monday)) + "-" + TimeText("%e", monday + 4 * 86400 + 3600));
  const char *names[] = {"MON", "TUE", "WED", "THU", "FRI"};
  const int cw = 25;
  for (int i = 0; i < 5; ++i) {
    const int cx = 2 + i * cw + cw / 2;
    if (i) for (int y = 12; y < 50; y += 2) c->SetPixel(2 + i * cw, y, 30, 30, 30);
    Centered(c, *f.small, cx, 11 + f.small->baseline(), i == today ? kWhite : i < today ? kLabel : kFlat, names[i]);
    const std::vector<std::string> empty;
    const auto &day = i < (int)d.week.size() ? d.week[i] : empty;
    if (day.empty()) Centered(c, *f.tiny, cx, 26 + f.tiny->baseline(), kLabel, "-");
    for (size_t k = 0; k < day.size() && k < 3; ++k) {
      const size_t colon = day[k].rfind(':');
      if (colon == std::string::npos) continue;
      const char kind = day[k][colon + 1];
      const std::string text = (kind == '$' ? "$" : "") + day[k].substr(0, colon);
      const Font &font = TextWidth(*f.tiny, text) <= cw - 1 ? *f.tiny : *f.micro;
      Centered(c, font, cx, 26 + k * 9 + font.baseline(), kind == 'a' ? am : kind == 'p' ? pm : kUp, text);
    }
  }
  const int lb = 56 + f.tiny->baseline();
  int x = 2 + DrawText(c, *f.tiny, 2, lb, kLabel, "EARNINGS") + 5;
  x += DrawText(c, *f.tiny, x, lb, am, "AM") + 4;
  DrawText(c, *f.tiny, x, lb, pm, "PM");
  RightText(c, *f.tiny, 126, lb, kUp, "$EX-DIV");
}

// --- dispatch ---------------------------------------------------------------------------------------

// State the animated cards keep between frames.
struct CardState {
  Life life;
  FlapBoard flaps;  // the departures board...
  DepartureRows departures;  // ...and what its rows show
};

// Draw card `name`. `age`: seconds it has been on screen (the departure
// board's flaps spin at first); `frame` advances the ambient cards.
inline void DrawCard(Canvas *c, const Fonts &f, const Display &d, const std::string &name, double secs,
                     double age, long frame, CardState *st) {
  if (name == "departures") DrawDepartures(c, f, d, secs, age, &st->flaps, &st->departures);
  else if (name == "book") DrawBook(c, f, d);
  else if (name == "chart") DrawChart(c, f, d);
  else if (name == "vol") DrawVol(c, f, d);
  else if (name == "earnings") DrawEarnings(c, f, d);
  else if (name == "curve") DrawCurve(c, f, d);
  else if (name == "weather") DrawWeather(c, f, d);
  else if (name == "forecast") DrawForecast(c, f, d);
  else if (name == "daylight") DrawDaylight(c, f, d);
  else if (name == "heatmap") DrawHeatmap(c, f, d);
  else if (name == "movers") DrawMovers(c, f, d);
  else if (name == "futures") DrawFutures(c, f, d);
  else if (name == "week") DrawWeek(c, f, d);
  else if (name == "life") st->life.Draw(c, frame);
  else if (name == "orbit") DrawOrbit(c, d, secs);
}
