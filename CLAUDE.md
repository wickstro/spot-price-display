# Notes for Claude: spot price display

Owner: Lotta Hardman. A small Wi-Fi unit with a screen in a room at home that shows the electricity price, so people
know when not to run the washing machine or take a shower. Started 2026-11-18.

## Decisions so far
- **Display only.** It reads prices and shows them; it never switches anything. Powered from a USB charger.
- **Screen only**, no extra LED/light. The colour must be readable across the room, so the whole screen
  (or a large area) takes the colour, not just a small dot.
- **Price shown = electricity bill only**, c/kWh incl. VAT 25.5 %: `spot (incl. VAT) + seller's margin 0.49`.
  Transfer fee and electricity tax are left out on purpose: they're on the separate grid company bill (decided
  2026-11-18).
- **Colours:** green below 10 c/kWh, yellow 10–20, red from 20 c/kWh (price shown). Limits are settings.
- **Look** (decided 2026-11-18): top half filled with the colour now, big price, "green from HH:MM"; bottom half
  a bar chart of the next 12 h (48 quarter-hours) coloured green/yellow/red.
- Show when it's cheap again ("green from 14:15"). No data (Wi-Fi/API down, stale prices) → grey, never green.

## Price data
- `https://api.porssisahko.net/v2/latest-prices.json`: 15-minute prices (Nord Pool day-ahead, area FI) in c/kWh
  **incl. VAT**, ~192 slots (48 h), times in UTC. Tomorrow's prices appear around 14:00 Finnish time.
  Checked working 2026-11-18. v1 of the same API gives hourly prices.
- Alternative: `https://api.spot-hinta.fi/TodayAndDayForward` (15-min, €/kWh, with and without VAT, local times).
- Since 2025-10 the Nordic day-ahead market uses 15-minute slots: handle 15-min prices, not hourly.

## Hardware (bought, running since 2026-12-08)
- ELEGOO 2.8" ESP32 display 2-pack with acrylic cases (Amazon.de B0FHZW8MTC): a Cheap Yellow Display clone,
  ESP32-D0WD-V3, 4 MB flash, no PSRAM, CH340 USB serial. Works with the CYD pins, `ILI9341`,
  `invert_colors: false`, `mirror_x: false`, `mirror_y: false`. Factory demo backed up in `backup/` (git-ignored).
- Unit 1 = `spot-price-display` (home, 192.168.100.171). Unit 2 = `spot-price-display-2.yaml` for the user's
  other house, on that house's Wi-Fi `Inteno_5F` (`wifi2_*` secrets, 192.168.1.17); it can only be updated over
  Wi-Fi from there.
- Powered by VCREEN USB-A chargers (USB-A avoids the USB-C CC-resistor problem).
- Firmware: ESPHome. The price download runs in a FreeRTOS task (`spot_fetch.h`); RAM is tight (77 kB screen
  buffer, ~90 kB free before the TLS handshake), so allocate after connecting.
- No speaker attached, on purpose (decided 2026-12-08): the chime code stays but is silent. Don't suggest speakers.
- Flashing over USB needs the user in the `uucp` group (`/dev/ttyUSB0`); CH340 fails reading at 921600 baud, use 460800.

## Status (2026-12-11)
- Unit 1 runs at home (flashed from the home desktop). Unit 2 flashed over USB from the laptop at the other house on
  2026-12-11: Wi-Fi, prices, screen and touch all checked OK. Both units done; only the "Later, maybe" ideas remain.
- On the laptop (Arch) `sg` is not installed; to use the `uucp` group without logging out, pipe the commands
  into `newgrp uucp`.

## Git
- Commit as Lotta Hardman <lotta.hardman@gmail.com> (set in this repo's config; the laptop's global identity is
  the work address, never use it). Remote: github.com/wickstro/spot-price-display (private), via the SSH host
  alias `github-wickstro` (wickstro key only). Never push to jcodigital / the JCO Digital organisation.
