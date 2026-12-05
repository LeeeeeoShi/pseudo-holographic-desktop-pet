#pragma once

#include "cloud.h"
#include "pet_atlas.h"
#include <unihiker_k10.h>

enum class Stage : uint8_t { Ready, Offline, Recording, Thinking, Speaking, Cancelling, Error, Setup };

class Display {
public:
  void begin(UNIHIKER_K10 &board, const Settings &settings);
  void update(Stage stage, Mode mode, bool connected);
  void animate(Stage stage);
  void celebrate();
  void access(const Event &event);
  void turn(const Event &event);
  void message(const char *a, const char *b);
  void clearTurn();
  void setupCard(const String &name, const String &password);

private:
  void paintFrame(uint8_t index);
  void playOnce(PetAtlas::Clip clip);

  lv_obj_t *top = nullptr;
  lv_obj_t *network = nullptr;
  lv_obj_t *status = nullptr;
  lv_obj_t *user = nullptr;
  lv_obj_t *reply = nullptr;
  lv_obj_t *art = nullptr;
  lv_obj_t *meter[5]{};
  uint16_t *pixels = nullptr;
  bool mirror = false;
  PetAtlas::Clip clip = PetAtlas::Clip::Idle;
  PetAtlas::Clip gesture = PetAtlas::Clip::Wave;
  bool gesturing = true;
  bool restart = true;
  int shownFrame = -1;
  uint32_t clipStart = 0;
  int offset = 0;
  int remaining = -1;
  bool demo = false;
  String plan;
  String mood;
  uint32_t frameAt = 0;
};
