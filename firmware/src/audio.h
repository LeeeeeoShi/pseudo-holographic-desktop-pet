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
}
