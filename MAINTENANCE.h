#pragma once
#include <cstring>
#include <memory>
#include <mutex>

// AsyncTCP must stay available to receive packets and handle disconnects.
// Keep at most one paused request. The loop services it between radio jobs.
enum class MaintenanceJob { Save, Restore, Firmware };
class Maintenance {
  std::mutex guard;
  AsyncWebServerRequestPtr pending;
  MaintenanceJob job{};
  uint32_t queuedAt = 0, preparedAt = 0;
  char ticket[17]{};
  bool active = false;

  void release() {
    ticket[0] = 0;
    active = false;
    operations.finish();
  }
  void expire() {
    if (ticket[0] && uint32_t(millis() - preparedAt) >= 15000) release();
  }
public:
  bool enqueue(AsyncWebServerRequest *r, MaintenanceJob next) {
    std::lock_guard<std::mutex> lock(guard);
    expire();
    if (active || !pending.expired()) return false;
    job = next;
    queuedAt = millis();
    pending = r->pause();
    return true;
  }

  // Called with stateMutex held. A pending command gets to finish first.
  std::shared_ptr<AsyncWebServerRequest> next(MaintenanceJob &kind, bool &timeout) {
    std::lock_guard<std::mutex> lock(guard);
    expire();
    auto r = pending.lock();
    if (!r) return {};
    timeout = uint32_t(millis() - queuedAt) >= 30000;
    if (!timeout) {
      if (!operations.reserve()) return {};
      active = true;
    }
    pending.reset();
    kind = job;
    return r;
  }

  // Carry the reservation from the checkpoint to the first upload chunk.
  void prepare(const char (&id)[17]) {
    std::lock_guard<std::mutex> lock(guard);
    preparedAt = millis();
    memcpy(ticket, id, sizeof(ticket));
  }
  bool take(const String &id) {
    std::lock_guard<std::mutex> lock(guard);
    expire();
    if (id.isEmpty() || id != ticket) return false;
    ticket[0] = 0;
    return true;
  }
  bool direct() {
    std::lock_guard<std::mutex> lock(guard);
    expire();
    if (active || !pending.expired() || pollWaiting || !operations.reserve()) return false;
    active = true;
    return true;
  }
  void finish() {
    std::lock_guard<std::mutex> lock(guard);
    release();
  }
};
static Maintenance maintenance;
