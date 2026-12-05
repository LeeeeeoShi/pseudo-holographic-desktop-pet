#pragma once

#include <Arduino.h>

struct Settings {
  String ssid;
  String wifiPassword;
  String endpoint;
  String token;
  int rotation = 0;
  bool mirror = false;
  int offsetY = 0;
  int volume = 65;
};

Settings loadSettings();
bool setupRequested();
void requestSetup();
bool endpointAllowed(const String &endpoint);
bool startPortal();
void pollPortal();
const String &portalName();
const String &portalPassword();
