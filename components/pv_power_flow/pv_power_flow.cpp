#include "pv_power_flow.h"
#include "pv_flow_layout.h"

#include "esphome/core/hal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace esphome::pv_power_flow {

namespace ui = tessera::ui;
namespace fl = pv_flow_layout;

static const char *const DEVICE_KEYS[fl::NUM_DEVICES] = {"device_1", "device_2", "device_3", "device_4"};
static const char *const DEVICE_ICON_KEYS[fl::NUM_DEVICES] = {"device_1_icon", "device_2_icon", "device_3_icon",
                                                              "device_4_icon"};

static lv_color_t paint_color(fl::Paint p, lv_color_t ground) {
  switch (p) {
    case fl::Paint::SOLAR:
      return ui::color(theme::ENERGY_SOLAR);
    case fl::Paint::GRID_IN:
      return ui::color(theme::ENERGY_GRID);
    case fl::Paint::GRID_OUT:
      return ui::color(theme::ENERGY_RETURN);
    case fl::Paint::BATT_OUT:
      return ui::color(theme::ENERGY_BATTERY_OUT);
    case fl::Paint::BATT_IN:
      return ui::color(theme::ENERGY_BATTERY_IN);
    case fl::Paint::LEAF:
      return ui::color(theme::MARK_GREEN);
    case fl::Paint::DEV1:
      return ui::color(theme::ENERGY_DEVICE_2);
    case fl::Paint::DEV2:
      return ui::color(theme::ENERGY_DEVICE_3);
    case fl::Paint::DEV3:
      return ui::color(theme::MARK_PURPLE);
    case fl::Paint::DEV4:
      return ui::color(theme::ENERGY_DEVICE_4);
    case fl::Paint::ALERT:
      return ui::tone_color(tessera::Tone::ALERT, theme::INK);
    case fl::Paint::MUTED:
      return ui::color(theme::MUTED);
    case fl::Paint::IDLE:
      return lv_color_mix(ui::color(theme::ENERGY_REST), ground, 130);
    case fl::Paint::INK:
    default:
      return ui::color(theme::INK);
  }
}

static const lv_font_t *slot_font(fl::FontSlot slot) {
  switch (slot) {
    case fl::FontSlot::TITLE:
      return ui::font(tessera::Font::TITLE);
    case fl::FontSlot::ICON_SMALL:
      return ui::font(tessera::Font::ICON_SMALL);
    case fl::FontSlot::ICON:
      return ui::font(tessera::Font::ICON);
    case fl::FontSlot::BODY:
    default:
      return ui::font(tessera::Font::BODY);
  }
}

static bool area_meets(const lv_area_t &clip, int x1, int y1, int x2, int y2) {
  return x1 <= clip.x2 && x2 >= clip.x1 && y1 <= clip.y2 && y2 >= clip.y1;
}

static bool option_present(JsonObjectConst opts, const char *key) {
  const char *v = opts[key] | "";
  return v && v[0] != '\0';
}

static void copy_cstr(char *dst, size_t cap, const char *src) {
  if (cap == 0) return;
  std::snprintf(dst, cap, "%s", src ? src : "");
}

static uint32_t pick_icon(uint32_t preferred, uint32_t fallback, tessera::Font font) {
  if (preferred == fallback) return fallback;
  char buf[8];
  fl::encode_utf8(preferred, buf, sizeof(buf));
  return ui::covers(buf, font) ? preferred : fallback;
}

class FlowTile : public tessera::Tile {
 public:
  explicit FlowTile(PvPowerFlow *plugin) : plugin_(plugin) {}
  ~FlowTile() override { plugin_->detach(this); }

  void create(const tessera::TileContext &c) override {
    width_ = c.width;
    height_ = c.height;

    cfg_.has_solar = option_present(c.options, "solar");
    cfg_.has_solar_secondary = option_present(c.options, "solar_secondary");
    cfg_.has_grid = option_present(c.options, "grid");
    cfg_.has_battery = option_present(c.options, "battery");
    cfg_.has_battery_soc = option_present(c.options, "battery_soc");
    cfg_.has_home = option_present(c.options, "home");
    cfg_.has_fossil_fuel = option_present(c.options, "fossil_fuel");
    cfg_.has_grid_outage = option_present(c.options, "grid_outage");

    for (int i = 0; i < fl::NUM_DEVICES; ++i) {
      cfg_.has_device[i] = option_present(c.options, DEVICE_KEYS[i]);
      copy_cstr(cfg_.device_icon_choice[i], sizeof(cfg_.device_icon_choice[i]),
                c.options[DEVICE_ICON_KEYS[i]] | "auto");
    }

    cfg_.invert_grid = c.options["invert_grid"] | false;
    cfg_.invert_battery = c.options["invert_battery"] | false;
    cfg_.subtract_individual = c.options["subtract_individual"] | false;
    cfg_.display_zero = c.options["display_zero"] | true;
    cfg_.show_labels = c.options["show_labels"] | false;

    const char *style = c.options["flow_style"] | "dots";
    if (std::strcmp(style, "lines") == 0) {
      cfg_.flow_style = fl::FlowStyle::LINES;
    } else if (std::strcmp(style, "static") == 0) {
      cfg_.flow_style = fl::FlowStyle::STATIC;
    } else {
      cfg_.flow_style = fl::FlowStyle::DOTS;
    }

    cfg_.max_power = std::max(500.0f, float(c.options["max_power"] | 12000));
    cfg_.kilo_threshold = std::max(1000.0f, float(c.options["kilo_threshold"] | 1000));

    const char *dec = plugin_->text("decimal");
    cfg_.decimal = (dec && dec[0] == ',') ? ',' : '.';
    copy_cstr(cfg_.lbl_solar, sizeof(cfg_.lbl_solar), plugin_->text("solar"));
    copy_cstr(cfg_.lbl_grid, sizeof(cfg_.lbl_grid), plugin_->text("grid"));
    copy_cstr(cfg_.lbl_battery, sizeof(cfg_.lbl_battery), plugin_->text("battery"));
    copy_cstr(cfg_.lbl_home, sizeof(cfg_.lbl_home), plugin_->text("home"));
    copy_cstr(cfg_.lbl_clean, sizeof(cfg_.lbl_clean), plugin_->text("low_carbon"));

    metrics_.line_h[static_cast<size_t>(fl::FontSlot::BODY)] = ui::line_height(tessera::Font::BODY);
    metrics_.line_h[static_cast<size_t>(fl::FontSlot::TITLE)] = ui::line_height(tessera::Font::TITLE);
    metrics_.line_h[static_cast<size_t>(fl::FontSlot::ICON_SMALL)] = ui::line_height(tessera::Font::ICON_SMALL);
    metrics_.line_h[static_cast<size_t>(fl::FontSlot::ICON)] = ui::line_height(tessera::Font::ICON);

    ground_ = ui::card_color();
    icon_font_ = fl::FontSlot::ICON_SMALL;
    {
      const int avail_w = width_ - 2 * std::max(2, width_ / 96);
      const int avail_h = height_ - 2 * std::max(3, height_ / 72);
      const int est_d = std::min(int(float(avail_w) / 4.60f), int(float(avail_h) / 3.44f));
      if ((3 * metrics_.line_h[static_cast<size_t>(fl::FontSlot::TITLE)] +
           metrics_.line_h[static_cast<size_t>(fl::FontSlot::ICON)]) <= (est_d * 88 / 100)) {
        icon_font_ = fl::FontSlot::ICON;
      }
    }
    const tessera::Font probe_font =
        icon_font_ == fl::FontSlot::ICON ? tessera::Font::ICON : tessera::Font::ICON_SMALL;
    raw_.solar_icon = pick_icon(fl::ICON_SOLAR_VARIANT, fl::ICON_SOLAR, probe_font);
    for (int i = 0; i < fl::NUM_DEVICES; ++i) {
      uint32_t pref = fl::ICON_FLASH;
      uint32_t fb = fl::ICON_FLASH;
      fl::preferred_icon_pair(cfg_.device_icon_choice[i], "", pref, fb);
      raw_.device_icon[i] = pick_icon(pref, fb, probe_font);
    }

    canvas_ = lv_obj_create(c.parent);
    lv_obj_remove_style_all(canvas_);
    lv_obj_remove_flag(canvas_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(canvas_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(canvas_, 0, 0);
    lv_obj_set_size(canvas_, width_, height_);
    lv_obj_add_event_cb(canvas_, draw_cb, LV_EVENT_DRAW_MAIN, this);

    rebuild_scene();
    plugin_->attach(this);
  }

  void on_state(JsonObjectConst data) override {
    JsonObjectConst entities = data["entities"];
    if (!entities.isNull()) {
      auto read_w = [&](const char *key) -> float {
        JsonObjectConst e = entities[key];
        if (e.isNull()) return NAN;
        return fl::parse_watts(e["state"] | "", e["attributes"]["unit_of_measurement"] | "");
      };
      auto read_n = [&](const char *key) -> float {
        JsonObjectConst e = entities[key];
        if (e.isNull()) return NAN;
        return fl::parse_number(e["state"] | "");
      };

      const tessera::Font probe_font =
          icon_font_ == fl::FontSlot::ICON ? tessera::Font::ICON : tessera::Font::ICON_SMALL;
      raw_.solar_w = read_w("solar");
      raw_.solar_secondary_w = read_w("solar_secondary");
      raw_.solar_icon = pick_icon(fl::ICON_SOLAR_VARIANT, fl::ICON_SOLAR, probe_font);
      raw_.grid_w = read_w("grid");
      raw_.battery_w = read_w("battery");
      raw_.battery_soc = read_n("battery_soc");
      raw_.home_w = read_w("home");
      raw_.fossil_pct = read_n("fossil_fuel");

      JsonObjectConst out_e = entities["grid_outage"];
      if (!out_e.isNull()) {
        const char *st = out_e["state"] | "";
        raw_.grid_outage = fl::is_ci_equal(st, "off");
      } else {
        raw_.grid_outage = false;
      }

      for (int i = 0; i < fl::NUM_DEVICES; ++i) {
        JsonObjectConst de = entities[DEVICE_KEYS[i]];
        uint32_t pref = fl::ICON_FLASH;
        uint32_t fb = fl::ICON_FLASH;
        if (!de.isNull()) {
          raw_.device_w[i] = fl::parse_watts(de["state"] | "", de["attributes"]["unit_of_measurement"] | "");
          fl::preferred_icon_pair(cfg_.device_icon_choice[i], de["attributes"]["icon"] | "", pref, fb);
          raw_.device_icon[i] = pick_icon(pref, fb, probe_font);
          const char *name = de["name"] | "";
          if (name && name[0] != '\0') copy_cstr(cfg_.lbl_dev[i], sizeof(cfg_.lbl_dev[i]), name);
        } else {
          raw_.device_w[i] = NAN;
          fl::preferred_icon_pair(cfg_.device_icon_choice[i], "", pref, fb);
          raw_.device_icon[i] = pick_icon(pref, fb, probe_font);
        }
      }
    }
    rebuild_scene();
    if (canvas_) lv_obj_invalidate(canvas_);
  }

  void on_theme() override {
    ground_ = ui::card_color();
    if (canvas_) lv_obj_invalidate(canvas_);
  }

  void reset_clock() { last_ms_ = 0; }

  void advance(uint32_t now_ms) {
    if (!canvas_ || !scene_.ok || cfg_.flow_style != fl::FlowStyle::DOTS) return;
    if (lv_obj_has_flag(canvas_, LV_OBJ_FLAG_HIDDEN)) return;
    lv_obj_t *parent = lv_obj_get_parent(canvas_);
    if (!parent || lv_obj_has_flag(parent, LV_OBJ_FLAG_HIDDEN)) return;

    const float dt = last_ms_ ? std::min(0.2f, float(now_ms - last_ms_) / 1000.0f) : 0.0f;
    last_ms_ = now_ms;
    if (dt <= 0.0f) return;

    lv_area_t a;
    lv_obj_get_coords(canvas_, &a);
    const int pad = int(std::ceil(scene_.dot_r)) + 2;

    for (uint8_t i = 0; i < scene_.flow_count; ++i) {
      const fl::FlowRender &fr = scene_.flows[i];
      if (!fr.active || fr.duration_s <= 0.01f) continue;
      const size_t idx = static_cast<size_t>(fr.id);
      const fl::P old_p = dot_pos_[idx];
      phase_[idx] = std::fmod(phase_[idx] + dt / fr.duration_s, 1.0f);
      const fl::P new_p = fr.path.at(phase_[idx]);
      dot_pos_[idx] = new_p;
      dot_valid_[idx] = true;

      if (std::fabs(new_p.x - old_p.x) < 0.15f && std::fabs(new_p.y - old_p.y) < 0.15f) continue;

      if (old_p.x > -1000.0f) {
        lv_area_t old_area{a.x1 + int(std::floor(old_p.x)) - pad, a.y1 + int(std::floor(old_p.y)) - pad,
                           a.x1 + int(std::ceil(old_p.x)) + pad, a.y1 + int(std::ceil(old_p.y)) + pad};
        lv_obj_invalidate_area(canvas_, &old_area);
      }
      lv_area_t new_area{a.x1 + int(std::floor(new_p.x)) - pad, a.y1 + int(std::floor(new_p.y)) - pad,
                         a.x1 + int(std::ceil(new_p.x)) + pad, a.y1 + int(std::ceil(new_p.y)) + pad};
      lv_obj_invalidate_area(canvas_, &new_area);
    }
  }

 private:
  void rebuild_scene() {
    flow_ = fl::compute_flows(raw_, cfg_);
    scene_ = fl::build_scene(flow_, cfg_, metrics_, width_, height_);
    std::array<bool, static_cast<size_t>(fl::FlowId::COUNT)> now_active{};
    for (uint8_t i = 0; i < scene_.flow_count; ++i) {
      const fl::FlowRender &fr = scene_.flows[i];
      const size_t idx = static_cast<size_t>(fr.id);
      now_active[idx] = true;
      dot_pos_[idx] = fr.path.at(phase_[idx]);
      dot_valid_[idx] = true;
    }
    for (size_t i = 0; i < now_active.size(); ++i) {
      if (!now_active[i]) {
        dot_valid_[i] = false;
        dot_pos_[i] = {-2000.0f, -2000.0f};
      }
    }
  }

  static void draw_stroke(lv_layer_t *layer, int x1, int y1, int x2, int y2, int width, lv_color_t color) {
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = color;
    dsc.width = width;
    dsc.round_start = 1;
    dsc.round_end = 1;
    dsc.p1.x = x1;
    dsc.p1.y = y1;
    dsc.p2.x = x2;
    dsc.p2.y = y2;
    lv_draw_line(layer, &dsc);
  }

  static void draw_arrow_glyph(lv_layer_t *layer, fl::ArrowDir dir, int cx, int cy, int len, lv_color_t color) {
    if (dir == fl::ArrowDir::NONE || len < 6) return;
    const int hl = len / 2;
    const int hd = std::max(3, len * 36 / 100);
    const int w = 2;
    switch (dir) {
      case fl::ArrowDir::LEFT:
        draw_stroke(layer, cx + hl, cy, cx - hl, cy, w, color);
        draw_stroke(layer, cx - hl, cy, cx - hl + hd, cy - hd, w, color);
        draw_stroke(layer, cx - hl, cy, cx - hl + hd, cy + hd, w, color);
        break;
      case fl::ArrowDir::RIGHT:
        draw_stroke(layer, cx - hl, cy, cx + hl, cy, w, color);
        draw_stroke(layer, cx + hl, cy, cx + hl - hd, cy - hd, w, color);
        draw_stroke(layer, cx + hl, cy, cx + hl - hd, cy + hd, w, color);
        break;
      case fl::ArrowDir::UP:
        draw_stroke(layer, cx, cy + hl, cx, cy - hl, w, color);
        draw_stroke(layer, cx, cy - hl, cx - hd, cy - hl + hd, w, color);
        draw_stroke(layer, cx, cy - hl, cx + hd, cy - hl + hd, w, color);
        break;
      case fl::ArrowDir::DOWN:
        draw_stroke(layer, cx, cy - hl, cx, cy + hl, w, color);
        draw_stroke(layer, cx, cy + hl, cx - hd, cy + hl - hd, w, color);
        draw_stroke(layer, cx, cy + hl, cx + hd, cy + hl - hd, w, color);
        break;
      default:
        return;
    }
  }

  static void draw_lines(lv_layer_t *layer, const lv_area_t &a, const lv_area_t &clip, const fl::LinePrim *lines,
                         uint8_t count, lv_color_t ground) {
    for (uint8_t i = 0; i < count; ++i) {
      const fl::LinePrim &l = lines[i];
      const int x1 = a.x1 + int(std::min(l.a.x, l.b.x)) - l.width;
      const int x2 = a.x1 + int(std::max(l.a.x, l.b.x)) + l.width;
      const int y1 = a.y1 + int(std::min(l.a.y, l.b.y)) - l.width;
      const int y2 = a.y1 + int(std::max(l.a.y, l.b.y)) + l.width;
      if (!area_meets(clip, x1, y1, x2, y2)) continue;
      lv_draw_line_dsc_t dsc;
      lv_draw_line_dsc_init(&dsc);
      dsc.color = paint_color(l.paint, ground);
      dsc.width = l.width;
      dsc.p1.x = a.x1 + int(std::lround(l.a.x));
      dsc.p1.y = a.y1 + int(std::lround(l.a.y));
      dsc.p2.x = a.x1 + int(std::lround(l.b.x));
      dsc.p2.y = a.y1 + int(std::lround(l.b.y));
      lv_draw_line(layer, &dsc);
    }
  }

  static void draw_arcs(lv_layer_t *layer, const lv_area_t &a, const lv_area_t &clip, const fl::ArcPrim *arcs,
                        uint8_t count, lv_color_t ground) {
    for (uint8_t i = 0; i < count; ++i) {
      const fl::ArcPrim &arc = arcs[i];
      const int cx = a.x1 + int(std::lround(arc.c.x));
      const int cy = a.y1 + int(std::lround(arc.c.y));
      if (!area_meets(clip, cx - arc.radius, cy - arc.radius, cx + arc.radius, cy + arc.radius)) continue;
      lv_draw_arc_dsc_t dsc;
      lv_draw_arc_dsc_init(&dsc);
      dsc.color = paint_color(arc.paint, ground);
      dsc.width = arc.width;
      dsc.rounded = 0;
      dsc.center.x = cx;
      dsc.center.y = cy;
      dsc.radius = arc.radius;
      dsc.start_angle = std::clamp(arc.start_deg, 0, 360);
      dsc.end_angle = std::clamp(arc.end_deg, 0, 360);
      lv_draw_arc(layer, &dsc);
    }
  }

  static void draw_cb(lv_event_t *e) {
    auto *self = static_cast<FlowTile *>(lv_event_get_user_data(e));
    if (!self || !self->canvas_) return;
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(self->canvas_, &a);
    const lv_area_t clip = layer->_clip_area;
    const lv_color_t ground = self->ground_;

    if (!self->cfg_.any_entity()) {
      const lv_font_t *font = ui::font(tessera::Font::BODY);
      if (!font) return;
      lv_draw_label_dsc_t dsc;
      lv_draw_label_dsc_init(&dsc);
      dsc.font = font;
      dsc.color = ui::color(theme::MUTED);
      dsc.text = self->plugin_->text("choose_sensors");
      dsc.text_local = 1;
      dsc.align = LV_TEXT_ALIGN_CENTER;
      const int lh = lv_font_get_line_height(font);
      lv_area_t box{a.x1, a.y1 + std::max(0, self->height_ / 2 - lh), a.x2, a.y1 + self->height_ / 2 + lh + 4};
      lv_draw_label(layer, &dsc, &box);
      return;
    }

    const fl::Scene &sc = self->scene_;
    if (!sc.ok) return;

    // 1. Inactive lines/arcs, then active lines/arcs.
    draw_lines(layer, a, clip, sc.bg_lines.data(), sc.bg_line_count, ground);
    draw_arcs(layer, a, clip, sc.bg_arcs.data(), sc.bg_arc_count, ground);
    draw_lines(layer, a, clip, sc.fg_lines.data(), sc.fg_line_count, ground);
    draw_arcs(layer, a, clip, sc.fg_arcs.data(), sc.fg_arc_count, ground);

    // 2. Calm directional arrows (LINES mode) or moving dots (DOTS mode).
    for (uint8_t i = 0; i < sc.arrow_count; ++i) {
      const fl::ArrowPrim &ar = sc.arrows[i];
      lv_draw_triangle_dsc_t dsc;
      lv_draw_triangle_dsc_init(&dsc);
      dsc.color = paint_color(ar.paint, ground);
      dsc.opa = LV_OPA_COVER;
      dsc.p[0] = {a.x1 + int(std::lround(ar.tip.x)), a.y1 + int(std::lround(ar.tip.y))};
      dsc.p[1] = {a.x1 + int(std::lround(ar.left.x)), a.y1 + int(std::lround(ar.left.y))};
      dsc.p[2] = {a.x1 + int(std::lround(ar.right.x)), a.y1 + int(std::lround(ar.right.y))};
      lv_draw_triangle(layer, &dsc);
    }

    if (self->cfg_.flow_style == fl::FlowStyle::DOTS) {
      const int dr = std::max(3, int(std::lround(sc.dot_r)));
      for (uint8_t i = 0; i < sc.flow_count; ++i) {
        const fl::FlowRender &fr = sc.flows[i];
        const size_t idx = static_cast<size_t>(fr.id);
        if (!fr.active || !self->dot_valid_[idx]) continue;
        const int cx = a.x1 + int(std::lround(self->dot_pos_[idx].x));
        const int cy = a.y1 + int(std::lround(self->dot_pos_[idx].y));
        if (!area_meets(clip, cx - dr, cy - dr, cx + dr, cy + dr)) continue;
        lv_draw_rect_dsc_t dsc;
        lv_draw_rect_dsc_init(&dsc);
        dsc.radius = LV_RADIUS_CIRCLE;
        dsc.bg_color = paint_color(fr.paint, ground);
        dsc.bg_opa = LV_OPA_COVER;
        dsc.border_width = 0;
        lv_area_t box{cx - dr, cy - dr, cx + dr, cy + dr};
        lv_draw_rect(layer, &dsc, &box);
      }
    }

    // 3. Node circles filled with the card's own ground color (hides line ends cleanly).
    for (uint8_t i = 0; i < sc.circle_count; ++i) {
      const fl::CirclePrim &c = sc.circles[i];
      const int x1 = a.x1 + int(std::lround(c.c.x - c.d * 0.5f));
      const int y1 = a.y1 + int(std::lround(c.c.y - c.d * 0.5f));
      if (!area_meets(clip, x1, y1, x1 + c.d - 1, y1 + c.d - 1)) continue;
      lv_draw_rect_dsc_t dsc;
      lv_draw_rect_dsc_init(&dsc);
      dsc.radius = LV_RADIUS_CIRCLE;
      dsc.bg_color = ground;
      dsc.bg_opa = LV_OPA_COVER;
      dsc.border_width = c.border;
      dsc.border_color = paint_color(c.paint, ground);
      dsc.border_opa = c.border > 0 ? LV_OPA_COVER : LV_OPA_TRANSP;
      lv_area_t box{x1, y1, x1 + c.d - 1, y1 + c.d - 1};
      lv_draw_rect(layer, &dsc, &box);
    }

    // 4. Multi-segment proportional Home ring.
    draw_arcs(layer, a, clip, sc.ring_arcs.data(), sc.ring_count, ground);

    // 5. Icons, values, crisp vector direction arrows, and optional labels.
    // text_local = 1 is mandatory for ESP32-P4 PPA deferred draw units.
    for (uint8_t i = 0; i < sc.text_count; ++i) {
      const fl::TextPrim &t = sc.texts[i];
      const lv_font_t *font = slot_font(t.font);
      if (!font) continue;
      const int x1 = a.x1 + t.x;
      const int y1 = a.y1 + t.y;
      if (!area_meets(clip, x1, y1, x1 + t.w - 1, y1 + t.h - 1)) continue;

      const lv_color_t col = paint_color(t.paint, ground);
      lv_draw_label_dsc_t dsc;
      lv_draw_label_dsc_init(&dsc);
      dsc.font = font;
      dsc.color = col;
      dsc.text = t.text;
      dsc.text_local = 1;
      dsc.align = t.center ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT;

      if (t.arrow != fl::ArrowDir::NONE) {
        const int arrow_len = sc.circle_d < 105 ? 10 : std::max(10, t.h * 66 / 100);
        const int gap = sc.circle_d < 105 ? 2 : 3;
        const int tw = ui::text_width(t.text,
                                      t.font == fl::FontSlot::TITLE ? tessera::Font::TITLE : tessera::Font::BODY);
        const int total_w = arrow_len + gap + tw;
        const int start_x = x1 + std::max(0, (t.w - total_w) / 2);
        draw_arrow_glyph(layer, t.arrow, start_x + arrow_len / 2, y1 + t.h / 2, arrow_len, col);
        dsc.align = LV_TEXT_ALIGN_LEFT;
        lv_area_t box{start_x + arrow_len + gap, y1, x1 + t.w - 1, y1 + t.h - 1};
        lv_draw_label(layer, &dsc, &box);
      } else {
        lv_area_t box{x1, y1, x1 + t.w - 1, y1 + t.h - 1};
        lv_draw_label(layer, &dsc, &box);
      }
    }
  }

  PvPowerFlow *plugin_ = nullptr;
  lv_obj_t *canvas_ = nullptr;
  lv_color_t ground_{};
  int width_ = 0;
  int height_ = 0;
  uint32_t last_ms_ = 0;

  fl::Config cfg_{};
  fl::RawReadings raw_{};
  fl::FlowState flow_{};
  fl::FontMetrics metrics_{};
  fl::FontSlot icon_font_ = fl::FontSlot::ICON_SMALL;
  fl::Scene scene_{};

  std::array<float, static_cast<size_t>(fl::FlowId::COUNT)> phase_{};
  std::array<fl::P, static_cast<size_t>(fl::FlowId::COUNT)> dot_pos_{};
  std::array<bool, static_cast<size_t>(fl::FlowId::COUNT)> dot_valid_{};
};

void PvPowerFlow::setup() {
  add_tile("flow", [this]() { return new FlowTile(this); });
}

void PvPowerFlow::attach(FlowTile *tile) {
  for (FlowTile *&slot : tiles_) {
    if (slot == tile) return;
    if (!slot) {
      slot = tile;
      return;
    }
  }
}

void PvPowerFlow::detach(FlowTile *tile) {
  for (FlowTile *&slot : tiles_) {
    if (slot == tile) {
      slot = nullptr;
      return;
    }
  }
}

void PvPowerFlow::on_ready() { ready_ = true; }

void PvPowerFlow::loop() {
  if (!ready_ || standby_) return;
  const uint8_t sq = tessera::squeeze(tessera::Work::BACKGROUND);
  const uint32_t frame_ms = sq == 0 ? 40u : (sq == 1 ? 80u : 160u);
  const uint32_t now = millis();
  if (now - last_frame_ms_ < frame_ms) return;
  last_frame_ms_ = now;
  for (FlowTile *tile : tiles_) {
    if (tile) tile->advance(now);
  }
}

void PvPowerFlow::on_standby(bool dark) {
  standby_ = dark;
  if (!dark) {
    last_frame_ms_ = 0;
    for (FlowTile *tile : tiles_) {
      if (tile) tile->reset_clock();
    }
  }
}

}  // namespace esphome::pv_power_flow
