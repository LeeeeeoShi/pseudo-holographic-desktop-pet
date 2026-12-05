#pragma once

#include "settings.h"
#include <atomic>

enum class Mode : uint8_t { Companion, Study, Read };
enum class EventKind : uint8_t { Status, StatusError, Reply, Speaking, Done, Error };

struct Event {
  Event(EventKind value = EventKind::Done) : kind(value) {}
  EventKind kind;
  int remaining = -1;
  bool demo = false;
  char plan[32]{};
  char input[1281]{};
  char reply[1056]{};
  char mood[12]{};
};

struct Job {
  const uint8_t *wav;
  size_t size;
  Mode mode;
};

const char *modeName(Mode mode);
bool startWorker(const Settings &settings);
bool queueJob(Job job);
bool nextEvent(Event &event);
void cancelPlayback();
