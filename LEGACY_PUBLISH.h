#pragma once

// Keep the newest complete reading per slot during a broker outage.
// Only loop() accesses this outbox. No network I/O runs in the decoder.
struct LegacyOutbox {
  struct Reading {
    char topic[40], payload[512];
    bool retained, pending;
  } readings[9] = {};
  bool retrying = false;
  uint32_t retryAt = 0;

  void put(int slot, const char *topic, const char *payload, bool retain) {
    Reading &r = readings[slot];
    strlcpy(r.topic, topic, sizeof(r.topic));
    strlcpy(r.payload, payload, sizeof(r.payload));
    r.retained = retain;
    r.pending = true;
  }

  template<class Client, class Connect>
  void drain(Client &client, Connect connect, uint32_t now, bool collecting) {
    if (collecting || (retrying && (int32_t)(now - retryAt) < 0)) return;
    retrying = false;
    if (!client.connected() && !connect()) {
      retrying = true;
      retryAt = now + 30000;
      return;
    }
    for (Reading &r : readings) {
      if (!r.pending) continue;
      if (!client.publish(r.topic, r.payload, r.retained)) {
        client.disconnect();
        retrying = true;
        retryAt = now + 30000;
        return;
      }
      r.pending = false;
    }
  }
};
static LegacyOutbox legacyOutbox;
