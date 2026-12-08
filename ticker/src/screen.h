// screen.h - which screen to draw right now.
//
//   display.txt unreadable ............................ NO DATA + the reason
//   mode sleep ........................................ a night scene (night_sky.h)
//   no quotes and no account yet ...................... NO DATA + health / "fetcher starting?"
//   a card's time (cards.h CardAt) .................... that card, full screen
//   market hours (not an account mode) with quotes ... one stock, full screen (screen_stock.h)
//   otherwise (pre, after, overnight, weekend) ........ "home": account on top (screen_account.h),
//                                                        a divider, the scrolling strip (strip.h)
//
// When one stock, card or home screen follows another, the new one slides
// in from the right (0.7 s). The strip pauses while a card covers it.
#pragma once

#include <ctime>
#include <string>
#include <vector>

#include "cards.h"
#include "colors.h"
#include "display_file.h"
#include "fonts.h"
#include "health.h"
#include "led.h"
#include "night_sky.h"
#include "screen_account.h"
#include "screen_stock.h"
#include "strip.h"

// What the frame loop works out before drawing each frame.
struct FrameInfo {
  bool loaded = false;     // display.txt was read OK
  std::string load_error;  // why not, if it wasn't
  std::string health;      // "" or a problem to show (HealthText)
  size_t featured = 0;     // which quote's turn it is (FeaturedIndex)
  bool alt_phase = false;  // flips every 3 s: alternating texts
  double secs = 0;         // seconds since the ticker started: drives the animations
  long frame = 0;          // frame number (the ambient cards advance once per frame)
  long long epoch = 0;     // wall-clock time: which card is up (0 = time(nullptr))
};

// One screen choice: what PickScreen decided for this frame.
struct Pick {
  enum Kind { kNoData, kSleep, kStock, kCard, kHome } kind = kNoData;
  Quote quote;       // kStock: the stock (a copy: it can leave the display file while sliding out)
  std::string card;  // kCard: its name
  std::string mode;

  // Changes whenever something else should be on screen.
  std::string Key() const {
    return std::to_string(kind) + mode + (kind == kStock ? quote.sym + std::to_string(quote.turn) : card);
  }
  bool Slides() const { return kind == kStock || kind == kCard || kind == kHome; }
};

// A slide in progress (or the last pick, to notice the next change).
struct Slide {
  std::string key;
  Pick from, current;
  double start = -1;  // secs when the slide began (< 0: none)
  double since = 0;   // secs when `current` came on screen
  double from_since = 0;  // ...and when `from` did
  long frame = -10;   // the last frame drawn
};

// Things that move across frames and remember where they were.
struct Animation {
  StripScroller strip;
  NightScenes night;
  CardState cards;
  Slide slide;
};

inline constexpr double kSlideSec = 0.7;  // how long a new screen takes to slide in

// Draws onto `target` shifted right by dx. Pixels outside the screen being
// drawn, or pushed off the panel, are dropped.
class SlideCanvas : public Canvas {
 public:
  SlideCanvas(Canvas *target, int dx) : t_(target), dx_(dx) {}
  int width() const override { return t_->width(); }
  int height() const override { return t_->height(); }
  void SetPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b) override {
    if (x >= 0 && x < width() && x + dx_ >= 0 && x + dx_ < width()) t_->SetPixel(x + dx_, y, r, g, b);
  }
  void Clear() override {}
  void Fill(uint8_t, uint8_t, uint8_t) override {}

 private:
  Canvas *t_;
  int dx_;
};

inline Pick PickScreen(const Display &d, const FrameInfo &fr) {
  Pick p;
  p.mode = d.mode;
  if (!fr.loaded) return p;
  if (d.mode == "sleep") p.kind = Pick::kSleep;
  else if (d.quotes.empty() && !d.has_account) p.kind = Pick::kNoData;
  else if (!(p.card = CardAt(d, fr.epoch ? fr.epoch : time(nullptr))).empty()) p.kind = Pick::kCard;
  else if (!IsAccountMode(d.mode) && !d.quotes.empty()) p.kind = Pick::kStock, p.quote = d.quotes[fr.featured];
  else p.kind = Pick::kHome;
  return p;
}

// Draw one pick on an already cleared canvas. `age`: seconds it's been up.
inline void DrawPick(Canvas *c, const Fonts &f, const Layout &layout, const Display &d, const FrameInfo &fr,
                     Animation *anim, const Pick &p, double age) {
  switch (p.kind) {
    case Pick::kNoData:
      if (!fr.loaded) DrawNoData(c, f, fr.load_error);
      else DrawNoData(c, f, fr.health.empty() ? "no quotes yet (fetcher starting?)" : fr.health);
      break;
    case Pick::kSleep:
      DrawNightSky(c, d, fr.secs, fr.epoch ? fr.epoch : time(nullptr), &anim->night);
      break;
    case Pick::kStock:
      DrawStockFull(c, f, p.quote, fr.health, d, fr.secs);
      break;
    case Pick::kCard:
      DrawCard(c, f, d, p.card, fr.secs, age, fr.frame, &anim->cards);
      break;
    case Pick::kHome: {
      // Account on top (until the account value arrives: just any problem text).
      if (IsAccountMode(d.mode) && d.has_account)
        DrawAccount(c, f, d, fr.health, fr.alt_phase);
      else
        DrawText(c, *f.small, 2, 1 + f.small->baseline(), kAlert, fr.health.c_str());
      DrawLine(c, 0, layout.divider_y, c->width() - 1, layout.divider_y, kDim);
      std::vector<Quote> items = d.quotes;  // the strip: quotes, then the weather as plain text
      for (const std::string &w : d.weather) {
        Quote t{w, 0, 0, {}};
        t.text_only = true;
        items.push_back(t);
      }
      anim->strip.Draw(c, *f.strip, layout.strip_base, items);
      break;
    }
  }
}

// Draw one frame on an already cleared canvas.
inline void DrawScreen(Canvas *c, const Fonts &f, const Layout &layout, const Display &d, const FrameInfo &fr,
                       Animation *anim) {
  Slide &s = anim->slide;
  const Pick now = PickScreen(d, fr);
  const std::string key = now.Key();
  if (key != s.key) {
    const bool continuous = fr.frame - s.frame <= 2;  // drawn just before (not after a pause, or at start-up)
    s.start = continuous && now.Slides() && s.current.Slides() && now.mode == s.current.mode ? fr.secs : -1;
    s.from = s.current, s.current = now, s.key = key, s.from_since = s.since, s.since = fr.secs;
  }
  s.frame = fr.frame;
  const double t = s.start >= 0 ? (fr.secs - s.start) / kSlideSec : 1;
  if (t < 1) {
    const double eased = 1 - (1 - t) * (1 - t) * (1 - t);  // fast, then settling
    const int dx = (int)std::lround(c->width() * eased);
    SlideCanvas out(c, -dx), in(c, c->width() - dx);
    DrawPick(&out, f, layout, d, fr, anim, s.from, fr.secs - s.from_since);
    DrawPick(&in, f, layout, d, fr, anim, now, 0);
  } else {
    DrawPick(c, f, layout, d, fr, anim, now, fr.secs - s.since);
  }
  if (now.kind == Pick::kHome) anim->strip.Step();          // the strip moves only while it's visible
  if (!fr.loaded || (now.kind != Pick::kHome && !IsAccountMode(d.mode)))
    anim->strip.Reset();  // don't resume an old strip after market hours (a card only pauses it)
}
