"""Cards: full-screen extras that take turns with the usual screens.

    market hours   6 turns of 6 s: 4 stocks, then a card for 2 turns (12 s)
    other modes    the account + strip, then a card (config.toml [rotation]
                   home_sec, card_sec: 30 s and 15 s)
    sleep          no cards (night sky)

Each mode runs through its own list (CARDS), one card per cycle. A card
whose data is missing or stale is left out. display.txt carries the list
and the timing ("cards CYCLE SPAN name ..."), and each listed card's data;
both programs then work out from the wall clock which card is up:

    a card is on screen when   epoch % CYCLE >= CYCLE - SPAN
    which card                 names[(epoch // CYCLE) % len(names)]

In market hours CYCLE and SPAN are whole turns, so a turn is either a
stock's or a card's; the fetcher doesn't pick a stock for card turns.
"""

from __future__ import annotations

from datetime import datetime

from .extras import CHART_INDEXES
from .quotes import display_name
from .sessions import departures

CARDS = {
    "market": ("chart", "heatmap", "movers", "book", "vol", "earnings", "curve"),
    "pre": ("departures", "futures", "earnings", "weather", "vol", "curve"),
    "after": ("chart", "book", "movers", "heatmap", "earnings", "weather", "departures", "curve"),
    "overnight": ("futures", "weather", "departures", "forecast", "orbit", "week", "curve"),
    "weekend": ("weather", "forecast", "daylight", "life", "week", "futures", "orbit", "departures",
                "curve"),
}
# The data sources (app.py) each card needs.
CARD_SOURCES = {"chart": ("book", "charts"), "heatmap": ("board",), "movers": ("board",), "book": ("book",),
                "vol": ("vol",), "earnings": ("book", "board", "calendar"), "futures": ("futures",),
                "week": ("book", "calendar"), "curve": ("curve",), "orbit": ("orbit",)}
MARKET_TURNS, MARKET_CARD_TURNS = 6, 2


def timing(mode: str, cfg, force: str | None = None) -> tuple[int, int]:
    """(CYCLE, SPAN) in seconds for this mode. A forced card (test mode) is always up."""
    if mode == "market":  # whole turns (a whole number of seconds per turn keeps these exact)
        cycle, span = round(MARKET_TURNS * cfg.rotate_sec), round(MARKET_CARD_TURNS * cfg.rotate_sec)
    else:
        cycle, span = cfg.home_sec + cfg.card_sec, cfg.card_sec
    return (cycle, cycle) if force else (cycle, span)


def is_card_time(t: float, cycle: int, span: int) -> bool:
    return t % cycle >= cycle - span


def sources_for(mode: str, force: str | None = None) -> set[str]:
    return {s for card in ([force] if force else CARDS.get(mode, ())) for s in CARD_SOURCES.get(card, ())}


def build(f, mode: str, now: float, eff_dt: datetime, force: str | None = None) -> tuple[list[str], list[str]]:
    """(card names, their display.txt lines) for this mode, from the Fetcher `f`.
    `force`: only that card (pretend.sh card NAME); none if it can't show."""
    names, lines = [], []
    for card in [force] if force else CARDS.get(mode, ()):
        got = _lines(f, card, mode, now, eff_dt)
        if got is not None:
            names.append(card)
            lines += got
    return names, list(dict.fromkeys(lines))  # cards can share a line (the weather's "sun")


def _fresh(f, source: str, at: float, now: float) -> bool:
    """Fetched within 3 of the source's intervals."""
    return at > 0 and now - at < 3 * f.cfg.intervals[source]


def _lines(f, card: str, mode: str, now: float, eff_dt: datetime) -> list[str] | None:
    """The card's display.txt lines; None if it can't show now."""
    cfg = f.cfg
    held = {display_name(s) for s in f.book.held}
    local = eff_dt.astimezone(cfg.tz)
    if card == "life":
        return []
    if card == "chart":
        cycle, _ = timing(mode, cfg)
        return f.charts.lines(now, cycle * len(CARDS[mode])) or None  # the next chart each time round
    if card in ("heatmap", "movers"):
        if not _fresh(f, "board", f.board.at, now):
            return None
        return (f.board.tile_lines() if card == "heatmap" else f.board.mover_lines()) or None
    if card == "book":
        return f.book.lines() if f.book.rows and _fresh(f, "book", f.book.at, now) else None
    if card == "vol":
        return f.vol.lines() if f.vol.value and _fresh(f, "vol", f.vol.at, now) else None
    if card in ("earnings", "week"):
        if not _fresh(f, "calendar", f.calendar.at, now):
            return None
        if card == "week":
            return f.calendar.week_lines(local.date(), held) or None
        pct = f.board.pct if _fresh(f, "board", f.board.at, now) else {}
        return f.calendar.earnings_lines(local.date(), mode in ("after", "overnight"), held, pct) or None
    if card == "futures":
        return f.futures.lines() if f.futures.rows and _fresh(f, "futures", f.futures.at, now) else None
    if card == "departures":
        info = f.session_eff if f.pretending else f.session_info
        deps = departures(eff_dt, info, cfg.tz)
        return ["departures " + " ".join(f"{n.replace(' ', '_')}:{t.timestamp():.0f}" for n, t in deps)] if deps else None
    if card in ("weather", "forecast", "daylight"):
        if not f.weather.current(now) or not f.weather.card:
            return None
        if card == "daylight":
            sun = f.weather.sun
            return [ln for ln in f.weather.card if ln.startswith("sun ")] if sun and sun[0] <= now < sun[1] else None
        return [ln for ln in f.weather.card if ln.startswith(("wxnow ", "sun ") if card == "weather" else "wxday ")]
    if card == "curve":
        return f.curve.lines() if f.curve.today and _fresh(f, "curve", f.curve.at, now) else None
    if card == "orbit":
        return f.orbit.lines() if f.orbit.near and _fresh(f, "orbit", f.orbit.at, now) else None
    return None


def chart_symbols(f) -> list[str]:
    """What the chart card charts: the index ETFs, then the holdings."""
    return list(dict.fromkeys(list(CHART_INDEXES) + f.book.held))
