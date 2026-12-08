// Price download in a background FreeRTOS task, so the screen and touch keep working while it runs
// (the https handshake and download take ~10 s on the ESP32).
//
// The task fills spot::spare; the main loop sees fetch_state == DONE and swaps it in (see spot-price-display.yaml).
// spot::current is only ever touched by the main loop, spot::spare only by the task while RUNNING.
#pragma once

#include <atomic>
#include <string>

#include <ArduinoJson.h>
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "spot_state.h"

namespace spot {

enum FetchState { FETCH_IDLE, FETCH_RUNNING, FETCH_DONE, FETCH_FAILED };
inline std::atomic<int> fetch_state{FETCH_IDLE};

inline void fetch_task(void *arg) {
  static const char *TAG = "prices";
  const char *url = static_cast<const char *>(arg);
  bool ok = false;
  std::string body;
  ESP_LOGD(TAG, "free heap %u, largest block %u", (unsigned) heap_caps_get_free_size(MALLOC_CAP_8BIT),
           (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));

  esp_http_client_config_t cfg = {};
  cfg.url = url;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.timeout_ms = 15000;
  esp_http_client_handle_t c = esp_http_client_init(&cfg);
  if (c != nullptr && esp_http_client_open(c, 0) == ESP_OK) {
    // Allocate the body only after the TLS handshake, which needs the memory more.
    int64_t len = esp_http_client_fetch_headers(c);
    if (len > 0 && len < 48 * 1024)
      body.reserve((size_t) len);
    int status = esp_http_client_get_status_code(c);
    char buf[1024];
    int n;
    while ((n = esp_http_client_read(c, buf, sizeof(buf))) > 0 && body.size() < 48 * 1024)
      body.append(buf, n);
    if (status != 200) {
      ESP_LOGW(TAG, "HTTP %d", status);
    } else {
      JsonDocument doc;
      DeserializationError err = deserializeJson(doc, body);
      if (err) {
        ESP_LOGW(TAG, "JSON: %s", err.c_str());
      } else {
        PriceTable *tmp = spare;
        tmp->clear();
        for (JsonObject p : doc["prices"].as<JsonArray>()) {
          const char *start = p["startDate"];
          if (start == nullptr || !p["price"].is<float>())
            continue;
          tmp->add(parse_iso_utc(start), p["price"].as<float>());
        }
        ok = tmp->count > 0;
        if (!ok)
          ESP_LOGW(TAG, "no prices in the response");
      }
    }
  } else {
    ESP_LOGW(TAG, "could not connect");
  }
  if (c != nullptr)
    esp_http_client_cleanup(c);
  fetch_state = ok ? FETCH_DONE : FETCH_FAILED;
  vTaskDelete(nullptr);
}

// Start a download unless one is running or waiting to be picked up. The url must stay valid (a literal).
inline bool start_fetch(const char *url) {
  int idle = FETCH_IDLE;
  if (!fetch_state.compare_exchange_strong(idle, FETCH_RUNNING))
    return false;
  if (xTaskCreate(fetch_task, "spot_fetch", 10240, (void *) url, 1, nullptr) != pdPASS) {
    fetch_state = FETCH_IDLE;
    return false;
  }
  return true;
}

}  // namespace spot
