#pragma once

#include <Arduino.h>
#include <atomic>

namespace Audio {
constexpr size_t HeaderSize = 44;
constexpr size_t MaxPcm = 32000 * 12;
constexpr size_t MinPcm = 3200;

void beginRecording();
void endRecording();
size_t record(uint8_t *wav, size_t used);
void writeHeader(uint8_t *wav, size_t pcm);
void startPlayback();
void stopPlayback();
bool play(Stream &stream, size_t size, int volume, const std::atomic<bool> &cancel);

class PlaybackSink : public Stream {
public:
  PlaybackSink(int volume, const std::atomic<bool> &cancel);
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  size_t readBytes(uint8_t *, size_t) override { return 0; }
  size_t write(uint8_t byte) override { return write(&byte, 1); }
  size_t write(const uint8_t *buf, size_t len) override;
  bool finish();

private:
  enum class Phase : uint8_t { RiffHeader, ChunkHeader, FmtChunk, SkipChunk, DataChunk, Done };

  bool fail();
  bool consumeRiff();
  bool consumeChunkHeader();
  bool consumeFmt();
  bool flushPcm(const uint8_t *buf, size_t len);

  int volume;
  const std::atomic<bool> &cancel;
  Phase phase = Phase::RiffHeader;
  bool failed = false;
  bool formatOk = false;
  bool dataDone = false;
  uint32_t totalBytes = 0;
  uint32_t riffSize = 0;
  uint32_t chunkSize = 0;
  uint32_t chunkRemaining = 0;
  uint32_t chunkPadding = 0;
  uint8_t headerBuf[16]{};
  size_t headerPos = 0;
  uint8_t pcmCarry = 0;
  bool hasCarry = false;
};
}
