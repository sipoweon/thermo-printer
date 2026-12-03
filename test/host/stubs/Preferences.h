// Ersatz für den NVS-Speicher: ein einziger Block im Arbeitsspeicher (wie Preferences::getBytes)
#pragma once
#include <cstring>
#include <vector>

#include "Arduino.h"

inline std::vector<uint8_t> g_nvsBlob;

class Preferences {
 public:
  bool begin(const char*, bool) { return true; }
  void end() {}
  size_t getBytesLength(const char*) { return g_nvsBlob.size(); }
  size_t getBytes(const char*, void* buf, size_t maxLen) {
    if (g_nvsBlob.size() > maxLen) return 0;  // wie das Original: Puffer zu klein -> nichts
    memcpy(buf, g_nvsBlob.data(), g_nvsBlob.size());
    return g_nvsBlob.size();
  }
  size_t putBytes(const char*, const void* p, size_t n) {
    g_nvsBlob.assign((const uint8_t*)p, (const uint8_t*)p + n);
    return n;
  }
};
