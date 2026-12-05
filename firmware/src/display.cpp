#include "display.h"

#include <math.h>

// The pinned K10 library reads 12-pixel glyphs from the onboard font ROM.
extern bool myGetGlyphDscCb_16(const lv_font_t *, lv_font_glyph_dsc_t *, uint32_t, uint32_t);
extern const uint8_t *myGetGlyphBitmapCb_16(const lv_font_t *, uint32_t);

static const lv_font_t screenFont = []() {
  lv_font_t font{};
  font.get_glyph_dsc = myGetGlyphDscCb_16;
  font.get_glyph_bitmap = myGetGlyphBitmapCb_16;
  font.line_height = 15;
  font.base_line = 3;
  return font;
}();
extern const uint8_t imageBegin[] asm("_binary_assets_jianyao_rgb565_start");
extern const uint8_t imageEnd[] asm("_binary_assets_jianyao_rgb565_end");

static constexpr int artWidth = 188;
static constexpr int artHeight = 200;
static constexpr int artX = (240 - artWidth) / 2;
static constexpr int artY = 38;

static lv_obj_t *label(int x, int y, int width, uint32_t hex) {
  auto *object = lv_label_create(lv_scr_act());
  lv_obj_set_pos(object, x, y);
  lv_obj_set_width(object, width);
  lv_obj_set_style_text_font(object, &screenFont, 0);
  lv_obj_set_style_text_color(object, lv_color_hex(hex), 0);
  lv_label_set_long_mode(object, LV_LABEL_LONG_DOT);
  lv_label_set_text(object, "");
  return object;
}

static lv_obj_t *dash(int x, int y, int w, int h, uint32_t hex) {
  auto *object = lv_obj_create(lv_scr_act());
  lv_obj_remove_style_all(object);
  lv_obj_set_pos(object, x, y);
  lv_obj_set_size(object, w, h);
  lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(object, lv_color_hex(hex), 0);
  lv_obj_set_style_radius(object, h > 1 ? 2 : 0, 0);
  lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE);
  return object;
}

void Display::begin(UNIHIKER_K10 &board, const Settings &settings) {
  offset = settings.offsetY;
  board.initScreen(settings.rotation);
  board.setScreenBackground(0x000000);

  top = label(12, 10, 144, 0xd8c8ff);
  network = label(156, 10, 72, 0x91dccb);
  lv_obj_set_style_text_align(network, LV_TEXT_ALIGN_RIGHT, 0);
  dash(12, 29, 216, 1, 0x342641);

  if (imageEnd - imageBegin == artWidth * artHeight * 2) {
    photo.header.cf = LV_IMG_CF_TRUE_COLOR;
    photo.header.w = artWidth;
    photo.header.h = artHeight;
    photo.data_size = artWidth * artHeight * 2;
    photo.data = imageBegin;
    if (settings.mirror) {
      mirrored = static_cast<uint8_t *>(ps_malloc(photo.data_size));
      if (mirrored) {
        for (int y = 0; y < artHeight; ++y) {
          for (int x = 0; x < artWidth; ++x) {
            const size_t to = (y * artWidth + x) * 2;
            const size_t from = (y * artWidth + (artWidth - 1 - x)) * 2;
            memcpy(mirrored + to, imageBegin + from, 2);
          }
        }
        photo.data = mirrored;
      }
    }
    art = lv_img_create(lv_scr_act());
    lv_img_set_src(art, &photo);
  } else {
    art = label(58, 106, 150, 0xd8c8ff);
    lv_label_set_text(art, "洛见瑶");
  }
  lv_obj_set_pos(art, artX, artY + offset);

  for (int i = 0; i < 5; ++i) meter[i] = dash(104 + i * 7, 244, 4, 3, 0x634d88);
  user = label(12, 258, 216, 0x91dccb);
  reply = label(12, 277, 216, 0xf5e9ee);
  dash(12, 297, 216, 1, 0x342641);
  status = label(12, 302, 216, 0xbea7e5);
  clearTurn();
}

static const char *modeLabel(Mode mode) {
  switch (mode) {
    case Mode::Study: return "学习";
    case Mode::Read: return "朗读";
    default: return "陪伴";
  }
}

void Display::update(Stage stage, Mode mode, bool connected) {
  const String header = String("洛见瑶 · ") + modeLabel(mode);
  lv_label_set_text(top, header.c_str());
  lv_label_set_text(network, demo ? "演示" : connected ? "联网" : "离线");

  String line;
  switch (stage) {
    case Stage::Ready:
      line = remaining >= 0 ? plan + " · 余 " + remaining + " 轮" : "按住 A 说话 · B 切模式";
      break;
    case Stage::Offline: line = "正在联网 · 长按 B 设置"; break;
    case Stage::Recording: line = "聆听中 · 松开 A 发送"; break;
    case Stage::Thinking: line = "思考中"; break;
    case Stage::Speaking: line = "说话中 · A 停止"; break;
    case Stage::Cancelling: line = "正在停止"; break;
    case Stage::Error: line = "A 重试 · 长按 B 设置"; break;
    case Stage::Setup: line = "手机打开 192.168.4.1"; break;
  }
  lv_label_set_text(status, line.c_str());
}

void Display::animate(Stage stage) {
  const uint32_t now = millis();
  if (now - frameAt < 82) return;
  frameAt = now;
  const bool animated = stage != Stage::Setup;
  const int bob = animated ? static_cast<int>(roundf(2.0f * sinf(now / 520.0f))) : 0;
  lv_obj_set_y(art, artY + offset + bob);
  const bool active = stage == Stage::Recording || stage == Stage::Thinking || stage == Stage::Speaking;
  const uint32_t color = stage == Stage::Recording ? 0x91dccb : stage == Stage::Speaking ?
    (mood == "warm" || mood == "bright" ? 0xf3b4d3 : 0xa9cbf4) : 0xbea7e5;
  for (int i = 0; i < 5; ++i) {
    auto *bar = meter[i];
    const int height = active ? 4 + static_cast<int>(7 * fabsf(sinf(now / 145.0f + i * 0.76f))) : 2;
    lv_obj_set_height(bar, height);
    lv_obj_set_y(bar, 247 - height / 2);
    lv_obj_set_style_bg_color(bar, lv_color_hex(active ? color : 0x634d88), 0);
  }
}

void Display::access(const Event &event) {
  remaining = event.remaining;
  plan = event.plan;
  demo = event.demo;
}

void Display::turn(const Event &event) {
  access(event);
  mood = event.mood;
  message((String("你 · ") + event.input).c_str(), (String("瑶 · ") + event.reply).c_str());
}

void Display::message(const char *a, const char *b) {
  lv_label_set_text(user, a);
  lv_label_set_text(reply, b);
}

void Display::clearTurn() { message("按住 A 跟我说话", "嗨，我是洛见瑶。"); }

void Display::setupCard(const String &name, const String &password) {
  lv_label_set_text(top, "洛见瑶 · 设备设置");
  lv_label_set_text(network, "热点");
  message((String("Wi-Fi  ") + name).c_str(), (String("密码  ") + password).c_str());
}
