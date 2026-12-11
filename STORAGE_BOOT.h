#pragma once
#include <stddef.h>
#include <stdint.h>

template<class Reader>
bool blankStorage(size_t size, Reader read) {
  if (!size) return false;
  uint8_t bytes[512];
  for (size_t pos = 0; pos < size; pos += sizeof(bytes)) {
    size_t n = size - pos < sizeof(bytes) ? size - pos : sizeof(bytes);
    if (!read(pos, bytes, n)) return false;
    for (size_t i = 0; i < n; ++i) if (bytes[i] != 0xff) return false;
  }
  return true;
}
