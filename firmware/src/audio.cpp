#include "audio.h"

#include <driver/i2s.h>
#include <initBoard.h>

namespace Audio {
constexpr i2s_port_t port = I2S_NUM_0;

static uint16_t load16(const uint8_t *bytes) {
  return bytes[0] | (static_cast<uint16_t>(bytes[1]) << 8);
}

static uint32_t load32(const uint8_t *bytes) {
  return load16(bytes) | (static_cast<uint32_t>(load16(bytes + 2)) << 16);
}

static void store32(uint8_t *dst, uint32_t value) {
  for (int i = 0; i < 4; ++i) dst[i] = static_cast<uint8_t>(value >> (8 * i));
}

void beginRecording() {
  digital_write(eAmp_Gain, 1);
  // Drain DMA buffers left from idle or playback.
  int16_t unused[1280];
  size_t bytes;
  i2s_read(port, unused, sizeof(unused), &bytes, pdMS_TO_TICKS(45));
}

void endRecording() { digital_write(eAmp_Gain, 0); }

size_t record(uint8_t *wav, size_t used) {
  int16_t stereo[640];
  const size_t frames = min((MaxPcm - used) / 2, sizeof(stereo) / (2 * sizeof(int16_t)));
  if (!frames) return used;
  size_t bytes = 0;
  if (i2s_read(port, stereo, frames * 4, &bytes, pdMS_TO_TICKS(25)) != ESP_OK) return used;
  int16_t *mono = reinterpret_cast<int16_t *>(wav + HeaderSize + used);
  for (size_t i = 0; i < bytes / 4; ++i) {
    mono[i] = (static_cast<int32_t>(stereo[2 * i]) + stereo[2 * i + 1]) / 2;
  }
  return used + (bytes / 4) * sizeof(int16_t);
}

void writeHeader(uint8_t *wav, size_t pcm) {
  static const uint8_t header[] = {
    'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,1,0,
    0x80,0x3e,0,0,0x00,0x7d,0,0,2,0,16,0,'d','a','t','a',0,0,0,0,
  };
  memcpy(wav, header, sizeof(header));
  store32(wav + 4, 36 + pcm);
  store32(wav + 40, pcm);
}

void startPlayback() {
  i2s_zero_dma_buffer(port);
  digital_write(eAmp_Gain, 0);
}

void stopPlayback() { i2s_zero_dma_buffer(port); }

static bool readAudio(Stream &stream, uint8_t *out, size_t count, const std::atomic<bool> &cancel) {
  uint32_t last = millis();
  while (count && !cancel.load()) {
    int available = stream.available();
    if (available <= 0) {
      if (millis() - last > 3000) return false;
      delay(2);
      continue;
    }
    const size_t amount = min(count, static_cast<size_t>(available));
    const size_t n = stream.readBytes(out, amount);
    if (!n) return false;
    out += n;
    count -= n;
    last = millis();
  }
  return count == 0;
}

bool play(Stream &stream, size_t size, int volume, const std::atomic<bool> &cancel) {
  uint8_t header[12];
  if (size < 44 || !readAudio(stream, header, sizeof(header), cancel) ||
      memcmp(header, "RIFF", 4) || memcmp(header + 8, "WAVE", 4) || load32(header + 4) + 8U != size) return false;
  size -= sizeof(header);
  bool formatOk = false;
  uint8_t pcm[1024];
  int16_t stereo[1024];
  while (size >= 8 && !cancel.load()) {
    if (!readAudio(stream, header, 8, cancel)) return false;
    size -= 8;
    const size_t length = load32(header + 4);
    if (length > size || length + (length & 1) > size) return false;
    if (memcmp(header, "data", 4) == 0) {
      if (!formatOk || !length || length % 2) return false;
      size_t remaining = length;
      while (remaining && !cancel.load()) {
        const size_t block = min(remaining, sizeof(pcm));
        if (!readAudio(stream, pcm, block, cancel)) return false;
        for (size_t i = 0; i < block / 2; ++i) {
          const int32_t sample = static_cast<int16_t>(load16(pcm + 2 * i));
          stereo[i * 2] = stereo[i * 2 + 1] = sample * volume / 100;
        }
        size_t sent = 0;
        if (i2s_write(port, stereo, block * 2, &sent, pdMS_TO_TICKS(200)) != ESP_OK || sent != block * 2) {
          return false;
        }
        remaining -= block;
      }
      // The K10 driver queues 3 DMA buffers of 300 frames.
      for (int i = 0; i < 12 && !cancel.load(); ++i) delay(5);
      return remaining == 0 && !cancel.load();
    }

    if (memcmp(header, "fmt ", 4) == 0) {
      if (length < 16 || !readAudio(stream, pcm, 16, cancel)) return false;
      formatOk = load16(pcm) == 1 && load16(pcm + 2) == 1 && load32(pcm + 4) == 16000 &&
        load16(pcm + 12) == 2 && load16(pcm + 14) == 16;
      if (!formatOk) return false;
    }
    const size_t consumed = memcmp(header, "fmt ", 4) == 0 ? 16 : 0;
    const size_t bytes = length + (length & 1);
    for (size_t i = consumed; i < bytes;) {
      const size_t block = min(bytes - i, sizeof(pcm));
      if (!readAudio(stream, pcm, block, cancel)) return false;
      i += block;
    }
    size -= bytes;
  }
  return false;
}
}
