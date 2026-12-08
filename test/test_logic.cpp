// Laptop tests for spot_price_logic.h:  g++ -std=c++17 -Wall -o /tmp/test_logic test/test_logic.cpp && /tmp/test_logic
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../spot_price_logic.h"

using namespace spot;

static int failures = 0;
#define CHECK(cond)                                                \
  do {                                                             \
    if (!(cond)) {                                                 \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
      failures++;                                                  \
    }                                                              \
  } while (0)

static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

int main() {
  // ISO parsing
  CHECK(parse_iso_utc("1970-01-01T00:00:00.000Z") == 0);
  CHECK(parse_iso_utc("2026-11-18T22:45:00.000Z") == 1795041900);
  CHECK(parse_iso_utc("2028-02-29T12:00:00Z") == 1835438400);
  CHECK(parse_iso_utc("garbage") == -1);
  CHECK(parse_iso_utc(nullptr) == -1);

  // Colour limits: green < 10 <= yellow < 20 <= red
  Settings s;
  CHECK(colour_for(s, 9.99f) == GREEN);
  CHECK(colour_for(s, 10.0f) == YELLOW);
  CHECK(colour_for(s, 19.99f) == YELLOW);
  CHECK(colour_for(s, 20.0f) == RED);
  CHECK(colour_for(s, -3.0f) == GREEN);

  // Total = spot + margin
  time_t d0 = parse_iso_utc("2026-11-18T00:00:00Z");
  Slot day_slot{d0 + 10 * 3600, 5.0f};
  CHECK(near(total_price(s, day_slot), 5.0f + s.margin));

  // Table: added newest first (as the API lists them), stored sorted, duplicates replaced
  PriceTable t;
  time_t base = d0 + 10 * 3600;  // total = spot + 0.49
  float spots[] = {15.0f, 15.0f, 20.0f, 8.0f, 9.0f};  // totals 15.49, 15.49, 20.49, 8.49, 9.49
  for (int i = 4; i >= 0; i--)
    CHECK(t.add(base + i * SLOT_SECONDS, spots[i]));
  CHECK(t.count == 5);
  for (int i = 1; i < t.count; i++)
    CHECK(t.slots[i - 1].start < t.slots[i].start);
  CHECK(t.add(base, 15.0f) && t.count == 5);
  CHECK(!t.add(-1, 1.0f));

  CHECK(t.index_at(base - 1) == -1);
  CHECK(t.index_at(base) == 0);
  CHECK(t.index_at(base + SLOT_SECONDS - 1) == 0);
  CHECK(t.index_at(base + 4 * SLOT_SECONDS + 899) == 4);
  CHECK(t.index_at(base + 5 * SLOT_SECONDS) == -1);
  CHECK(t.known_until() == base + 5 * SLOT_SECONDS);

  // Colour now, and grey when no price covers now
  CHECK(t.colour_now(s, base + 60) == YELLOW);
  CHECK(t.colour_now(s, base + 2 * SLOT_SECONDS) == RED);
  CHECK(t.colour_now(s, base + 3 * SLOT_SECONDS) == GREEN);
  CHECK(t.colour_now(s, base - 60) == GREY);
  CHECK(t.colour_now(s, base + 5 * SLOT_SECONDS) == GREY);
  CHECK(t.colour_now(s, 0) == GREY);
  PriceTable empty;
  CHECK(empty.colour_now(s, base) == GREY);

  // Next green: from the first slot -> slot 3; while in slot 3 -> now; after the last -> none
  CHECK(t.next_green_start(s, base + 10) == base + 3 * SLOT_SECONDS);
  CHECK(t.next_green_start(s, base + 3 * SLOT_SECONDS + 100) == base + 3 * SLOT_SECONDS + 100);
  CHECK(t.next_green_start(s, base + 5 * SLOT_SECONDS) == 0);
  s.green_below = 5.0f;  // nothing is green any more
  CHECK(t.next_green_start(s, base) == 0);
  s.green_below = 10.0f;

  // Fetch staleness
  CHECK(t.fetch_stale(base));  // never fetched
  t.last_fetch = base;
  CHECK(!t.fetch_stale(base + 6 * 3600));
  CHECK(t.fetch_stale(base + 6 * 3600 + 1));

  // Table full
  PriceTable full;
  for (int i = 0; i < MAX_SLOTS; i++)
    full.add(base + i * SLOT_SECONDS, 1.0f);
  CHECK(full.count == MAX_SLOTS);
  CHECK(!full.add(base + MAX_SLOTS * SLOT_SECONDS, 1.0f));

  // Cheapest slot in a range (totals 15.49, 15.49, 20.49, 8.49, 9.49)
  CHECK(t.cheapest_in(s, 0, 5) == 3);
  CHECK(t.cheapest_in(s, 0, 3) == 0);
  CHECK(t.cheapest_in(s, 4, 10) == 4);
  CHECK(t.cheapest_in(s, 5, 10) == -1);
  CHECK(empty.cheapest_in(s, 0, 48) == -1);

  // Summary (totals 15.49, 15.49, 20.49, 8.49, 9.49)
  {
    PriceTable::Summary r = t.summarize(s, 0, 192);
    CHECK(r.slots == 5 && r.green == 2 && r.yellow == 2 && r.red == 1);
    CHECK(r.cheapest == 3 && r.dearest == 2);
    CHECK(near(r.avg, (15.49f * 2 + 20.49f + 8.49f + 9.49f) / 5));
    PriceTable::Summary e = empty.summarize(s, 0, 192);
    CHECK(e.slots == 0 && e.cheapest == -1 && e.dearest == -1 && e.avg == 0);
  }

  // Scroll clamping: 192 slots (48 h), window 48, now at slot 70
  CHECK(clamp_offset(70, 192, 48, 0) == 0);
  CHECK(clamp_offset(70, 192, 48, 24) == 24);
  CHECK(clamp_offset(70, 192, 48, 96) == 74);    // last window starts at 144
  CHECK(clamp_offset(70, 192, 48, -24) == -24);
  CHECK(clamp_offset(70, 192, 48, -96) == -70);  // can't go before the first slot
  // Before tomorrow's prices: 96 slots, now at 80 -> fewer than 48 left, forward stays at now
  CHECK(clamp_offset(80, 96, 48, 24) == 0);
  CHECK(clamp_offset(80, 96, 48, -24) == -24);
  // No data
  CHECK(clamp_offset(-1, 0, 48, 24) == 0);
  CHECK(clamp_offset(-1, 192, 48, -24) == 0);

  // Night hours
  CHECK(in_night(22, 22, 7) && in_night(23, 22, 7) && in_night(0, 22, 7) && in_night(6, 22, 7));
  CHECK(!in_night(7, 22, 7) && !in_night(12, 22, 7) && !in_night(21, 22, 7));
  CHECK(in_night(1, 0, 6) && !in_night(6, 0, 6) && !in_night(23, 0, 6));
  CHECK(!in_night(3, 5, 5));

  // Chime
  CHECK(should_chime(YELLOW, GREEN) && should_chime(RED, GREEN));
  CHECK(!should_chime(GREEN, GREEN) && !should_chime(GREY, GREEN) && !should_chime(-1, GREEN));
  CHECK(!should_chime(GREEN, YELLOW) && !should_chime(YELLOW, RED));

  if (failures) {
    printf("%d check(s) failed\n", failures);
    return 1;
  }
  printf("all tests passed\n");
  return 0;
}
