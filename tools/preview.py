#!/usr/bin/env python3
"""Render a 320x240 PNG of what the display would show now, using live prices.

Mirrors the layout in spot-price-display.yaml and the formula in spot_price_logic.h (keep them in sync).
Usage: .venv/bin/python tools/preview.py [out.png] [--scale 3]
"""
import argparse
import json
import urllib.request
from datetime import datetime, timezone
from zoneinfo import ZoneInfo

from PIL import Image, ImageDraw, ImageFont

URL = "https://api.porssisahko.net/v2/latest-prices.json"
TZ = ZoneInfo("Europe/Helsinki")
SLOT = 15 * 60

# Same placeholders as the firmware's number entities.
SETTINGS = dict(margin=0.49,
                green_below=10.0, red_from=20.0)

GREEN, YELLOW, RED, GREY = (0x1E, 0xA0, 0x46), (0xF5, 0xC5, 0x18), (0xD6, 0x2A, 0x2A), (0x60, 0x60, 0x60)
WHITE, DARK, LINE = (255, 255, 255), (0x20, 0x20, 0x20), (0x90, 0x90, 0x90)


def total(s, start, spot):
    return spot + s["margin"]


def colour(s, v):
    return GREEN if v < s["green_below"] else YELLOW if v < s["red_from"] else RED


def font(size, bold=False):
    for name in (["DejaVuSans-Bold.ttf", "LiberationSans-Bold.ttf"] if bold else
                 ["DejaVuSans.ttf", "LiberationSans-Regular.ttf"]):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    return ImageFont.load_default(size)


def fetch():
    req = urllib.request.Request(URL, headers={"User-Agent": "spot-price-display-preview"})
    with urllib.request.urlopen(req, timeout=15) as r:
        data = json.load(r)
    slots = {}
    for p in data["prices"]:
        start = int(datetime.fromisoformat(p["startDate"].replace("Z", "+00:00")).timestamp())
        slots[start] = float(p["price"])
    return sorted(slots.items())


def clamp_offset(now_idx, count, window, offset):
    if now_idx < 0 or count <= 0:
        return 0
    max_start = max(count - window, now_idx)
    return max(0, min(now_idx + offset, max_start)) - now_idx


def render(slots, now, s=SETTINGS, offset=0, show_all=False):
    img = Image.new("RGB", (320, 240), "black")
    d = ImageDraw.Draw(img)
    idx = next((i for i, (st, _) in enumerate(slots) if st <= now < st + SLOT), -1)
    top_h = 130
    if idx < 0:
        d.rectangle([0, 0, 319, top_h - 1], fill=GREY)
        d.text((160, 50), "No price data", font=font(22), fill=WHITE, anchor="mm")
        return img
    if show_all:
        render_all(d, slots, idx, now, s)
        return img
    n = 48
    off = clamp_offset(idx, len(slots), n, offset)
    start = idx + off
    if off == 0:
        start = max(idx - 4, 0)  # 1 h back, so the now line sits a bit in from the edge
    if off:
        render_scrolled_top(d, slots, start, n, now, s)
    else:
        render_top(d, slots, idx, now, s)
    render_chart(d, slots, idx, start, n, s)
    return img


def render_all(d, slots, idx, now, s):
    d.rectangle([0, 0, 319, 129], fill=(0x2A, 0x34, 0x40))
    mid, small = font(22), font(13)
    vals = [total(s, st, sp) for st, sp in slots]
    today = datetime.fromtimestamp(now, TZ).date()

    def when(i):
        x = datetime.fromtimestamp(slots[i][0], TZ)
        day = {0: "today", 1: "tomorrow", -1: "yesterday"}.get((x.date() - today).days, "")
        return f"{day} {x:%H:%M}"

    lo, hi = vals.index(min(vals)), vals.index(max(vals))
    cols = [colour(s, v) for v in vals]
    d.text((160, 18), f"All prices, {len(slots) // 4} h", font=mid, fill=WHITE, anchor="mm")
    d.text((160, 46), f"Average {sum(vals) / len(vals):.1f} c/kWh", font=mid, fill=WHITE, anchor="mm")
    d.text((160, 72), f"Cheapest {vals[lo]:.1f} c  {when(lo)}", font=small, fill=WHITE, anchor="mm")
    d.text((160, 90), f"Dearest {vals[hi]:.1f} c  {when(hi)}", font=small, fill=WHITE, anchor="mm")
    for x, name, c in ((53, "Green", GREEN), (160, "Yellow", YELLOW), (267, "Red", RED)):
        d.text((x, 112), f"{name} {cols.count(c) / 4:.0f} h", font=small, fill=c, anchor="mm")
    ch_top, ch_bot, n = 138, 222, len(slots)
    maxv = max([s["red_from"] + 2] + vals)

    def y_of(v):
        return ch_bot - int((ch_bot - ch_top) * max(v, 0) / maxv)

    for i, v in enumerate(vals):
        x0, x1 = i * 320 // n, (i + 1) * 320 // n
        d.rectangle([x0, min(y_of(v), ch_bot - 1), max(x1 - 1, x0), ch_bot - 1], fill=cols[i])
    for lim in (s["green_below"], s["red_from"]):
        y = y_of(lim)
        for x in range(0, 320, 6):
            d.line([x, y, x + 2, y], fill=LINE)
    for i, (st, _) in enumerate(slots):
        lt, x0 = datetime.fromtimestamp(st, TZ), i * 320 // n
        if lt.minute:
            continue
        if lt.hour == 0:
            d.line([x0, ch_top - 4, x0, ch_bot + 3], fill=LINE)
            if x0 < 295:
                d.text((x0 + 3, ch_bot + 4), f"{lt:%a}", font=small, fill=WHITE, anchor="la")
        elif lt.hour in (12, 18):
            d.line([x0, ch_bot, x0, ch_bot + 3], fill=LINE)
            d.text((x0, ch_bot + 4), f"{lt.hour:02d}", font=small, fill=LINE, anchor="ma")
    xn = idx * 320 // n
    d.rectangle([xn, ch_top - 4, xn + 1, ch_bot - 1], fill=WHITE)


def render_scrolled_top(d, slots, start, n, now, s):
    d.rectangle([0, 0, 319, 129], fill=(0x2A, 0x34, 0x40))
    win = slots[start:start + n]
    a0 = datetime.fromtimestamp(win[0][0], TZ)
    a1 = datetime.fromtimestamp(win[-1][0] + SLOT, TZ)
    dd = (a0.date() - datetime.fromtimestamp(now, TZ).date()).days
    day = {0: "Today", 1: "Tomorrow", -1: "Yesterday"}.get(dd, f"{a0:%a}")
    mid, small = font(22), font(13)
    d.text((160, 30), f"{day} {a0:%H:%M} - {a1:%H:%M}", font=mid, fill=WHITE, anchor="mm")
    cst, csp = min(win, key=lambda x: total(s, *x))
    d.text((160, 68), f"Cheapest {total(s, cst, csp):.1f} c at {datetime.fromtimestamp(cst, TZ):%H:%M}", font=mid,
           fill=WHITE, anchor="mm")
    d.text((160, 108), "Tap here for now", font=small, fill=LINE, anchor="mm")


def render_top(d, slots, idx, now, s):
    top_h = 130
    v_now = total(s, *slots[idx])
    c = colour(s, v_now)
    text = DARK if c == YELLOW else WHITE
    d.rectangle([0, 0, 319, top_h - 1], fill=c)
    big, mid, small = font(60, True), font(22), font(13)
    num = f"{v_now:.1f}"
    w = d.textlength(num, font=big)
    x = (320 - w - 62) / 2
    d.text((x, 8), num, font=big, fill=text, anchor="la")
    d.text((x + w + 6, 70), "c/kWh", font=mid, fill=text, anchor="ls")
    if c == GREEN:
        line = "Cheap now"
    else:
        g = next((max(st, now) for st, sp in slots if st + SLOT > now and total(s, st, sp) < s["green_below"]), 0)
        if not g:
            line = "No green in known prices"
        else:
            gt, nt = datetime.fromtimestamp(g, TZ), datetime.fromtimestamp(now, TZ)
            line = f"Green from {'tomorrow ' if gt.date() != nt.date() else ''}{gt:%H:%M}"
    d.text((160, 100), line, font=mid, fill=text, anchor="mm")



def render_chart(d, slots, idx, start, n, s):
    small = font(13)
    ch_top, ch_bot = 138, 222
    window = slots[start:start + n]
    maxv = max([s["red_from"] + 2] + [total(s, st, sp) for st, sp in window])

    def y_of(v):
        return ch_bot - int((ch_bot - ch_top) * max(v, 0) / maxv)

    for i, (st, sp) in enumerate(window):
        v = total(s, st, sp)
        x0, x1 = i * 320 // n, (i + 1) * 320 // n - 1
        y = min(y_of(v), ch_bot - 1)
        d.rectangle([x0, y, x1 - 1, ch_bot - 1], fill=colour(s, v))
        lt = datetime.fromtimestamp(st, TZ)
        if lt.minute == 0 and lt.hour % 3 == 0:
            d.line([x0, ch_bot, x0, ch_bot + 3], fill=LINE)
            d.text((x0, ch_bot + 4), f"{lt.hour:02d}", font=small, fill=LINE, anchor="ma")
    for lim in (s["green_below"], s["red_from"]):
        y = y_of(lim)
        for x in range(0, 320, 6):
            d.line([x, y, x + 2, y], fill=LINE)
    if start <= idx < start + n:
        i = idx - start
        x0, x1 = i * 320 // n, (i + 1) * 320 // n - 1
        frac = (datetime.now(timezone.utc).timestamp() - slots[idx][0]) / SLOT
        xn = x0 + int((x1 - x0) * frac)
        d.rectangle([xn, ch_top - 4, xn + 1, ch_bot - 1], fill=WHITE)
    my = (ch_top + ch_bot) // 2
    if start > 0:
        d.polygon([(1, my), (11, my - 11), (11, my + 11)], fill="black")
        d.polygon([(3, my), (10, my - 8), (10, my + 8)], fill=WHITE)
    if clamp_offset(idx, len(slots), n, start - idx + 1) > start - idx:
        d.polygon([(318, my), (308, my - 11), (308, my + 11)], fill="black")
        d.polygon([(316, my), (309, my - 8), (309, my + 8)], fill=WHITE)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out", nargs="?", default="preview.png")
    ap.add_argument("--scale", type=int, default=3)
    ap.add_argument("--all", action="store_true", help="the \"show all\" overview")
    ap.add_argument("--offset", type=int, default=0, help="scroll, in quarter-hours (24 = 6 h forward)")
    a = ap.parse_args()
    now = int(datetime.now(timezone.utc).timestamp())
    img = render(fetch(), now, offset=a.offset, show_all=a.all)
    img.resize((320 * a.scale, 240 * a.scale), Image.NEAREST).save(a.out)
    print(f"wrote {a.out}")


if __name__ == "__main__":
    main()
