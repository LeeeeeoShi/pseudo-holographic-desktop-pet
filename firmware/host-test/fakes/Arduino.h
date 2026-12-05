#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

using std::min;

uint32_t millis();
void delay(uint32_t ticks);

struct Stream {
  virtual ~Stream() = default;
  virtual int available() = 0;
  virtual int read() { return -1; }
  virtual int peek() { return -1; }
  virtual size_t write(uint8_t) { return 0; }
  virtual size_t write(const uint8_t *buf, size_t size) {
    size_t n = 0;
    while (size--) {
      if (write(*buf++)) ++n;
      else break;
    }
    return n;
  }
  virtual size_t readBytes(char *out, size_t count) { return readBytes(reinterpret_cast<uint8_t *>(out), count); }
  virtual size_t readBytes(uint8_t *out, size_t count) = 0;
};
