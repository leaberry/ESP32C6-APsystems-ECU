#pragma once

// SPIFFS cannot rename over a live file. Recover the prior version if
// power failed between the two renames. Call before opening a managed file.
inline bool recoverFile(const String &path) {
  const String old = path + ".old";
  if (!SPIFFS.exists(old)) return true;
  if (SPIFFS.exists(path)) return SPIFFS.remove(old);
  return SPIFFS.rename(old, path);
}

inline bool activateFile(const String &path, const String &staged) {
  if (!recoverFile(path)) return false;
  const String old = path + ".old";
  const bool replacing = SPIFFS.exists(path);
  if (replacing && !SPIFFS.rename(path, old)) return false;
  if (!SPIFFS.rename(staged, path)) {
    if (replacing) SPIFFS.rename(old, path);
    return false;
  }
  if (replacing) SPIFFS.remove(old);
  return true;
}

inline bool replaceBytes(const String &path, const uint8_t *data, size_t size) {
  const String staged = path + ".new";
  if (!size || !recoverFile(path) || !settingsWriteBytes(staged.c_str(), data, size))
    return false;
  return activateFile(path, staged);
}

inline bool replaceJson(const String &path, const JsonDocument &doc) {
  if (doc.overflowed()) return false;
  String text;
  const size_t size = measureJson(doc);
  if (!size || serializeJson(doc, text) != size || text.length() != size) return false;
  return replaceBytes(path, reinterpret_cast<const uint8_t *>(text.c_str()), size);
}
