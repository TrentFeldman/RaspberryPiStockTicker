"""The extra screens' tastytrade data (the ticker draws them as "cards").

    Board      every stock/ETF's change today -> sector tiles and top movers
    Book       the account's positions -> each holding's gain or loss today
    Vol        VIX, plus SPY's IV rank and 30-day implied/historical volatility
    Calendar   earnings dates (before the open / after the close) and
               ex-dividend dates, for "earnings today" and "the week ahead"
    Futures    front-month S&P, Nasdaq, oil and gold futures
    Charts     a price a minute through the regular session, for chart cards

Each class has refresh() (one source in app.py, on its own timer), keeps
its last good data with the time it arrived (`at`, so cards.py can drop
stale data) and formats its display.txt lines (format: display_file.py).
Everything here is read-only.
"""

from __future__ import annotations

import time
from datetime import date, datetime, timedelta

from .config import Config
from .quotes import Quote, display_name
from .sessions import Session, parse_time
from .stocks import StockData
from .tastytrade import SYMBOLS_PER_REQUEST, TastyClient
from .util import num, unique
from .web import ApiError

# Sector tiles: panel label -> SPDR sector ETF (plus SPY for the whole market).
SECTORS = (("TECH", "XLK"), ("COMM", "XLC"), ("DISC", "XLY"), ("FIN", "XLF"), ("HLTH", "XLV"),
           ("INDU", "XLI"), ("STPL", "XLP"), ("ENRG", "XLE"), ("MATL", "XLB"), ("RE", "XLRE"),
           ("UTIL", "XLU"), ("S&P", "SPY"))
FUTURES = (("S&P", "ES"), ("NDQ", "NQ"), ("OIL", "CL"), ("GOLD", "GC"))  # panel label, product code
CHART_INDEXES = ("SPY", "QQQ", "IWM", "DIA")  # always charted; holdings are added after them
CHART_MAX = 12      # symbols charted at most (one request a minute)
CHART_COLUMNS = 124  # the chart is one LED column per point


class Board:
    """Today's change for every configured stock and ETF (a few requests,
    every few minutes): the sector tiles and the top movers."""

    def __init__(self, cfg: Config, stocks: StockData):
        self.cfg, self.stocks = cfg, stocks
        self.tiles: list[tuple[str, float]] = []   # (label, change %)
        self.gainers: list[Quote] = []             # biggest first
        self.losers: list[Quote] = []              # biggest drop first
        self.pct: dict[str, float] = {}            # panel name -> change % (earnings moves)
        self.at = 0.0

    def refresh(self) -> None:
        got = self.stocks.fetch_quotes([s for s in self.cfg.equities if self.stocks.usable(s)])
        if not got:
            raise ApiError(200, "no_quotes", "board: no usable prices")
        self.pct = {q.name: q.pct for q in got.values()}
        self.tiles = [(label, got[sym].pct) for label, sym in SECTORS if sym in got]
        # Movers: stocks only (leveraged ETFs would always win).
        ranked = sorted((got[s] for s in self.cfg.stocks if s in got), key=lambda q: q.pct)
        self.gainers = [q for q in reversed(ranked[-4:]) if q.pct > 0]
        self.losers = [q for q in ranked[:4] if q.pct < 0]
        self.at = time.time()

    def tile_lines(self) -> list[str]:
        return ["tiles " + " ".join(f"{label}:{pct:.2f}" for label, pct in self.tiles)]

    def mover_lines(self) -> list[str]:
        return [f"{key} " + " ".join(f"{q.name}:{q.pct:.2f}" for q in qs)
                for key, qs in (("gainers", self.gainers), ("losers", self.losers)) if qs]


class Book:
    """Each holding's gain or loss today, from /accounts/{acct}/positions.

    Today's P&L = (mark price - reference) x quantity x multiplier, negated
    for shorts. The reference is the previous close, or the average open price
    for a position opened today. Option legs count under their underlying.
    """

    def __init__(self, cfg: Config, client: TastyClient):
        self.cfg, self.client = cfg, client
        self.rows: list[tuple[str, float]] = []  # (panel name, P&L $), best first
        self.total = 0.0
        self.held: list[str] = []                # tastytrade symbols of equity holdings (for charts)
        self.at = 0.0

    def refresh(self) -> None:
        items = self.client.get(f"/accounts/{self.client.account()}/positions",
                                [("include-marks", "true")])["data"]["items"]
        self.rows, self.total = book_rows(items, datetime.now(self.cfg.tz).date(), self.cfg)
        self.held = [p["symbol"] for p in items if p.get("instrument-type") == "Equity"]
        self.at = time.time()

    def lines(self) -> list[str]:
        return [f"book {self.total:.2f} " + " ".join(f"{n}:{v:.2f}" for n, v in self.rows)]


def book_rows(items: list[dict], today: date, cfg: Config) -> tuple[list[tuple[str, float]], float]:
    """(rows best first, total) from position items (see Book)."""
    pnl: dict[str, float] = {}
    for p in items:
        qty, mark = num(p.get("quantity")), num(p.get("mark-price"))  # "mark" is the position's value
        ref = num(p.get("close-price"))
        created = p.get("created-at")
        if created and parse_time(created).astimezone(cfg.tz).date() == today:
            ref = num(p.get("average-open-price")) or ref  # bought today: gain since buying
        if not qty or mark is None or not ref:
            continue
        sign = -1 if p.get("quantity-direction") == "Short" else 1
        name = display_name(p.get("underlying-symbol") or p.get("symbol", "?"))
        pnl[name] = pnl.get(name, 0.0) + (mark - ref) * qty * (num(p.get("multiplier")) or 1) * sign
    rows = sorted(pnl.items(), key=lambda kv: -kv[1])
    return rows, sum(pnl.values())


class Vol:
    """VIX and SPY's volatility numbers."""

    def __init__(self, client: TastyClient):
        self.client = client
        self.value: tuple[float, float, float, float, float] | None = None  # vix, vix %, ivr, iv30, hv30
        self.at = 0.0

    def refresh(self) -> None:
        items = self.client.get("/market-data/by-type", [("index[]", "VIX")])["data"]["items"]
        vix = next((i for i in items if i.get("symbol") == "VIX"), {})
        price, prev = num(vix.get("last")) or num(vix.get("mark")), num(vix.get("prev-close"))
        m = self.client.get("/market-metrics", [("symbols", "SPY")])["data"]["items"]
        m = m[0] if m else {}
        ivr, iv, hv = (num(m.get(k)) for k in ("implied-volatility-index-rank", "implied-volatility-30-day",
                                              "historical-volatility-30-day"))
        if not price or None in (ivr, iv, hv):
            raise ApiError(200, "bad_vol", "VIX or SPY volatility missing")
        self.value = (price, (price - prev) / prev * 100 if prev else 0.0, ivr * 100, iv, hv)
        self.at = time.time()

    def lines(self) -> list[str]:
        return ["vol " + " ".join(f"{v:.2f}" for v in self.value)]


class Calendar:
    """Earnings and ex-dividend dates for the configured stocks (daily).

    tastytrade lists each stock's NEXT report, which moves on to next
    quarter's once a report is out, so reports already seen are kept by
    date: "earnings today" can still show this morning's reporters at noon.
    """

    def __init__(self, cfg: Config, client: TastyClient):
        self.cfg, self.client = cfg, client
        self.reports: dict[date, dict[str, str]] = {}  # day -> {panel name: "BTO" | "AMC"}
        self.exdiv: dict[str, date] = {}               # panel name -> next ex-dividend date
        self.cap: dict[str, float] = {}                # panel name -> market cap (for ordering)
        self.at = 0.0

    def refresh(self, held: list[str]) -> None:
        """`held`: the account's holdings (tastytrade symbols), checked too
        for their ex-dividend dates."""
        items = []
        stocks = unique(held + self.cfg.stocks)
        for i in range(0, len(stocks), SYMBOLS_PER_REQUEST):
            items += self.client.get("/market-metrics", [("symbols", ",".join(stocks[i:i + SYMBOLS_PER_REQUEST]))])[
                "data"]["items"]
        today = datetime.now(self.cfg.tz).date()
        # ponytail: kept in memory only; after a restart, reports already out are forgotten.
        reports = {d: v for d, v in self.reports.items() if today - timedelta(days=7) <= d < today}
        for m in items:
            name = display_name(m.get("symbol", ""))
            e = m.get("earnings") or {}
            when = e.get("time-of-day")
            try:
                if e.get("expected-report-date") and when in ("BTO", "AMC"):
                    d = date.fromisoformat(e["expected-report-date"])
                    if d >= today:
                        reports.setdefault(d, {})[name] = when
                if m.get("dividend-ex-date"):
                    self.exdiv[name] = date.fromisoformat(m["dividend-ex-date"])
            except ValueError:
                continue
            self.cap[name] = num(m.get("market-cap")) or 0.0
        self.reports, self.at = reports, time.time()

    def ranked(self, names, held: set[str]) -> list[str]:
        """Holdings first, then the biggest companies."""
        return sorted(names, key=lambda n: (n not in held, -self.cap.get(n, 0.0), n))

    def reporters(self, today: date, after_close: bool) -> list[tuple[str, str]]:
        """(name, "BTO"/"AMC") worth watching now. Before and during the
        session: this morning's and the last trading day's after-close
        reporters (they move at today's open). After the close: today's."""
        out = [(n, w) for n, w in self.reports.get(today, {}).items() if after_close or w == "BTO"]
        if not after_close:
            before = [d for d in self.reports if d < today]
            if before:
                last = max(before)
                out += [(n, w) for n, w in self.reports[last].items() if w == "AMC" and (today - last).days <= 4]
        return out

    def earnings_lines(self, today: date, after_close: bool, held: set[str], pct: dict[str, float]) -> list[str]:
        """ "earnings NAME:BTO:1.25 NAME:AMC:na ..." (the 5 most interesting), or []."""
        when = dict(self.reporters(today, after_close))
        names = self.ranked(when, held)[:5]
        if not names:
            return []
        fmt = lambda n: f"{pct[n]:.2f}" if n in pct else "na"
        return ["earnings " + " ".join(f"{n}:{when[n]}:{fmt(n)}" for n in names)]

    def week_lines(self, today: date, held: set[str]) -> list[str]:
        """ "week 2026-12-07 ADBE:p,AVGO:p,COST:p - ..." for Mon-Fri: this week
        on weekdays, next week on weekends. Per day (or "-"), at most 3 entries:
        NAME:a reports before the open, NAME:p after the close, NAME:$ a holding
        goes ex-dividend (holdings first). [] if the whole week is empty."""
        monday = today - timedelta(days=today.weekday()) + timedelta(days=7 if today.weekday() >= 5 else 0)
        days = []
        for k in range(5):
            d = monday + timedelta(days=k)
            reps = self.reports.get(d, {})
            entries = [f"{n}:$" for n in sorted(held) if self.exdiv.get(n) == d]
            entries += [f"{n}:{'a' if reps[n] == 'BTO' else 'p'}" for n in self.ranked(reps, held)]
            days.append(",".join(entries[:3]) or "-")
        return [f"week {monday.isoformat()} " + " ".join(days)] if any(d != "-" for d in days) else []


class Futures:
    """Front-month futures quotes. The contract months are looked up once a day."""

    def __init__(self, client: TastyClient):
        self.client = client
        self.front: dict[str, str] = {}   # product code -> "/ESZ6"
        self.front_day: date | None = None
        self.rows: list[tuple[str, float, float]] = []  # (label, price, change %)
        self.at = 0.0

    def refresh(self) -> None:
        today = date.today()
        if self.front_day != today:
            for _, code in FUTURES:
                items = self.client.get("/instruments/futures", [("product-code[]", code)])["data"]["items"]
                sym = next((i["symbol"] for i in items if i.get("active-month")), None)
                if sym:
                    self.front[code] = sym
            self.front_day = today
        items = self.client.get("/market-data/by-type", [("future[]", s) for s in self.front.values()])["data"]["items"]
        by_sym = {i.get("symbol"): i for i in items}
        rows = []
        for label, code in FUTURES:
            i = by_sym.get(self.front.get(code), {})
            price, prev = num(i.get("last")) or num(i.get("mark")), num(i.get("prev-close"))
            if price:
                rows.append((label, price, (price - prev) / prev * 100 if prev else 0.0))
        if not rows:
            raise ApiError(200, "no_quotes", "no futures prices")
        self.rows, self.at = rows, time.time()

    def lines(self) -> list[str]:
        return ["futures " + " ".join(f"{label}:{p:.2f}:{pct:.2f}" for label, p, pct in self.rows)]


class Charts:
    """A price a minute for the charted symbols, through today's regular session.

    The chart keeps today's session after the close (the after-hours chart
    card shows the whole day) and starts over at the next open.
    """

    def __init__(self, stocks: StockData):
        self.stocks = stocks
        self.session: Session | None = None
        self.series: dict[str, list[tuple[float, float]]] = {}  # panel name -> [(epoch, price)]
        self.prev: dict[str, float] = {}                         # panel name -> previous close
        self.order: list[str] = []                               # panel names, charting order

    def refresh(self, session: Session, symbols: list[str]) -> None:
        if session != self.session:  # a new trading day: start over
            self.session, self.series, self.prev, self.order = session, {}, {}, []
        got = self.stocks.fetch_quotes(symbols[:CHART_MAX])
        now = time.time()
        for sym in symbols[:CHART_MAX]:
            q = got.get(sym)
            if q is None:
                continue
            self.series.setdefault(q.name, []).append((now, q.price))
            if q.stats.get("prev"):
                self.prev[q.name] = q.stats["prev"]
            if q.name not in self.order:
                self.order.append(q.name)

    def lines(self, now: float, period: float) -> list[str]:
        """One chart: each `period` seconds the chart card shows the next symbol."""
        if not self.session:
            return []
        charts = [line for name in self.order
                  if (line := chart_line(name, self.prev.get(name), self.session, self.series.get(name, [])))]
        return [charts[int(now // period) % len(charts)]] if charts else []


def chart_line(name: str, prev: float | None, s: Session, pts: list[tuple[float, float]]) -> str | None:
    """ "chart NAME PREV OPEN CLOSE p0 p1 ...": the session split into
    CHART_COLUMNS columns, each the last price at or before the column's time
    ("-" before the first sample), up to the latest sample."""
    if not prev or len(pts) < 2:
        return None
    t0, t1 = s.open.timestamp(), s.close.timestamp()
    cols, k = [], 0
    for c in range(CHART_COLUMNS):
        t = t0 + (t1 - t0) * c / (CHART_COLUMNS - 1)
        if t > pts[-1][0] + 60:  # the rest of the day hasn't happened yet
            break
        while k + 1 < len(pts) and pts[k + 1][0] <= t:
            k += 1
        # ponytail: samples live in memory; after a restart the chart starts at the restart.
        cols.append(f"{pts[k][1]:.2f}" if pts[k][0] <= t + 60 else "-")
    if sum(v != "-" for v in cols) < 2:
        return None
    return f"chart {name} {prev:.2f} {t0:.0f} {t1:.0f} " + " ".join(cols)
