#pragma once

#include <Arduino.h>
#include <atomic>

class UploadStream : public Stream {
public:
  UploadStream(const uint8_t *data, size_t size, const std::atomic<bool> &cancelled)
    : cursor(data), remaining(size), cancelled(cancelled) {}

  int available() override { return !cancelled.load() && remaining ? static_cast<int>(remaining) : -1; }
  int peek() override { return available() > 0 ? *cursor : -1; }
  int read() override {
    uint8_t value;
    return readBytes(&value, 1) == 1 ? value : -1;
  }
  size_t write(uint8_t) override { return 0; }
  size_t readBytes(char *out, size_t size) override {
    return readBytes(reinterpret_cast<uint8_t *>(out), size);
  }
  size_t readBytes(uint8_t *out, size_t size) override {
    if (cancelled.load()) return 0;
    const size_t count = min(remaining, size);
    if (!count) return 0;
    memcpy(out, cursor, count);
    cursor += count;
    remaining -= count;
    return count;
  }

private:
  const uint8_t *cursor;
  size_t remaining;
  const std::atomic<bool> &cancelled;
};
