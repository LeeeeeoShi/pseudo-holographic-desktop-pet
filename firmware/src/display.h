#pragma once

#include "cloud.h"
#include <unihiker_k10.h>

enum class Stage : uint8_t { Ready, Offline, Recording, Thinking, Speaking, Cancelling, Error, Setup };

class Display {
public:
  void begin(UNIHIKER_K10 &board, const Settings &settings);
  void update(Stage stage, Mode mode, bool connected);
  void animate(Stage stage);
  void access(const Event &event);
  void turn(const Event &event);
  void message(const char *a, const char *b);
  void clearTurn();
  void setupCard(const String &name, const String &password);

private:
  lv_obj_t *top = nullptr;
  lv_obj_t *network = nullptr;
  lv_obj_t *status = nullptr;
  lv_obj_t *user = nullptr;
  lv_obj_t *reply = nullptr;
  lv_obj_t *art = nullptr;
  lv_obj_t *meter[5]{};
  lv_img_dsc_t photo{};
  uint8_t *mirrored = nullptr;
  int offset = 0;
  int remaining = -1;
  bool demo = false;
  String plan;
  String mood;
  uint32_t frameAt = 0;
};
