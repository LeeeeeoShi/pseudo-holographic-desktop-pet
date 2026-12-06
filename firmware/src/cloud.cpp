#include "cloud.h"

#include "audio.h"
#include "response_client.h"
#include "upload_stream.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

extern const char caCertificate[] asm("_binary_certs_isrg_root_x1_pem_start");

static const Settings *config;
static QueueHandle_t jobs;
static QueueHandle_t updates;
static std::atomic<bool> cancelled{false};

const char *modeName(Mode mode) {
  switch (mode) {
    case Mode::Study: return "study";
    case Mode::Read: return "read";
    default: return "companion";
  }
}

static void emit(const Event &event) {
  xQueueSend(updates, &event, portMAX_DELAY);
}

static void error(const char *message, EventKind kind = EventKind::Error) {
  Event event{kind};
  strlcpy(event.reply, message, sizeof(event.reply));
  emit(event);
}

static const char *errorText(int status, const String &code) {
  if (status == 401) return "设备密钥无效，长按 B 重新配对";
  if (code == "quota_exceeded") return "本月云端额度已用完";
  if (status == 429) return "桌宠正忙，稍后再试";
  if (code == "asr_unavailable") return "语音识别暂不可用";
  if (code == "chat_unavailable") return "对话模型暂不可用";
  if (code == "tts_unavailable") return "语音合成暂不可用";
  if (code == "no_speech") return "没听清，再说一遍吧";
  if (status < 0) return "连接失败，请检查 Wi-Fi 和服务地址";
  return "云服务暂时没响应，稍后再试";
}

static bool connect(HTTPClient &http, WiFiClient &plain, WiFiClientSecure &tls,
                    const String &path, int timeoutMs) {
  if (WiFi.status() != WL_CONNECTED) return false;
  const bool secure = config->endpoint.startsWith("https://");
  if (secure && time(nullptr) < 1700000000) return false;
  tls.setCACert(caCertificate);
  tls.setHandshakeTimeout(6);
  WiFiClient &client = secure ? static_cast<WiFiClient &>(tls) : plain;
  http.setConnectTimeout(6000);
  http.setTimeout(timeoutMs);
  http.setReuse(false);
  if (!http.begin(client, config->endpoint + path)) return false;
  http.addHeader("Authorization", String("Bearer ") + config->token);
  return true;
}

class BoundedStringStream : public Stream {
public:
  explicit BoundedStringStream(size_t limit) : limit(limit) {}
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  size_t readBytes(uint8_t *, size_t) override { return 0; }
  size_t write(uint8_t byte) override { return write(&byte, 1); }
  size_t write(const uint8_t *buf, size_t len) override {
    if (!len) return 0;
    if (overflowed || !buf || len > limit - body.length()) {
      overflowed = true;
      return 0;
    }
    if (!body.concat(reinterpret_cast<const char *>(buf), len)) {
      overflowed = true;
      return 0;
    }
    return len;
  }

  String body;
  bool overflowed = false;

private:
  size_t limit;
};

static void accessFields(Event &event, const JsonDocument &doc) {
  event.remaining = doc["usage"]["remaining"] | -1;
  event.demo = doc["demo"] | false;
  strlcpy(event.plan, doc["usage"]["label"] | "", sizeof(event.plan));
}

static void fetchAudio(const String &path) {
  if (cancelled.load()) {
    emit({EventKind::Done});
    return;
  }
  ResponseDeadline deadline;
  ResponseClient<WiFiClient> client(deadline);
  ResponseClient<WiFiClientSecure> tls(deadline);
  HTTPClient http;
  if (!connect(http, client, tls, path, 12000)) {
    error("连接已断开");
    return;
  }
  const int status = http.GET();
  const int size = http.getSize();
  if (cancelled.load()) {
    http.end();
    emit({EventKind::Done});
    return;
  }
  if (status != 200 || (size >= 0 && (size <= 44 || size > 1920044))) {
    http.end();
    error("语音暂时无法播放");
    return;
  }
  emit({EventKind::Speaking});
  Audio::startPlayback();
  // The vendor body reader polls while the connection is open. Bound stalls and
  // cancellation for both fixed-length and chunked responses at the socket.
  http.setTimeout(1000);
  deadline.start(75000, &cancelled);
  Audio::PlaybackSink sink(config->volume, cancelled);
  const int written = http.writeToStream(&sink);
  const bool played = written >= 44 && !deadline.interrupted() && sink.finish();
  Audio::stopPlayback();
  http.end();
  if (played || cancelled.load()) emit({EventKind::Done});
  else error("语音播放中断");
}

static void process(Job job) {
  if (job.wav && cancelled.load()) {
    emit({EventKind::Done});
    return;
  }
  String audioPath;
  {
    ResponseDeadline deadline;
    ResponseClient<WiFiClient> client(deadline);
    ResponseClient<WiFiClientSecure> tls(deadline);
    HTTPClient http;
    const String path = job.wav ? String("/v1/turns?mode=") + modeName(job.mode) : "/v1/device";
    if (!connect(http, client, tls, path, job.wav ? 60000 : 7000)) {
      error("检查 Wi-Fi，等待设备联网", job.wav ? EventKind::Error : EventKind::StatusError);
      return;
    }
    int status;
    if (job.wav) {
      http.addHeader("Content-Type", "audio/wav");
      // The K10 secure client may write only one TLS record per write call.
      // HTTPClient's Stream overload sends bounded blocks and retains Content-Length.
      UploadStream upload(job.wav, job.size, cancelled);
      status = http.sendRequest("POST", &upload, job.size);
    } else {
      status = http.GET();
    }
    const int size = http.getSize();
    JsonDocument doc;
    if (status > 0 && (size == -1 || (size > 0 && size <= 8192))) {
      http.setTimeout(1000);
      deadline.start(8000, job.wav ? &cancelled : nullptr);
      BoundedStringStream body(8192);
      const int written = http.writeToStream(&body);
      if (written > 0 && !deadline.interrupted() && !body.overflowed && deserializeJson(doc, body.body)) doc.clear();
    }
    http.end();
    if (!job.wav) {
      if (status == 200 && doc["usage"].is<JsonObject>()) {
        Event event{EventKind::Status};
        accessFields(event, doc);
        emit(event);
      } else error(errorText(status, doc["error"] | ""), EventKind::StatusError);
      return;
    }

    if (cancelled.load()) {
      emit({EventKind::Done});
      return;
    }
    if (status != 200 || !doc["audio"].is<const char *>()) {
      error(errorText(status, doc["error"] | ""));
      return;
    }

    audioPath = doc["audio"].as<const char *>();
    if (audioPath.length() != 52 || !audioPath.startsWith("/v1/turns/") || !audioPath.endsWith("/audio")) {
      error("语音地址无效");
      return;
    }
    for (size_t i = 10; i < 46; ++i) {
      if (!isxdigit(static_cast<unsigned char>(audioPath[i])) && audioPath[i] != '-') {
        error("语音地址无效");
        return;
      }
    }
    if (cancelled.load()) {
      emit({EventKind::Done});
      return;
    }
    Event event{EventKind::Reply};
    accessFields(event, doc);
    strlcpy(event.input, doc["transcript"] | "", sizeof(event.input));
    strlcpy(event.reply, doc["reply"] | "", sizeof(event.reply));
    strlcpy(event.mood, doc["mood"] | "", sizeof(event.mood));
    emit(event);
  }
  fetchAudio(audioPath);
}

static void worker(void *) {
  Job job;
  for (;;) {
    if (xQueueReceive(jobs, &job, portMAX_DELAY) == pdTRUE) process(job);
  }
}

bool startWorker(const Settings &settings) {
  config = &settings;
  jobs = xQueueCreate(1, sizeof(Job));
  updates = xQueueCreate(4, sizeof(Event));
  return jobs && updates && xTaskCreatePinnedToCore(worker, "pet-cloud", 15360, nullptr, 2, nullptr, 0) == pdPASS;
}

bool queueJob(Job job) {
  cancelled.store(false);
  return xQueueSend(jobs, &job, 0) == pdTRUE;
}

bool nextEvent(Event &event) {
  return xQueueReceive(updates, &event, 0) == pdTRUE;
}

void cancelPlayback() { cancelled.store(true); }
