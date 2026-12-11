# Spot price display

A small Wi-Fi screen that shows the electricity price right now, green / yellow / red, so everyone in the room knows
when to wait with the washing machine or the shower. It only shows the price; it doesn't control anything.

## Plan
1. **Price:** fetch the 15-minute spot prices for Finland (porssisahko.net, today and tomorrow) a few times a day,
   add the seller's margin (transfer fee and electricity tax are on the separate grid bill and left out), and
   colour each slot:
   green under 10 c/kWh, yellow 10–20, red from 20 c/kWh.
2. **Screen:** top half filled with the colour of the price now, the price in c/kWh in big digits and when it's
   green again; bottom half a bar chart of 12 h (1 h back, 11 h ahead; 48 quarter-hours) in green/yellow/red with a white line
   at the current time. Grey = no data.
3. **Hardware:** an ESP32 board with a built-in 2.8" colour screen, in a small case, on a USB charger.

## Files
| File | What |
|---|---|
| `spot-price-display.yaml` | ESPHome firmware for the ESP32-2432S028R ("Cheap Yellow Display") |
| `spot_price_logic.h` | Price logic (total price, colours, next green), plain C++ |
| `spot_state.h` | The price tables used by the firmware |
| `spot_fetch.h` | Price download in a background task |
| `test/test_logic.cpp` | Laptop tests for the logic |
| `tools/preview.py` | Renders a PNG of the screen with today's real prices (`--offset 24` scrolled, `--all` overview) |

## Build
```sh
python3 -m venv .venv && .venv/bin/pip install esphome pillow
cp secrets.example.yaml secrets.yaml        # fill in Wi-Fi etc.
g++ -std=c++17 -Wall -o /tmp/test_logic test/test_logic.cpp && /tmp/test_logic
.venv/bin/python tools/preview.py preview.png
.venv/bin/esphome run spot-price-display.yaml   # first time over USB, later over Wi-Fi
```
**Touch:** tap the right or left half of the chart to scroll 6 h forward or back through the known prices (today
and, after ~14:00, tomorrow). While scrolled, the top shows the hours on screen and the cheapest quarter-hour in
them; tap the top area, or wait 30 s, to get back to now. Tapping the top area while at "now" shows **all known
prices** on one screen (average, cheapest, dearest, hours per colour); any tap or 30 s goes back. "Scroll by touch" on the web page turns this off.

**Night and sound:** between "Night from" and "Night until" (default 22–7) the screen dims to "Brightness, night"
(0 % = off); a tap brightens it for 30 s. When the price turns green from yellow or red, it plays a short chime on
a speaker plugged into the board's speaker connector (not at night). Both are settings on the web page.

The fees and colour limits are settings on the board's web page (`http://spot-price-display.local/`), stored in
flash. Without Wi-Fi it opens a hotspot "Spot price display" for setting up the network.

Second display (the other house): `spot-price-display-2.yaml` builds the same firmware with its own name and its
own Wi-Fi (`wifi2_ssid` / `wifi2_password` in `secrets.yaml`):
```sh
.venv/bin/esphome run spot-price-display-2.yaml
```
Its settings page is `http://spot-price-display-2.local/` on that house's network.

Board variants: the ELEGOO 2.8" boards work with the defaults. If the colours are inverted or the picture is mirrored, change `invert_colors` / `mirror_x` /
`mirror_y` at the top of the YAML. Some CYD variants use an ST7789 instead of an ILI9341 (`display_model`).

## To do

### Tonight, on the home desktop
- [ ] Note down the `ota_password` from this desktop's `secrets.yaml` (needed on the laptop to update the home
      display over Wi-Fi later).
- [ ] Make sure the laptop can clone the private repo: copy `~/.ssh/id_ed25519_wickstro` and the
      `github-wickstro` entry in `~/.ssh/config`, or add a new key from the laptop to GitHub. Test with a clone.
- [ ] Move display 1 from the desktop's USB port to its charger.

### At the other house, on the laptop (done 2026-12-11)
- [x] Set up the repo on the laptop, see "Setting up on another computer" below.
- [x] Linux: give the user access to the USB port (`uucp` on Arch, `dialout` on Debian/Ubuntu), log out and in.
- [x] Fill in `secrets.yaml`: `wifi2_ssid` / `wifi2_password` = the other house's Wi-Fi (2.4 GHz), the same
      `ota_password` as at home, anything for the rest.
- [x] Plug in display 2 and flash it: `.venv/bin/esphome run spot-price-display-2.yaml`
      (or ask Claude: "flash unit 2, see the To do in README").
- [x] Check the screen: the picture the right way round, colours right, touch scrolls the right way. Should match
      display 1 (same ELEGOO board), so no setting changes are expected.
- [x] If the other house has a different electricity contract, set its margin on `http://spot-price-display-2.local/`.
- [x] Commit any changes and push.

### Later, maybe
- [x] The hourly price download no longer freezes the screen (runs in a background task, `spot_fetch.h`).
- [x] Chime when the price turns green (speaker connector; silent at night; "Chime when green", "Test chime").
- [x] Night dimming ("Brightness, day / night", "Night from / until"; a tap at night brightens for 30 s).

## Setting up on another computer
The code is in git, but `secrets.yaml` (Wi-Fi passwords) and the tools are not. On the new computer:
```sh
git clone git@github.com:wickstro/spot-price-display.git   # needs a key with access to the private repo
cd spot-price-display
git config user.name "Lotta Hardman"; git config user.email lotta.hardman@gmail.com
python3 -m venv .venv && .venv/bin/pip install esphome pillow
cp secrets.example.yaml secrets.yaml   # then fill it in
```
- Use the **same `ota_password`** as on the first computer if this one should also update the home display over
  Wi-Fi; any value works for a board that is flashed over USB for the first time.
- Linux: the user must be allowed to use the USB serial port (`dialout` on Debian/Ubuntu, `uucp` on Arch), then log
  out and in (or run `newgrp uucp` in the terminal to use the group without logging out). macOS: no setup needed for the CH340 on recent versions.

## Settings
| Setting | Value | From |
|---|---|---|
| Seller's margin | 0.49 c/kWh incl. VAT 25.5 % | electricity contract, given 2026-11-18 |
| Green below / red from | 10 / 20 c/kWh | chosen 2026-11-18 |
