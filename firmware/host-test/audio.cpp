#include "audio.h"
#include "upload_stream.h"

#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

static uint32_t ticks = 0;
static int amplifier = -1;
static unsigned clears = 0;
static std::vector<int16_t> recorded;
static std::vector<int16_t> played;

uint32_t millis() { return ticks; }
void delay(uint32_t elapsed) { ticks += elapsed; }
void digital_write(int, int value) { amplifier = value; }

int i2s_read(int, void *out, size_t size, size_t *received, unsigned) {
  *received = recorded.size() * sizeof(int16_t);
  assert(*received <= size);
  if (*received) memcpy(out, recorded.data(), *received);
  return 0;
}

int i2s_write(int, const void *in, size_t size, size_t *written, unsigned) {
  auto *samples = static_cast<const int16_t *>(in);
  played.insert(played.end(), samples, samples + size / sizeof(int16_t));
  *written = size;
  return 0;
}

int i2s_zero_dma_buffer(int) { return ++clears, 0; }

struct MemoryStream : Stream {
  explicit MemoryStream(const std::vector<uint8_t> &input) : data(input) {}
  const std::vector<uint8_t> &data;
  size_t offset = 0;

  int available() override { return static_cast<int>(min(data.size() - offset, size_t{31})); }
  size_t readBytes(uint8_t *out, size_t count) override {
    const auto length = min(count, data.size() - offset);
    memcpy(out, data.data() + offset, length);
    offset += length;
    return length;
  }
};

int main(int argc, char **argv) {
  using namespace Audio;
  alignas(4) uint8_t wav[HeaderSize + 16]{};
  recorded = {20000, 10000, -30000, -10000};
  beginRecording();
  assert(amplifier == 1);
  const size_t bytes = record(wav, 0);
  assert(bytes == 4);
  writeHeader(wav, bytes);
  endRecording();
  assert(amplifier == 0 && wav[24] == 0x80 && wav[25] == 0x3e);

  std::vector<uint8_t> data(wav, wav + HeaderSize + bytes);
  MemoryStream mono(data);
  std::atomic<bool> cancel{false};
  startPlayback();
  assert(play(mono, data.size(), 50, cancel));
  stopPlayback();
  assert((played == std::vector<int16_t>{7500, 7500, -10000, -10000}));
  assert(clears == 2);

  // Normal cancellation, truncated transport, wrong sample rate, and genuine demo files.
  cancel.store(true);
  MemoryStream halted(data);
  assert(!play(halted, data.size(), 50, cancel) && halted.offset == 0);
  cancel.store(false);
  auto truncated = data;
  truncated.pop_back();
  MemoryStream shortBody(truncated);
  assert(!play(shortBody, data.size(), 50, cancel));
  auto badRate = data;
  badRate[24] = 1;
  MemoryStream wrongRate(badRate);
  assert(!play(wrongRate, badRate.size(), 50, cancel));

  for (int i = 1; i < argc; ++i) {
    std::ifstream input(argv[i], std::ios::binary);
    assert(input.good());
    const std::vector<uint8_t> fixture{
      std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>(),
    };
    played.clear();
    MemoryStream demo(fixture);
    assert(play(demo, fixture.size(), 65, cancel) && !played.empty());
    for (size_t j = 0; j + 1 < played.size(); j += 2) assert(played[j] == played[j + 1]);
    const std::vector<int16_t> expected = played;

    // Also decode the same fixture via PlaybackSink in odd 13-byte chunks.
    played.clear();
    PlaybackSink sink(65, cancel);
    for (size_t pos = 0; pos < fixture.size(); pos += 13) {
      const size_t n = min(size_t{13}, fixture.size() - pos);
      assert(sink.write(fixture.data() + pos, n) == n);
    }
    assert(sink.finish() && played == expected);
  }

  // PlaybackSink handles odd chunk splits on synthetic data, cancellation, truncation, and bad sample rates.
  {
    played.clear();
    PlaybackSink sink(50, cancel);
    for (size_t pos = 0; pos < data.size(); pos += 3) {
      const size_t n = min(size_t{3}, data.size() - pos);
      assert(sink.write(data.data() + pos, n) == n);
    }
    assert(sink.finish() && (played == std::vector<int16_t>{7500, 7500, -10000, -10000}));

    cancel.store(true);
    PlaybackSink cancelledSink(50, cancel);
    assert(cancelledSink.write(data.data(), data.size()) == 0);
    assert(!cancelledSink.finish());
    cancel.store(false);

    PlaybackSink truncatedSink(50, cancel);
    assert(truncatedSink.write(data.data(), data.size() - 1) == data.size() - 1);
    assert(!truncatedSink.finish());

    PlaybackSink badRateSink(50, cancel);
    assert(badRateSink.write(badRate.data(), badRate.size()) == 0);
    assert(!badRateSink.finish());
  }
  std::vector<uint8_t> longWav(HeaderSize + MaxPcm);
  for (size_t i = 0; i < longWav.size(); ++i) longWav[i] = i % 251;
  UploadStream upload(longWav.data(), longWav.size(), cancel);
  std::vector<uint8_t> sent;
  uint8_t chunk[1460];  // DFRobot's HTTPClient stream buffer.
  while (upload.available() > 0) {
    const size_t count = upload.readBytes(chunk, sizeof(chunk));
    assert(count > 0 && count <= sizeof(chunk));
    sent.insert(sent.end(), chunk, chunk + count);
  }
  assert(sent == longWav && upload.read() == -1);
  UploadStream interrupted(longWav.data(), longWav.size(), cancel);
  assert(interrupted.readBytes(chunk, sizeof(chunk)) == sizeof(chunk));
  cancel.store(true);
  assert(interrupted.available() == -1 && interrupted.readBytes(chunk, sizeof(chunk)) == 0);
  std::cout << "K10 checks passed: recording, chunked TLS request body, WAV playback, cancellation and demo clips\n";
}
