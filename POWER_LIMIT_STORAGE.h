#pragma once
#include <Preferences.h>
#include <cstdio>
#include <cstdint>

// Shared by live commands, startup and settings backup/restore. Do not import
// old "my-data" keys: they have no serial identity and may refer to reused slots.
static constexpr const char *POWER_LIMIT_NAMESPACE = "my_data";

inline bool savePowerLimit(int inverter, int value) {
  if (inverter < 0 || inverter >= 9) return false;
  char key[16];
  snprintf(key, sizeof(key), "maxPwr%d", inverter);
  Preferences limits;
  if (!limits.begin(POWER_LIMIT_NAMESPACE, false)) return false;
  const bool saved = limits.putInt(key, value) == sizeof(int32_t) &&
                     limits.getInt(key, -2) == value;
  limits.end();
  return saved;
}

// Preserve the saved target across a slot move without copying a transient
// Home Assistant target from RAM. Both old and new orders can use this key.
inline bool detachSlotLimit(int slot, const char *serial) {
  Preferences limits;
  if (!limits.begin(POWER_LIMIT_NAMESPACE, false)) return false;
  char key[16];
  snprintf(key, sizeof(key), "maxPwr%d", slot);
  bool ok = true;
  if (limits.isKey(key)) {
    int value = limits.getInt(key, -2);
    ok = value != -2 && (!serial || (limits.putInt(serial, value) == 4 &&
         limits.getInt(serial, -2) == value)) && limits.remove(key);
  }
  limits.end();
  return ok;
}

inline int loadSlotLimit(Preferences &limits, const char *key, const char *serial) {
  return limits.isKey(key) ? limits.getInt(key, -1) : limits.getInt(serial, -1);
}
