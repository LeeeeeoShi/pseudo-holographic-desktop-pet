#include "audio.h"
#include "cloud.h"
#include "display.h"
#include "settings.h"

#include <Arduino.h>
#include <WiFi.h>
#include <unihiker_k10.h>

struct ButtonInput {
  bool pressed = false;
  bool candidate = false;
  uint32_t changedAt = 0;
  int update(bool sample, uint32_t now) {
    if (sample != candidate) {
      candidate = sample;
      changedAt = now;
    }
    if (candidate != pressed && now - changedAt >= 24) {
      pressed = candidate;
      return pressed ? 1 : -1;
    }
    return 0;
  }
};

static UNIHIKER_K10 board;
static Settings settings;
static Display screen;
static Stage stage = Stage::Offline;
static Mode mode = Mode::Companion;
static ButtonInput buttonA;
static ButtonInput buttonB;
static bool portal = false;
static bool connected = false;
static bool working = false;
static bool statusJob = false;
static bool accessKnown = false;
static bool workerReady = false;
static bool bLong = false;
static uint32_t bDownAt = 0;
static uint32_t nextStatusAt = 0;
static uint32_t lastButtonsAt = 0;
static uint32_t startedAt = 0;
static bool connectionTimedOut = false;
static uint32_t recordAt = 0;
static uint32_t errorAt = 0;
static uint8_t *recording;
static size_t captured;

static bool networkReady() {
  return connected && (!settings.endpoint.startsWith("https://") || time(nullptr) > 1700000000);
}

static void show(Stage next) {
  stage = next;
  screen.update(stage, mode, connected);
}

static void localError(const char *message) {
  screen.message("", message);
  errorAt = millis();
  show(Stage::Error);
}

static void startSetup() {
  portal = true;
  show(Stage::Setup);
  if (startPortal()) screen.setupCard(portalName(), portalPassword());
  else screen.message("热点开启失败", "请重启设备后再试");
}

void setup() {
  Serial.begin(115200);
  board.begin();
  settings = loadSettings();
  screen.begin(board, settings);
  if (setupRequested() || !settings.ssid.length() || !endpointAllowed(settings.endpoint) || !settings.token.length()) {
    startSetup();
    return;
  }

  recording = static_cast<uint8_t *>(ps_malloc(Audio::HeaderSize + Audio::MaxPcm));
  workerReady = startWorker(settings);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(settings.ssid.c_str(), settings.wifiPassword.c_str());
  startedAt = millis();
  show(Stage::Offline);
}

static void handleEvents() {
  if (!workerReady) return;
  static Event event;
  while (nextEvent(event)) {
    switch (event.kind) {
      case EventKind::Status:
        statusJob = false;
        accessKnown = true;
        nextStatusAt = millis() + 60000;
        screen.access(event);
        if (!working && stage == Stage::Ready) show(Stage::Ready);
        break;
      case EventKind::StatusError:
        statusJob = false;
        nextStatusAt = millis() + 12000;
        if (!accessKnown && !working && stage == Stage::Ready) localError(event.reply);
        break;
      case EventKind::Reply:
        accessKnown = true;
        if (stage == Stage::Cancelling) screen.access(event);
        else screen.turn(event);
        break;
      case EventKind::Speaking:
        if (stage != Stage::Cancelling) show(Stage::Speaking);
        break;
      case EventKind::Done: {
        const bool finished = stage == Stage::Speaking;
        working = false;
        show(networkReady() ? Stage::Ready : Stage::Offline);
        if (finished && stage == Stage::Ready) screen.celebrate();
        break;
      }
      case EventKind::Error:
        working = false;
        nextStatusAt = millis() + 12000;
        localError(event.reply);
        break;
    }
  }
}

static void sendRecording() {
  Audio::endRecording();
  if (captured < Audio::MinPcm) {
    localError("录音太短，再按住 A 说一次");
    return;
  }
  Audio::writeHeader(recording, captured);
  if (!queueJob({recording, Audio::HeaderSize + captured, mode})) {
    localError("设备正忙，再试一次");
    return;
  }
  working = true;
  show(Stage::Thinking);
}

static void handleButtons(uint32_t now) {
  if (now - lastButtonsAt < 15) return;
  lastButtonsAt = now;
  const int a = buttonA.update(digital_read(eP5_KeyA) == 0, now);
  const int b = buttonB.update(digital_read(eP11_KeyB) == 0, now);
  if (b == 1) {
    bDownAt = now;
    bLong = false;
  }
  if (buttonB.pressed && !bLong && now - bDownAt > 2200) {
    bLong = true;
    requestSetup();
  }
  if (b == -1 && !bLong && stage != Stage::Recording && !working) {
    mode = static_cast<Mode>((static_cast<int>(mode) + 1) % 3);
    switch (mode) {
      case Mode::Study: screen.message("学习模式", "说说你想弄懂什么"); break;
      case Mode::Read: screen.message("朗读模式", "按住 A 说要朗读的内容"); break;
      default: screen.clearTurn(); break;
    }
    show(networkReady() ? Stage::Ready : Stage::Offline);
    screen.celebrate();
  }

  if (a == 1 && working) {
    cancelPlayback();
    show(Stage::Cancelling);
  } else if (a == 1 && !working) {
    if (!networkReady()) localError("还没连上云端，请检查网络");
    else if (!workerReady || !recording) localError("音频初始化失败，请重启");
    else {
      captured = 0;
      recordAt = millis();
      Audio::beginRecording();
      screen.message("按住 A 保持录音", "松开后，我就能听到啦");
      show(Stage::Recording);
    }
  }
  if (a == -1 && stage == Stage::Recording) sendRecording();
}

static void checkNetwork(uint32_t now) {
  const bool online = WiFi.status() == WL_CONNECTED;
  if (online != connected) {
    connected = online;
    connectionTimedOut = false;
    startedAt = now;
    if (connected) {
      if (settings.endpoint.startsWith("https://") && !networkReady()) {
        configTime(0, 0, "ntp.aliyun.com", "pool.ntp.org");
        screen.message("已连接 Wi-Fi", "正在校准时钟");
      }
      nextStatusAt = now;
    }
    if (!working && stage != Stage::Recording) show(networkReady() ? Stage::Ready : Stage::Offline);
  }
  if (!networkReady() && !connectionTimedOut && stage == Stage::Offline && millis() - startedAt > 20000) {
    connectionTimedOut = true;
    screen.message(connected ? "设备时钟校准超时" : "Wi-Fi 连接超时",
      connected ? "请检查网络能否访问互联网" : "长按 B 重新设置");
  }
  if (networkReady() && stage == Stage::Offline) {
    screen.clearTurn();
    show(Stage::Ready);
  }
}

void loop() {
  if (portal) {
    pollPortal();
    screen.animate(Stage::Setup);
    lv_timer_handler();
    delay(8);
    return;
  }

  const uint32_t now = millis();
  checkNetwork(now);
  handleEvents();
  handleButtons(now);
  if (stage == Stage::Recording) {
    if (!networkReady()) {
      Audio::endRecording();
      localError("网络断开，录音未发送");
    } else {
      captured = Audio::record(recording, captured);
      if (captured >= Audio::MaxPcm || millis() - recordAt >= 12000) sendRecording();
    }
  }
  if (stage == Stage::Error && now - errorAt > 5500) {
    if (networkReady()) screen.clearTurn();
    show(networkReady() ? Stage::Ready : Stage::Offline);
  }
  if (workerReady && !working && !statusJob && stage == Stage::Ready && networkReady() &&
      !buttonA.pressed && static_cast<int32_t>(now - nextStatusAt) >= 0) {
    statusJob = queueJob({nullptr, 0, mode});
  }
  screen.animate(stage);
  lv_timer_handler();
  delay(3);
}
