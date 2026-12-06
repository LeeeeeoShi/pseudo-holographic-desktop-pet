#include "settings.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>

static WebServer server(80);
static String name;
static String password;
static uint32_t rebootAt;

static const char formHead[] PROGMEM = R"HTML(
<!doctype html><html lang="zh"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>洛见瑶 · 设备设置</title>
<style>
*{box-sizing:border-box}body{font:16px system-ui;color:#202033;background:#f5f2fb;margin:0;padding:24px}
main{max-width:450px;margin:auto;background:white;border-radius:20px;padding:24px}
h1{font-size:24px;margin-top:0}label{display:block;margin-top:14px}
input:not([type=checkbox]),select{width:100%;padding:9px;margin-top:4px;border:1px solid #aaa3bc;border-radius:6px}
button{color:white;background:#5b4292;border:0;border-radius:8px;padding:12px;width:100%;font:inherit;margin-top:20px}
</style>
<main><h1>洛见瑶 · 设备设置</h1><form action="/save" method="post" autocomplete="off">
)HTML";

static String htmlEscape(const String &value) {
  String out;
  out.reserve(value.length());
  for (size_t i = 0; i < value.length(); ++i) {
    switch (value[i]) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += value[i]; break;
    }
  }
  return out;
}

Settings loadSettings() {
  Preferences p;
  if (!p.begin("jianyao", true)) return {};
  Settings stored;
  JsonDocument profile;
  const auto result = deserializeJson(profile, p.getString("profile", ""));
  if (!result && profile["version"] == 1) {
    stored.ssid = profile["ssid"].as<String>();
    stored.wifiPassword = profile["wifi"].as<String>();
    stored.endpoint = profile["endpoint"].as<String>();
    stored.token = profile["token"].as<String>();
    stored.rotation = (profile["rotation"] | 0) == 2 ? 2 : 0;
    stored.mirror = profile["mirror"] | false;
    stored.offsetY = constrain(profile["offset"] | 0, -12, 12);
    stored.volume = constrain(profile["volume"] | 65, 10, 100);
  } else {
    // Existing installations saved the individual fields.
    stored.ssid = p.getString("ssid", "");
    stored.wifiPassword = p.getString("wifi", "");
    stored.endpoint = p.getString("endpoint", "");
    stored.token = p.getString("token", "");
    stored.rotation = p.getUChar("rotation", 0) == 2 ? 2 : 0;
    stored.mirror = p.getBool("mirror", false);
    stored.offsetY = constrain(p.getInt("offset", 0), -12, 12);
    stored.volume = constrain(p.getInt("volume", 65), 10, 100);
  }
  return stored;
}

bool setupRequested() {
  Preferences p;
  if (!p.begin("jianyao", false)) return false;
  const bool value = p.getBool("setup", false);
  if (value) p.remove("setup");
  return value;
}

void requestSetup() {
  Preferences p;
  if (p.begin("jianyao", false)) {
    p.putBool("setup", true);
    p.end();
    ESP.restart();
  }
}

bool endpointAllowed(const String &endpoint) {
  if (endpoint.length() > 160) return false;
  const bool secure = endpoint.startsWith("https://");
  const size_t start = secure ? 8 : 7;
  if (!secure) {
#ifndef PET_ALLOW_LAN_HTTP
    return false;
#else
    if (!endpoint.startsWith("http://")) return false;
#endif
  }

  const int separator = endpoint.indexOf(':', start);
  const String host = endpoint.substring(start, separator < 0 ? endpoint.length() : separator);
  if (!host.length()) return false;
  for (char c : host) if (!isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '-') return false;
  if (separator >= 0) {
    const String port = endpoint.substring(separator + 1);
    if (!port.length() || port.length() > 5) return false;
    for (char c : port) if (c < '0' || c > '9') return false;
    if (port.toInt() < 1 || port.toInt() > 65535) return false;
  }
  if (secure) return true;

  IPAddress ip;
  if (!ip.fromString(host)) return false;
  return ip[0] == 10 || (ip[0] == 192 && ip[1] == 168) ||
    (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31);
}

static bool validToken(const String &value) {
  if (value.length() != 43) return false;
  for (char c : value) if (!isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') return false;
  return true;
}

static String renderForm() {
  const Settings stored = loadSettings();
  String html = FPSTR(formHead);
  html += "<label>2.4 GHz Wi-Fi 名称<input name=\"ssid\" maxlength=\"32\" value=\"";
  html += htmlEscape(stored.ssid);
  html += "\" required></label>";

  html += "<label>Wi-Fi 密码<input type=\"password\" name=\"password\" maxlength=\"63\"";
  if (stored.ssid.length()) html += " placeholder=\"留空则保持同名网络的密码\"";
  html += "></label>";
  html += "<label><input type=\"checkbox\" name=\"open_wifi\" value=\"1\">使用无密码 Wi-Fi</label>";

  html += "<label>服务地址<input name=\"endpoint\" type=\"url\" maxlength=\"160\" placeholder=\"https://pet.example.com\" value=\"";
  html += htmlEscape(stored.endpoint);
  html += "\" required></label>";

  html += "<label>设备密钥<input type=\"password\" name=\"token\" maxlength=\"43\"";
  if (validToken(stored.token)) html += " placeholder=\"仅服务地址不变时可留空沿用\"";
  else html += " minlength=\"43\" required";
  html += "></label>";

  html += "<label>屏幕方向<select name=\"rotation\"><option value=\"0\"";
  if (stored.rotation != 2) html += " selected";
  html += ">0°</option><option value=\"2\"";
  if (stored.rotation == 2) html += " selected";
  html += ">180°</option></select></label>";

  html += "<label><input type=\"checkbox\" name=\"mirror\" value=\"1\"";
  if (stored.mirror) html += " checked";
  html += ">棱镜显示镜像</label>";

  html += "<label>角色上下偏移（像素）<input type=\"number\" name=\"offset\" min=\"-12\" max=\"12\" value=\"";
  html += String(stored.offsetY);
  html += "\" required></label>";

  html += "<label>音量<input type=\"number\" name=\"volume\" min=\"10\" max=\"100\" value=\"";
  html += String(stored.volume);
  html += "\" required></label>";

  html += "<button>保存并重启</button></form></main></html>";
  return html;
}

static void saveConfig() {
  if (server.client().localIP() != WiFi.softAPIP()) {
    server.send(403, "text/plain", "Setup is only available on the device access point.");
    return;
  }
  if (rebootAt) {
    server.send(409, "text/plain; charset=utf-8", "设置已保存，设备即将重启。");
    return;
  }
  const Settings stored = loadSettings();
  const String ssid = server.arg("ssid");
  String wifi = server.arg("password");
  if (server.arg("open_wifi") == "1") wifi = "";
  else if (!wifi.length() && ssid == stored.ssid) wifi = stored.wifiPassword;
  String endpoint = server.arg("endpoint");
  endpoint.trim();
  while (endpoint.endsWith("/")) endpoint.remove(endpoint.length() - 1);
  String token = server.arg("token");
  if (!token.length() && endpoint == stored.endpoint && validToken(stored.token)) token = stored.token;
  const String rotation = server.arg("rotation");
  if (!ssid.length() || ssid.length() > 32 || wifi.length() > 63 ||
      !endpointAllowed(endpoint) || !validToken(token) || (rotation != "0" && rotation != "2")) {
    server.send(400, "text/plain; charset=utf-8", "请检查 Wi-Fi 名称、服务地址和设备密钥。");
    return;
  }

  Preferences p;
  if (!p.begin("jianyao", false)) {
    server.send(500, "text/plain; charset=utf-8", "设备设置无法保存。");
    return;
  }
  JsonDocument profile;
  profile["version"] = 1;
  profile["ssid"] = ssid;
  profile["wifi"] = wifi;
  profile["endpoint"] = endpoint;
  profile["token"] = token;
  profile["mirror"] = server.arg("mirror") == "1";
  profile["rotation"] = rotation.toInt();
  profile["offset"] = constrain(server.arg("offset").toInt(), -12L, 12L);
  profile["volume"] = constrain(server.arg("volume").toInt(), 10L, 100L);
  String serialized;
  serializeJson(profile, serialized);
  const bool saved = !profile.overflowed() && serialized.length() && p.putString("profile", serialized) != 0;
  p.end();
  if (!saved) {
    server.send(500, "text/plain; charset=utf-8", "设备设置无法保存。");
    return;
  }
  server.send(200, "text/plain; charset=utf-8", "已保存。设备即将重启，手机可以切回原来的 Wi-Fi。");
  rebootAt = millis() + 1000;
}

bool startPortal() {
  char suffix[7];
  snprintf(suffix, sizeof(suffix), "%06X", static_cast<unsigned>(ESP.getEfuseMac() & 0xffffff));
  name = String("Jianyao-") + suffix;
  static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  password = "";
  for (int i = 0; i < 12; ++i) password += alphabet[esp_random() & 31];
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(name.c_str(), password.c_str(), 1, false, 4)) return false;

  server.on("/", HTTP_GET, []() { server.send(200, "text/html; charset=utf-8", renderForm()); });
  server.on("/save", HTTP_POST, saveConfig);
  server.onNotFound([]() { server.send(404, "text/plain", "Not found"); });
  server.begin();
  return true;
}

void pollPortal() {
  server.handleClient();
  if (rebootAt && static_cast<int32_t>(millis() - rebootAt) >= 0) ESP.restart();
}

const String &portalName() { return name; }
const String &portalPassword() { return password; }
