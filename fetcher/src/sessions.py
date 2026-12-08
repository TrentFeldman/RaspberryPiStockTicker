"""Market calendar: when the stock market opens and closes.

The dates come from tastytrade (/market-time/equities/sessions/current), so
holidays and early closes (e.g. 1 pm the day after Thanksgiving) are
handled without a holiday list in this code. One API answer describes up
to three trading sessions: the previous, the current (if the market is
open today) and the next.

    Session     one trading day: open 9:30, close 16:00, extended close 20:00
    SessionInfo those (up to) three sessions, with lookups by day

Since 2026-12-06 stocks trade 23 hours a day (Nasdaq / NYSE Arca 23/5): each
trading day starts with the overnight session at 21:00 the evening before
and ends with after-hours at 20:00, then a one-hour pause.

Also here:
    trading_start()     21:00 the evening before a session: when its trading starts
    market_event()      the next open/close (21:00 / 20:00), for the panel's countdown
    overnight_active()  is the 23/5 overnight stock session running?
    departures()        the next few session changes, for the departures board

Everything in this file is pure logic (no network), so it's easy to test.
All times are timezone-aware datetimes; the API gives them in UTC.
"""

from __future__ import annotations

from dataclasses import dataclass
from datetime import date, datetime, timedelta
from datetime import time as dtime
from zoneinfo import ZoneInfo

from .web import ApiError

# Overnight equity session (23/5, see above): 21:00-04:00 ET,
# Sunday-Thursday nights, only when the next day is a trading day. 20:00-21:00
# is the exchanges' daily pause: nothing trades.
OVERNIGHT_START = dtime(21, 0)
OVERNIGHT_END = dtime(4, 0)  # ...when pre-market begins


def parse_time(value: str) -> datetime:
    """Parse tastytrade timestamps. They come in two styles:

        "2026-09-25T13:30:00.000+00:00"   (ISO-8601)
        "2026-09-25 13:30:00+00"          (short offset, no "T")
    """
    v = value.strip().replace(" ", "T").replace("Z", "+00:00")
    t = v.find("T")
    sign = max(v.rfind("+"), v.rfind("-"))
    if t > 0 and sign > t and len(v) - sign == 3:
        v += ":00"  # '+00' -> '+00:00', which fromisoformat understands
    return datetime.fromisoformat(v)


@dataclass(frozen=True)
class Session:
    """One trading day's regular session."""
    open: datetime       # regular open (9:30 ET)
    close: datetime      # regular close (16:00 ET, or 13:00 on early-close days)
    close_ext: datetime  # end of after-hours trading (20:00 ET)


@dataclass
class SessionInfo:
    """What /market-time/equities/sessions/current returned: the current
    session (if the market trades today), the previous and the next one."""
    sessions: list[Session]  # sorted by open time

    @classmethod
    def from_api(cls, data: dict) -> "SessionInfo":
        """Build from the API's "data" object. Raises ApiError if it has no
        usable open/close times at all."""
        found = []
        for d in (data, data.get("previous-session"), data.get("next-session")):
            if d and d.get("open-at") and d.get("close-at"):
                close = parse_time(d["close-at"])
                ext = parse_time(d["close-at-ext"]) if d.get("close-at-ext") else close
                found.append(Session(parse_time(d["open-at"]), close, ext))
        if not found:
            raise ApiError(200, "bad_session", "session response had no open/close times")
        return cls(sorted(set(found), key=lambda s: s.open))  # set(): current may repeat previous/next

    def on(self, day: date, tz: ZoneInfo) -> Session | None:
        """The session opening on `day` (local date), if it's a trading day we know about."""
        for s in self.sessions:
            if s.open.astimezone(tz).date() == day:
                return s
        return None

    def today(self, now: datetime, tz: ZoneInfo) -> Session | None:
        """Today's session, or None on weekends, holidays or unknown days."""
        return self.on(now.astimezone(tz).date(), tz)

    def last_opened(self, now: datetime) -> Session | None:
        """The most recent session that has already opened (today's, once it
        opens; otherwise the previous trading day's)."""
        opened = [s for s in self.sessions if s.open <= now]
        return max(opened, key=lambda s: s.open) if opened else None


def trading_start(s: Session, tz: ZoneInfo) -> datetime:
    """When session `s`'s trading starts: its overnight session, 21:00 the evening before."""
    return datetime.combine(s.open.astimezone(tz).date() - timedelta(days=1), OVERNIGHT_START, tzinfo=tz)


def market_event(now: datetime, info: SessionInfo | None, tz: ZoneInfo) -> tuple[str, datetime] | None:
    """The next thing the market does, for the panel's countdown.

    ("close", the end of after-hours) while stocks trade, 21:00 the evening
    before a trading day until 20:00 (earlier on early-close days);
    otherwise ("open", the next 21:00 start). None without session data.

        Mon 11:00 -> ("close", Mon 20:00)     panel: "CLOSES 9h"
        Mon 20:30 -> ("open",  Mon 21:00)     panel: "OPENS 30m"
        Mon 22:00 -> ("close", Tue 20:00)     panel: "CLOSES 22h"
        Sat 12:00 -> ("open",  Sun 21:00)     panel: "OPENS SUN"
    """
    if info is None:
        return None
    for s in info.sessions:
        if trading_start(s, tz) <= now < s.close_ext:
            return "close", s.close_ext
    upcoming = [trading_start(s, tz) for s in info.sessions if trading_start(s, tz) > now]
    return ("open", min(upcoming)) if upcoming else None


def overnight_active(now: datetime, info: SessionInfo | None, tz: ZoneInfo) -> bool:
    """True during an overnight equity session (21:00-04:00).

    It runs 21:00-04:00 local and belongs to the NEXT trading day, so it's
    active only if a session opens on that day: Sunday-Thursday nights
    normally; not on Friday nights or on the eve of a holiday.
    """
    if info is None:
        return False
    local = now.astimezone(tz)
    if local.time() >= OVERNIGHT_START:
        leads_into = local.date() + timedelta(days=1)  # evening: tomorrow's session
    elif local.time() < OVERNIGHT_END:
        leads_into = local.date()                       # after midnight: today's session
    else:
        return False
    return info.on(leads_into, tz) is not None


def departures(now: datetime, info: SessionInfo | None, tz: ZoneInfo, n: int = 3) -> list[tuple[str, datetime]]:
    """The next `n` session changes, soonest first, for the departures board.

    Each trading day brings: OVERNIGHT (21:00 the evening before), PREMARKET
    (04:00), OPEN, CLOSE (early closes included) and AH CLOSE (the end of
    after-hours, 20:00). Saturday noon -> Sun 21:00 OVERNIGHT, Mon 04:00
    PREMARKET, Mon 09:30 OPEN.
    """
    if info is None:
        return []
    events = []
    for s in info.sessions:
        day = s.open.astimezone(tz).date()
        events += [("OVERNIGHT", trading_start(s, tz)),
                   ("PREMARKET", datetime.combine(day, OVERNIGHT_END, tzinfo=tz)),
                   ("OPEN", s.open), ("CLOSE", s.close), ("AH CLOSE", s.close_ext)]
    return sorted((e for e in events if e[1] > now), key=lambda e: e[1])[:n]
