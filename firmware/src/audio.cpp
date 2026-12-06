#include "audio.h"

#include <driver/i2s.h>
#include <initBoard.h>

namespace Audio {
constexpr i2s_port_t port = I2S_NUM_0;
constexpr size_t MaxAudioBytes = 1920044;
static uint8_t playbackPcm[1024];
static int16_t playbackStereo[1024];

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
}

void stopPlayback() { i2s_zero_dma_buffer(port); }

static bool writeMonoPcmToI2S(const uint8_t *pcm, size_t bytes, int volume) {
  for (size_t i = 0; i < bytes / 2; ++i) {
    const int32_t sample = static_cast<int16_t>(load16(pcm + 2 * i));
    playbackStereo[i * 2] = playbackStereo[i * 2 + 1] = sample * volume / 100;
  }
  size_t sent = 0;
  return i2s_write(port, playbackStereo, bytes * 2, &sent, pdMS_TO_TICKS(200)) == ESP_OK && sent == bytes * 2;
}

static bool validFmtHeader(const uint8_t *fmt) {
  return load16(fmt) == 1 && load16(fmt + 2) == 1 && load32(fmt + 4) == 16000 &&
    load16(fmt + 12) == 2 && load16(fmt + 14) == 16;
}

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
  if (size < 44 || size > MaxAudioBytes || !readAudio(stream, header, sizeof(header), cancel) ||
      memcmp(header, "RIFF", 4) || memcmp(header + 8, "WAVE", 4) || load32(header + 4) + 8U != size) return false;
  size -= sizeof(header);
  bool formatOk = false;
  while (size >= 8 && !cancel.load()) {
    if (!readAudio(stream, header, 8, cancel)) return false;
    size -= 8;
    const size_t length = load32(header + 4);
    if (length > size || length + (length & 1) > size) return false;
    if (memcmp(header, "data", 4) == 0) {
      if (!formatOk || !length || length % 2) return false;
      size_t remaining = length;
      while (remaining && !cancel.load()) {
        const size_t block = min(remaining, sizeof(playbackPcm));
        if (!readAudio(stream, playbackPcm, block, cancel)) return false;
        if (!writeMonoPcmToI2S(playbackPcm, block, volume)) return false;
        remaining -= block;
      }
      // The K10 driver queues 3 DMA buffers of 300 frames.
      for (int i = 0; i < 12 && !cancel.load(); ++i) delay(5);
      return remaining == 0 && !cancel.load();
    }

    if (memcmp(header, "fmt ", 4) == 0) {
      if (length < 16 || !readAudio(stream, playbackPcm, 16, cancel)) return false;
      formatOk = validFmtHeader(playbackPcm);
      if (!formatOk) return false;
    }
    const size_t consumed = memcmp(header, "fmt ", 4) == 0 ? 16 : 0;
    const size_t bytes = length + (length & 1);
    for (size_t i = consumed; i < bytes;) {
      const size_t block = min(bytes - i, sizeof(playbackPcm));
      if (!readAudio(stream, playbackPcm, block, cancel)) return false;
      i += block;
    }
    size -= bytes;
  }
  return false;
}

PlaybackSink::PlaybackSink(int volume, const std::atomic<bool> &cancel)
  : volume(volume), cancel(cancel) {}

bool PlaybackSink::fail() {
  failed = true;
  return false;
}

bool PlaybackSink::consumeRiff() {
  if (memcmp(headerBuf, "RIFF", 4) != 0 || memcmp(headerBuf + 8, "WAVE", 4) != 0) return fail();
  riffSize = load32(headerBuf + 4);
  if (riffSize < 36 || riffSize > MaxAudioBytes - 8) return fail();
  headerPos = 0;
  phase = Phase::ChunkHeader;
  return true;
}

bool PlaybackSink::consumeChunkHeader() {
  chunkSize = load32(headerBuf + 4);
  headerPos = 0;
  const uint32_t maxChunk = (riffSize + 8) - totalBytes;
  const uint32_t padded = chunkSize + (chunkSize & 1U);
  if (chunkSize > maxChunk || padded > maxChunk) return fail();
  if (memcmp(headerBuf, "fmt ", 4) == 0) {
    if (formatOk || chunkSize < 16) return fail();
    chunkRemaining = 16;
    chunkPadding = padded - 16;
    phase = Phase::FmtChunk;
    return true;
  }
  if (memcmp(headerBuf, "data", 4) == 0) {
    if (!formatOk || dataDone || !chunkSize || (chunkSize % 2)) return fail();
    chunkRemaining = chunkSize;
    chunkPadding = padded - chunkSize;
    hasCarry = false;
    phase = Phase::DataChunk;
    return true;
  }
  chunkRemaining = 0;
  chunkPadding = padded;
  if (chunkPadding) {
    phase = Phase::SkipChunk;
  } else {
    phase = totalBytes == riffSize + 8 ? Phase::Done : Phase::ChunkHeader;
  }
  return true;
}

bool PlaybackSink::consumeFmt() {
  formatOk = validFmtHeader(headerBuf);
  if (!formatOk) return fail();
  headerPos = 0;
  if (chunkPadding) {
    phase = Phase::SkipChunk;
  } else {
    phase = totalBytes == riffSize + 8 ? Phase::Done : Phase::ChunkHeader;
  }
  return true;
}

bool PlaybackSink::flushPcm(const uint8_t *buf, size_t len) {
  while (len) {
    if (cancel.load()) return fail();
    size_t pos = 0;
    if (hasCarry) {
      playbackPcm[0] = pcmCarry;
      playbackPcm[1] = buf[0];
      pos = 2;
      buf += 1;
      len -= 1;
      hasCarry = false;
    }
    const size_t take = min(len, sizeof(playbackPcm) - pos);
    if (take) {
      memcpy(playbackPcm + pos, buf, take);
      buf += take;
      len -= take;
      pos += take;
    }
    if (pos & 1U) {
      pcmCarry = playbackPcm[--pos];
      hasCarry = true;
    }
    if (pos && !writeMonoPcmToI2S(playbackPcm, pos, volume)) return fail();
  }
  return true;
}

size_t PlaybackSink::write(const uint8_t *buf, size_t len) {
  if (!len) return 0;
  if (failed || cancel.load() || !buf || len > MaxAudioBytes - totalBytes) {
    fail();
    return 0;
  }
  size_t offset = 0;
  while (offset < len) {
    if (cancel.load() || (phase != Phase::RiffHeader && totalBytes >= riffSize + 8)) {
      fail();
      return 0;
    }
    switch (phase) {
      case Phase::RiffHeader: {
        const size_t take = min(len - offset, size_t{12} - headerPos);
        memcpy(headerBuf + headerPos, buf + offset, take);
        headerPos += take;
        offset += take;
        totalBytes += static_cast<uint32_t>(take);
        if (headerPos == 12 && !consumeRiff()) return 0;
        break;
      }
      case Phase::ChunkHeader: {
        const size_t take = min(min(len - offset, size_t{8} - headerPos),
          static_cast<size_t>(riffSize + 8 - totalBytes));
        memcpy(headerBuf + headerPos, buf + offset, take);
        headerPos += take;
        offset += take;
        totalBytes += static_cast<uint32_t>(take);
        if (headerPos == 8 && !consumeChunkHeader()) return 0;
        break;
      }
      case Phase::FmtChunk: {
        const size_t take = min(len - offset, size_t{16} - headerPos);
        memcpy(headerBuf + headerPos, buf + offset, take);
        headerPos += take;
        offset += take;
        totalBytes += static_cast<uint32_t>(take);
        if (headerPos == 16 && !consumeFmt()) return 0;
        break;
      }
      case Phase::SkipChunk: {
        const size_t take = min(len - offset, static_cast<size_t>(chunkPadding));
        offset += take;
        totalBytes += static_cast<uint32_t>(take);
        chunkPadding -= static_cast<uint32_t>(take);
        if (!chunkPadding) {
          phase = totalBytes == riffSize + 8 ? Phase::Done : Phase::ChunkHeader;
        }
        break;
      }
      case Phase::DataChunk: {
        const size_t take = min(len - offset, static_cast<size_t>(chunkRemaining));
        if (!flushPcm(buf + offset, take)) return 0;
        offset += take;
        totalBytes += static_cast<uint32_t>(take);
        chunkRemaining -= static_cast<uint32_t>(take);
        if (!chunkRemaining) {
          if (hasCarry) {
            fail();
            return 0;
          }
          dataDone = true;
          if (chunkPadding) {
            phase = Phase::SkipChunk;
          } else {
            phase = totalBytes == riffSize + 8 ? Phase::Done : Phase::ChunkHeader;
          }
        }
        break;
      }
      case Phase::Done:
        fail();
        return 0;
    }
  }
  return len;
}

bool PlaybackSink::finish() {
  if (failed || cancel.load() || phase != Phase::Done || !formatOk || !dataDone || hasCarry) return false;
  if (totalBytes != riffSize + 8) return false;
  for (int i = 0; i < 12 && !cancel.load(); ++i) delay(5);
  return !cancel.load();
}
}
