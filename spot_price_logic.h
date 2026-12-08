// Price logic for the spot price display. Plain C++ (no ESPHome), so it can be tested on the laptop.
// Prices are c/kWh incl. VAT; times are UTC epoch seconds.
#pragma once

#include <cstdlib>
#include <cstring>
#include <ctime>

namespace spot {

static const int MAX_SLOTS = 200;      // porssisahko v2 gives ~192 quarter-hours (48 h)
static const int SLOT_SECONDS = 15 * 60;

enum Colour { GREEN, YELLOW, RED, GREY };

struct Settings {
  float margin = 0.49f;         // seller's margin, c/kWh incl. VAT (contract)
  float green_below = 10.0f;
  float red_from = 20.0f;
};

struct Slot {
  time_t start;
  float spot;
};

// Days since 1970-01-01 for a proleptic Gregorian date (Howard Hinnant's algorithm). Avoids timegm(),
// which isn't available everywhere.
inline long days_from_civil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned) (y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long) doe - 719468;
}

// "2026-11-18T22:45:00.000Z" -> epoch seconds. Returns -1 if malformed.
inline time_t parse_iso_utc(const char *s) {
  if (s == nullptr || strlen(s) < 19 || s[4] != '-' || s[7] != '-' || s[10] != 'T' || s[13] != ':' ||
      s[16] != ':')
    return -1;
  int y = atoi(s), mo = atoi(s + 5), d = atoi(s + 8), h = atoi(s + 11), mi = atoi(s + 14), se = atoi(s + 17);
  if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || se > 60)
    return -1;
  return (time_t) days_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + se;
}

inline float total_price(const Settings &s, const Slot &slot) {
  return slot.spot + s.margin;  // transfer fee and electricity tax are on the grid bill, not shown
}

inline Colour colour_for(const Settings &s, float total) {
  if (total < s.green_below)
    return GREEN;
  if (total < s.red_from)
    return YELLOW;
  return RED;
}

class PriceTable {
 public:
  Slot slots[MAX_SLOTS];
  int count = 0;
  time_t last_fetch = 0;  // when prices were last fetched successfully (0 = never)

  void clear() { count = 0; }

  // Add one slot; keeps the table sorted by start (the API lists newest first) and ignores duplicates.
  bool add(time_t start, float spot) {
    if (start < 0 || count >= MAX_SLOTS)
      return false;
    int i = count;
    while (i > 0 && slots[i - 1].start > start)
      i--;
    if (i > 0 && slots[i - 1].start == start) {
      slots[i - 1].spot = spot;
      return true;
    }
    memmove(&slots[i + 1], &slots[i], (count - i) * sizeof(Slot));
    slots[i] = {start, spot};
    count++;
    return true;
  }

  // Index of the slot covering t, or -1.
  int index_at(time_t t) const {
    for (int i = 0; i < count; i++)
      if (t >= slots[i].start && t < slots[i].start + SLOT_SECONDS)
        return i;
    return -1;
  }

  // Colour now; GREY when the clock isn't set or no price covers now.
  Colour colour_now(const Settings &s, time_t now) const {
    int i = index_at(now);
    if (i < 0)
      return GREY;
    return colour_for(s, total_price(s, slots[i]));
  }

  // Start of the first green slot at or after now (the current slot counts). 0 = no green in the known prices.
  time_t next_green_start(const Settings &s, time_t now) const {
    for (int i = 0; i < count; i++) {
      if (slots[i].start + SLOT_SECONDS <= now)
        continue;
      if (total_price(s, slots[i]) < s.green_below)
        return slots[i].start < now ? now : slots[i].start;
    }
    return 0;
  }

  // Latest time covered by the table (end of the last slot), 0 if empty.
  time_t known_until() const { return count ? slots[count - 1].start + SLOT_SECONDS : 0; }

  // True when the last successful fetch is older than max_age seconds (shown as a small "offline" note;
  // prices already fetched are still correct, so the colour stays as long as a slot covers now).
  bool fetch_stale(time_t now, long max_age = 6 * 3600) const {
    return last_fetch == 0 || now - last_fetch > max_age;
  }

  // Overview of the slots in [start, start + n): average, cheapest/dearest slot, quarter-hours per colour.
  struct Summary {
    int slots = 0, green = 0, yellow = 0, red = 0;
    int cheapest = -1, dearest = -1;
    float avg = 0;
  };
  Summary summarize(const Settings &s, int start, int n) const {
    Summary r;
    float sum = 0;
    for (int i = start < 0 ? 0 : start; i < start + n && i < count; i++) {
      float v = total_price(s, slots[i]);
      sum += v;
      r.slots++;
      switch (colour_for(s, v)) {
        case GREEN: r.green++; break;
        case YELLOW: r.yellow++; break;
        default: r.red++; break;
      }
      if (r.cheapest < 0 || v < total_price(s, slots[r.cheapest]))
        r.cheapest = i;
      if (r.dearest < 0 || v > total_price(s, slots[r.dearest]))
        r.dearest = i;
    }
    if (r.slots)
      r.avg = sum / r.slots;
    return r;
  }

  // Index of the cheapest slot in [start, start + n), or -1 if none.
  int cheapest_in(const Settings &s, int start, int n) const {
    int best = -1;
    for (int i = start; i < start + n && i < count; i++)
      if (i >= 0 && (best < 0 || total_price(s, slots[i]) < total_price(s, slots[best])))
        best = i;
    return best;
  }
};

// Night hours for dimming: [from, until) in local hours; wraps past midnight when from > until (22 -> 7).
// from == until means no night.
inline bool in_night(int hour, int from, int until) {
  if (from == until)
    return false;
  if (from < until)
    return hour >= from && hour < until;
  return hour >= from || hour < until;
}

// Chime when the price turns green from yellow or red (not at start-up, not after "no data").
inline bool should_chime(int prev, int now) { return now == GREEN && (prev == YELLOW || prev == RED); }

// Scrolling the chart. The chart shows `window` slots starting at now_idx + offset. Returns the offset clamped so
// the chart starts at or after the first known slot and never goes further forward than needed to show the last
// known slot (forward is never limited below 0: offset 0 = now is always allowed).
inline int clamp_offset(int now_idx, int count, int window, int offset) {
  if (now_idx < 0 || count <= 0)
    return 0;
  int max_start = count - window;
  if (max_start < now_idx)
    max_start = now_idx;
  int start = now_idx + offset;
  if (start > max_start)
    start = max_start;
  if (start < 0)
    start = 0;
  return start - now_idx;
}

}  // namespace spot
