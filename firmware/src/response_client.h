#pragma once

#include <Arduino.h>
#include <atomic>

class ResponseDeadline {
public:
  void start(uint32_t maxMs, const std::atomic<bool> *cancel) {
    startedAt = lastRead = millis();
    limit = maxMs;
    cancellation = cancel;
    aborted = false;
  }

  void progress() { if (limit) lastRead = millis(); }

  bool allowsRead() {
    if (!limit) return true;
    const uint32_t now = millis();
    if ((cancellation && cancellation->load()) || now - lastRead >= 3000 || now - startedAt >= limit) {
      aborted = true;
    }
    return !aborted;
  }

  bool interrupted() const { return aborted; }

private:
  uint32_t startedAt = 0;
  uint32_t lastRead = 0;
  uint32_t limit = 0;
  const std::atomic<bool> *cancellation = nullptr;
  bool aborted = false;
};

template<typename ClientType>
class ResponseClient : public ClientType {
public:
  explicit ResponseClient(ResponseDeadline &deadline) : deadline(deadline) {}

  int available() override { return canRead() ? ClientType::available() : 0; }
  uint8_t connected() override { return canRead() ? ClientType::connected() : 0; }

  int read() override {
    if (!canRead()) return -1;
    const int value = ClientType::read();
    if (value >= 0) deadline.progress();
    return value;
  }

  int read(uint8_t *bytes, size_t len) override {
    if (!canRead()) return -1;
    const int count = ClientType::read(bytes, len);
    if (count > 0) deadline.progress();
    return count;
  }

private:
  bool canRead() {
    if (deadline.allowsRead()) return true;
    if (!stopped) {
      stopped = true;
      ClientType::stop();
    }
    return false;
  }

  ResponseDeadline &deadline;
  bool stopped = false;
};
