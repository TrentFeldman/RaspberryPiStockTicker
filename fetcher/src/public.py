"""Free public data for two cards (no key, no login):

    Curve   the US Treasury yield curve, 1 month to 30 years (Treasury's daily
            XML; one new curve per trading day, late afternoon)
    Orbit   where the International Space Station is, and its next 90
            minutes (one orbit), from wheretheiss.at (asks for at most ~1 request
            a second; we make 2 every 5 minutes, only in the modes with the card)

Like the extras, each keeps its last good data with its arrival time (`at`)
and formats its own display.txt lines.
"""

from __future__ import annotations

import time
import xml.etree.ElementTree as ET
from datetime import date

from . import web
from .util import num
from .web import ApiError

TREASURY_URL = ("https://home.treasury.gov/resource-center/data-chart-center/interest-rates/pages/xml"
                "?data=daily_treasury_yield_curve&field_tdr_date_value_month={month}")
TENORS = ("1MONTH", "3MONTH", "6MONTH", "1YEAR", "2YEAR", "3YEAR", "5YEAR", "7YEAR", "10YEAR", "20YEAR", "30YEAR")
ISS_URL = "https://api.wheretheiss.at/v1/satellites/25544/positions?timestamps={ts}&units=kilometers"
ORBIT_STEP = 60    # seconds between the position samples the panel moves the ISS along
TRACK_STEP = 540   # seconds between the dots of its path ahead (10 dots = 90 min = one orbit)


def parse_curves(xml_text: str) -> dict[str, list[float]]:
    """Treasury XML -> {"2026-12-03": [11 yields, 1M..30Y]} (complete days only)."""
    curves = {}
    for props in ET.fromstring(xml_text).iter():
        if not props.tag.endswith("properties"):
            continue
        fields = {el.tag.split("}")[-1]: el.text for el in props}
        ys = [num(fields.get("BC_" + t)) for t in TENORS]
        if fields.get("NEW_DATE") and None not in ys:
            curves[fields["NEW_DATE"][:10]] = ys
    return curves


class Curve:
    """The latest yield curve and the one before it."""

    def __init__(self):
        self.today: list[float] = []
        self.before: list[float] = []
        self.at = 0.0

    def refresh(self) -> None:
        d = date.today()
        curves = parse_curves(web.http_text(TREASURY_URL.format(month=f"{d.year}{d.month:02d}")))
        if len(curves) < 2:  # early in the month: last month's too
            prev = date(d.year - (d.month == 1), (d.month - 2) % 12 + 1, 1)
            curves |= parse_curves(web.http_text(TREASURY_URL.format(month=f"{prev.year}{prev.month:02d}")))
        if len(curves) < 2:
            raise ApiError(200, "bad_curve", "Treasury XML had fewer than 2 complete curves")
        days = sorted(curves)
        self.today, self.before, self.at = curves[days[-1]], curves[days[-2]], time.time()

    def lines(self) -> list[str]:
        """ "curve 4.29 ... 5.42 4.30 ... 5.44": today's 11 yields, then the previous day's."""
        return ["curve " + " ".join(f"{y:.2f}" for y in self.today + self.before)]


class Orbit:
    """The ISS's position a minute apart for the next 10 minutes (the panel
    moves it along these), and its path for the next 90."""

    def __init__(self):
        self.t0 = 0
        self.near: list[tuple[float, float]] = []   # (lat, lon) at t0, t0 + 60 s, ...
        self.track: list[tuple[float, float]] = []  # (lat, lon) 9, 18, ... 90 minutes after t0
        self.at = 0.0

    @staticmethod
    def _positions(times: list[int]) -> list[tuple[float, float]]:
        # ponytail: the API takes 7-13 s a request and the fetcher waits for it. Harmless in the
        # only modes that fetch it (evenings, weekends: nothing on the panel waits on the fetcher);
        # move it to a thread if it ever runs in market hours.
        data = web.http_json("GET", ISS_URL.format(ts=",".join(map(str, times))), timeout=30)
        try:
            return [(float(p["latitude"]), float(p["longitude"])) for p in data]
        except (KeyError, TypeError, ValueError) as e:
            raise ApiError(200, "bad_orbit", f"unexpected ISS reply ({type(e).__name__})") from None

    def refresh(self) -> None:
        t0 = int(time.time())
        near = self._positions([t0 + ORBIT_STEP * k for k in range(10)])
        track = self._positions([t0 + TRACK_STEP * k for k in range(1, 11)])
        if len(near) != 10 or len(track) != 10:
            raise ApiError(200, "bad_orbit", "ISS reply had the wrong number of positions")
        self.t0, self.near, self.track, self.at = t0, near, track, time.time()

    def lines(self) -> list[str]:
        """ "orbit T0 STEP lat,lon ..." and "track lat,lon ..."."""
        pts = lambda ps: " ".join(f"{la:.1f},{lo:.1f}" for la, lo in ps)
        return [f"orbit {self.t0} {ORBIT_STEP} {pts(self.near)}", f"track {pts(self.track)}"]
