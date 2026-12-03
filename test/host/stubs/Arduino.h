// Minimaler Ersatz für Arduino.h, nur was settings.* auf dem PC braucht
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

inline uint32_t millis() { return 100000; }

class String {
 public:
  String() {}
  String(const char* c) : s_(c ? c : "") {}
  String(int v) : s_(std::to_string(v)) {}
  friend String operator+(const char* a, const String& b) { return String((std::string(a) + b.s_).c_str()); }
  const char* c_str() const { return s_.c_str(); }

 private:
  std::string s_;
};
