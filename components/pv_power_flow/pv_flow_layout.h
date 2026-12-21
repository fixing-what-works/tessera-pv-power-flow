#pragma once
// Pure C++17 layout, power-routing, unit-normalization, and curved-path engine for pv_power_flow.
// Free of LVGL and ESPHome dependencies so it can be unit-tested directly on a host machine.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace pv_flow_layout {

// Verified Material Design Icons codepoints from Tessera's built-in icon font (5 hex digits).
constexpr uint32_t ICON_LEAF = 0xF032A;
constexpr uint32_t ICON_SOLAR = 0xF0A72;
constexpr uint32_t ICON_SOLAR_VARIANT = 0xF1A73;
constexpr uint32_t ICON_GRID = 0xF0D3E;
constexpr uint32_t ICON_ALERT = 0xF002A;
constexpr uint32_t ICON_HOME = 0xF02DC;
constexpr uint32_t ICON_BATT_EMPTY = 0xF008E;
constexpr uint32_t ICON_BATT_10 = 0xF007A;
constexpr uint32_t ICON_BATT_FULL = 0xF0079;
constexpr uint32_t ICON_BATT_CHARGING = 0xF0084;
constexpr uint32_t ICON_EV_STATION = 0xF05F1;
constexpr uint32_t ICON_CAR_ELECTRIC = 0xF0B6C;
constexpr uint32_t ICON_HEAT_PUMP = 0xF1A43;
constexpr uint32_t ICON_HEAT_PUMP_OUTLINE = 0xF1A44;
constexpr uint32_t ICON_SOCKET_EU = 0xF07E7;
constexpr uint32_t ICON_SOCKET_DE = 0xF1107;
constexpr uint32_t ICON_PLUG = 0xF06A5;
constexpr uint32_t ICON_FLASH = 0xF0241;
constexpr uint32_t ICON_BOILER = 0xF0F92;
constexpr uint32_t ICON_AC = 0xF001B;
constexpr uint32_t ICON_WASHER = 0xF072A;
constexpr uint32_t ICON_FRIDGE = 0xF0290;
constexpr uint32_t ICON_STOVE = 0xF04DE;
constexpr uint32_t ICON_PRINTER_3D = 0xF042B;

constexpr float PI = 3.14159265358979323846f;
constexpr float MIN_FLOW_W = 1.0f;
constexpr float MIN_EXPECTED_W = 300.0f;
constexpr float MAX_DURATION_S = 6.0f;
constexpr float MIN_DURATION_S = 0.75f;
constexpr int NUM_DEVICES = 4;

enum class Paint : uint8_t {
  SOLAR,
  GRID_IN,
  GRID_OUT,
  BATT_OUT,
  BATT_IN,
  LEAF,
  DEV1,
  DEV2,
  DEV3,
  DEV4,
  IDLE,
  INK,
  MUTED,
  ALERT
};

enum class FlowStyle : uint8_t { DOTS, LINES, STATIC };
enum class FontSlot : uint8_t { BODY, TITLE, ICON_SMALL, ICON, COUNT };
enum class ArrowDir : uint8_t { NONE, LEFT, RIGHT, UP, DOWN };

enum class FlowId : uint8_t {
  LEAF_GRID,
  SOLAR_GRID,
  SOLAR_BATT,
  SOLAR_HOME,
  GRID_HOME,
  GRID_BATT,
  BATT_HOME,
  HOME_DEV1,
  HOME_DEV2,
  HOME_DEV3,
  HOME_DEV4,
  COUNT
};

struct P {
  float x = 0.0f;
  float y = 0.0f;
};

struct Seg {
  bool arc = false;
  P a{};
  P b{};
  P c{};
  float r = 0.0f;
  float t0_deg = 0.0f;
  float t1_deg = 0.0f;

  float length() const {
    if (arc) {
      return std::fabs(t1_deg - t0_deg) * (PI / 180.0f) * r;
    }
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    return std::sqrt(dx * dx + dy * dy);
  }

  P at(float t) const {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    if (arc) {
      const float deg = t0_deg + (t1_deg - t0_deg) * t;
      const float rad = deg * (PI / 180.0f);
      return {c.x + r * std::cos(rad), c.y + r * std::sin(rad)};
    }
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
  }

  P tangent(float t) const {
    if (arc) {
      const float deg = t0_deg + (t1_deg - t0_deg) * t;
      const float rad = deg * (PI / 180.0f);
      const float dir = (t1_deg >= t0_deg) ? 1.0f : -1.0f;
      return {-std::sin(rad) * dir, std::cos(rad) * dir};
    }
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.0001f) return {1.0f, 0.0f};
    return {dx / len, dy / len};
  }
};

struct FlowPath {
  std::array<Seg, 3> segs{};
  uint8_t count = 0;

  void add(const Seg &s) {
    if (count < 3) segs[count++] = s;
  }

  void reverse() {
    std::reverse(segs.begin(), segs.begin() + count);
    for (uint8_t i = 0; i < count; ++i) {
      if (segs[i].arc) {
        std::swap(segs[i].t0_deg, segs[i].t1_deg);
      } else {
        std::swap(segs[i].a, segs[i].b);
      }
    }
  }

  float total_length() const {
    float sum = 0.0f;
    for (uint8_t i = 0; i < count; ++i) sum += segs[i].length();
    return sum;
  }

  P at(float t) const {
    if (count == 0) return {0.0f, 0.0f};
    const float total = total_length();
    if (total < 0.0001f) return segs[0].at(0.0f);
    if (t <= 0.0f) return segs[0].at(0.0f);
    if (t >= 1.0f) return segs[count - 1].at(1.0f);
    float dist = t * total;
    for (uint8_t i = 0; i < count; ++i) {
      const float len = segs[i].length();
      if (dist <= len || i + 1 == count) {
        return segs[i].at(len > 0.0001f ? (dist / len) : 0.0f);
      }
      dist -= len;
    }
    return segs[count - 1].at(1.0f);
  }

  P tangent(float t) const {
    if (count == 0) return {1.0f, 0.0f};
    const float total = total_length();
    if (total < 0.0001f) return {1.0f, 0.0f};
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float dist = t * total;
    for (uint8_t i = 0; i < count; ++i) {
      const float len = segs[i].length();
      if (dist <= len || i + 1 == count) {
        return segs[i].tangent(len > 0.0001f ? (dist / len) : 0.0f);
      }
      dist -= len;
    }
    return segs[count - 1].tangent(1.0f);
  }
};

struct Config {
  bool has_solar = false;
  bool has_solar_secondary = false;
  bool has_grid = false;
  bool has_battery = false;
  bool has_battery_soc = false;
  bool has_home = false;
  bool has_fossil_fuel = false;
  bool has_grid_outage = false;
  std::array<bool, NUM_DEVICES> has_device{};
  std::array<char[24], NUM_DEVICES> device_icon_choice{};

  bool invert_grid = false;
  bool invert_battery = false;
  bool subtract_individual = false;
  bool display_zero = true;
  bool show_labels = false;
  FlowStyle flow_style = FlowStyle::DOTS;
  float max_power = 12000.0f;
  float kilo_threshold = 1000.0f;
  char decimal = '.';

  char lbl_solar[20] = "Solar";
  char lbl_grid[20] = "Grid";
  char lbl_battery[20] = "Battery";
  char lbl_home[20] = "Home";
  char lbl_clean[20] = "Clean";
  char lbl_dev[NUM_DEVICES][24]{};

  bool any_entity() const {
    if (has_solar || has_solar_secondary || has_grid || has_battery || has_battery_soc || has_home ||
        has_fossil_fuel || has_grid_outage) {
      return true;
    }
    for (bool d : has_device) {
      if (d) return true;
    }
    return false;
  }
};

struct RawReadings {
  float solar_w = NAN;
  float solar_secondary_w = NAN;
  uint32_t solar_icon = ICON_SOLAR;
  float grid_w = NAN;
  float battery_w = NAN;
  float battery_soc = NAN;
  float home_w = NAN;
  float fossil_pct = NAN;
  bool grid_outage = false;
  std::array<float, NUM_DEVICES> device_w{NAN, NAN, NAN, NAN};
  std::array<uint32_t, NUM_DEVICES> device_icon{ICON_FLASH, ICON_FLASH, ICON_FLASH, ICON_FLASH};
};

struct RingArc {
  float start_deg = 0.0f;
  float end_deg = 0.0f;
  Paint paint = Paint::BATT_OUT;
};

struct FlowState {
  float solar_w = 0.0f;
  float solar_secondary_w = 0.0f;
  uint32_t solar_icon = ICON_SOLAR;
  bool show_solar_secondary = false;

  float grid_in_w = 0.0f;
  float grid_out_w = 0.0f;
  bool grid_outage = false;

  float batt_dis_w = 0.0f;
  float batt_chg_w = 0.0f;
  float batt_soc = NAN;

  float fossil_pct = NAN;
  float low_carbon_w = 0.0f;
  float home_w = 0.0f;

  float solar_to_batt = 0.0f;
  float grid_to_batt = 0.0f;
  float solar_to_grid = 0.0f;
  float batt_to_grid = 0.0f;
  float solar_to_home = 0.0f;
  float batt_to_home = 0.0f;
  float grid_to_home = 0.0f;
  float low_carbon_to_home = 0.0f;
  float fossil_to_home = 0.0f;

  std::array<float, NUM_DEVICES> device_w{};
  std::array<uint32_t, NUM_DEVICES> device_icon{ICON_FLASH, ICON_FLASH, ICON_FLASH, ICON_FLASH};

  std::array<RingArc, 8> ring_arcs{};
  uint8_t ring_count = 0;

  std::array<float, static_cast<size_t>(FlowId::COUNT)> flow_w{};
  std::array<float, static_cast<size_t>(FlowId::COUNT)> flow_duration{};
  std::array<bool, static_cast<size_t>(FlowId::COUNT)> flow_active{};
  std::array<bool, static_cast<size_t>(FlowId::COUNT)> flow_reverse{};
  std::array<Paint, static_cast<size_t>(FlowId::COUNT)> flow_paint{};
};

struct FontMetrics {
  std::array<int, static_cast<size_t>(FontSlot::COUNT)> line_h{16, 18, 26, 42};
};

struct LinePrim {
  P a{};
  P b{};
  int width = 2;
  Paint paint = Paint::IDLE;
};

struct ArcPrim {
  P c{};
  int radius = 10;
  int width = 2;
  int start_deg = 0;
  int end_deg = 0;
  Paint paint = Paint::IDLE;
};

struct ArrowPrim {
  P tip{};
  P left{};
  P right{};
  Paint paint = Paint::IDLE;
};

struct CirclePrim {
  P c{};
  int d = 40;
  int border = 2;
  Paint paint = Paint::IDLE;
};

struct TextPrim {
  char text[32]{};
  FontSlot font = FontSlot::BODY;
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  bool center = true;
  Paint paint = Paint::INK;
  ArrowDir arrow = ArrowDir::NONE;
};

struct FlowRender {
  FlowId id = FlowId::LEAF_GRID;
  FlowPath path{};
  float duration_s = MAX_DURATION_S;
  float watts = 0.0f;
  bool active = false;
  Paint paint = Paint::IDLE;
};

struct Scene {
  bool ok = false;
  int circle_d = 0;
  int line_w = 2;
  float dot_r = 3.5f;
  bool dual_rows = false;

  std::array<LinePrim, 32> bg_lines{};
  uint8_t bg_line_count = 0;
  std::array<ArcPrim, 16> bg_arcs{};
  uint8_t bg_arc_count = 0;

  std::array<LinePrim, 32> fg_lines{};
  uint8_t fg_line_count = 0;
  std::array<ArcPrim, 16> fg_arcs{};
  uint8_t fg_arc_count = 0;

  std::array<ArrowPrim, 16> arrows{};
  uint8_t arrow_count = 0;

  std::array<CirclePrim, 9> circles{};
  uint8_t circle_count = 0;

  std::array<ArcPrim, 8> ring_arcs{};
  uint8_t ring_count = 0;

  std::array<TextPrim, 48> texts{};
  uint8_t text_count = 0;

  std::array<FlowRender, static_cast<size_t>(FlowId::COUNT)> flows{};
  uint8_t flow_count = 0;
};

inline bool is_ci_equal(const char *a, const char *b) {
  if (!a || !b) return false;
  while (*a && *b) {
    char ca = *a++;
    char cb = *b++;
    if (ca >= 'A' && ca <= 'Z') ca = char(ca - 'A' + 'a');
    if (cb >= 'A' && cb <= 'Z') cb = char(cb - 'A' + 'a');
    if (ca != cb) return false;
  }
  return *a == '\0' && *b == '\0';
}

inline bool starts_with(const char *s, const char *prefix) {
  if (!s || !prefix) return false;
  while (*prefix) {
    if (*s++ != *prefix++) return false;
  }
  return true;
}

inline float parse_watts(const char *state, const char *unit) {
  if (!state || state[0] == '\0') return NAN;
  if (is_ci_equal(state, "unavailable") || is_ci_equal(state, "unknown") || is_ci_equal(state, "none") ||
      is_ci_equal(state, "null")) {
    return NAN;
  }
  char *end = nullptr;
  const float val = std::strtof(state, &end);
  if (end == state || !std::isfinite(val)) return NAN;
  if (unit && unit[0] != '\0') {
    if (is_ci_equal(unit, "kW")) return val * 1000.0f;
    if (std::strcmp(unit, "MW") == 0) return val * 1000000.0f;
    if (std::strcmp(unit, "mW") == 0) return val * 0.001f;
  }
  return val;
}

inline float parse_number(const char *state) {
  if (!state || state[0] == '\0') return NAN;
  if (is_ci_equal(state, "unavailable") || is_ci_equal(state, "unknown") || is_ci_equal(state, "none") ||
      is_ci_equal(state, "null")) {
    return NAN;
  }
  char *end = nullptr;
  const float val = std::strtof(state, &end);
  if (end == state || !std::isfinite(val)) return NAN;
  return val;
}

inline float nz(float v) { return std::isfinite(v) ? v : 0.0f; }

inline void encode_utf8(uint32_t cp, char *buf, size_t cap) {
  if (cap < 5) {
    if (cap > 0) buf[0] = '\0';
    return;
  }
  if (cp < 0x80) {
    buf[0] = char(cp);
    buf[1] = '\0';
  } else if (cp < 0x800) {
    buf[0] = char(0xC0 | (cp >> 6));
    buf[1] = char(0x80 | (cp & 0x3F));
    buf[2] = '\0';
  } else if (cp < 0x10000) {
    buf[0] = char(0xE0 | (cp >> 12));
    buf[1] = char(0x80 | ((cp >> 6) & 0x3F));
    buf[2] = char(0x80 | (cp & 0x3F));
    buf[3] = '\0';
  } else {
    buf[0] = char(0xF0 | (cp >> 18));
    buf[1] = char(0x80 | ((cp >> 12) & 0x3F));
    buf[2] = char(0x80 | ((cp >> 6) & 0x3F));
    buf[3] = char(0x80 | (cp & 0x3F));
    buf[4] = '\0';
  }
}

inline void format_power(float w, float kilo_threshold, char decimal, char *buf, size_t cap) {
  if (cap == 0) return;
  if (!std::isfinite(w)) {
    std::snprintf(buf, cap, "--");
    return;
  }
  const float a = std::fabs(w);
  const float thresh = kilo_threshold > 0.0f ? kilo_threshold : 1000.0f;
  if (a >= thresh) {
    std::snprintf(buf, cap, "%.1f kW", a / 1000.0f);
  } else {
    std::snprintf(buf, cap, "%.0f W", a);
  }
  if (decimal == ',') {
    for (char *p = buf; *p; ++p) {
      if (*p == '.') *p = ',';
    }
  }
}

inline void format_soc(float soc, char *buf, size_t cap) {
  if (cap == 0) return;
  if (!std::isfinite(soc)) {
    std::snprintf(buf, cap, "--");
    return;
  }
  std::snprintf(buf, cap, "%.0f %%", std::clamp(soc, 0.0f, 100.0f));
}

inline uint32_t battery_icon(float soc, bool charging) {
  if (charging) return ICON_BATT_CHARGING;
  if (!std::isfinite(soc)) return ICON_BATT_FULL;
  const int step = int(std::lround(std::clamp(soc, 0.0f, 100.0f) / 10.0f));
  if (step <= 0) return ICON_BATT_EMPTY;
  if (step >= 10) return ICON_BATT_FULL;
  return ICON_BATT_10 + uint32_t(step - 1);
}

inline uint32_t map_icon_name(const char *name) {
  if (!name || name[0] == '\0') return 0;
  if (starts_with(name, "mdi:")) name += 4;
  if (std::strcmp(name, "ev-station") == 0) return ICON_EV_STATION;
  if (std::strcmp(name, "car-electric") == 0) return ICON_CAR_ELECTRIC;
  if (starts_with(name, "heat-pump")) return ICON_HEAT_PUMP;
  if (starts_with(name, "power-socket")) return ICON_SOCKET_EU;
  if (starts_with(name, "power-plug")) return ICON_PLUG;
  if (std::strcmp(name, "flash") == 0 || starts_with(name, "lightning-bolt")) return ICON_FLASH;
  if (starts_with(name, "water-boiler")) return ICON_BOILER;
  if (std::strcmp(name, "air-conditioner") == 0) return ICON_AC;
  if (std::strcmp(name, "washing-machine") == 0) return ICON_WASHER;
  if (std::strcmp(name, "fridge") == 0) return ICON_FRIDGE;
  if (std::strcmp(name, "stove") == 0) return ICON_STOVE;
  if (std::strcmp(name, "printer-3d") == 0) return ICON_PRINTER_3D;
  if (std::strcmp(name, "leaf") == 0) return ICON_LEAF;
  if (std::strcmp(name, "solar-power") == 0) return ICON_SOLAR;
  if (std::strcmp(name, "transmission-tower") == 0) return ICON_GRID;
  if (std::strcmp(name, "home") == 0) return ICON_HOME;
  return 0;
}

inline void preferred_icon_pair(const char *choice, const char *ha_icon, uint32_t &preferred, uint32_t &fallback,
                                uint32_t default_fallback = ICON_FLASH) {
  if (choice && choice[0] != '\0' && std::strcmp(choice, "auto") != 0) {
    const uint32_t cp = map_icon_name(choice);
    if (cp != 0) {
      preferred = cp;
      fallback = cp;
      return;
    }
  }
  const char *name = ha_icon ? ha_icon : "";
  if (starts_with(name, "mdi:")) name += 4;
  if (std::strcmp(name, "solar-power-variant") == 0) {
    preferred = ICON_SOLAR_VARIANT;
    fallback = ICON_SOLAR;
    return;
  }
  if (std::strcmp(name, "heat-pump-outline") == 0) {
    preferred = ICON_HEAT_PUMP_OUTLINE;
    fallback = ICON_HEAT_PUMP;
    return;
  }
  if (std::strcmp(name, "power-socket-de") == 0) {
    preferred = ICON_SOCKET_DE;
    fallback = ICON_SOCKET_EU;
    return;
  }
  const uint32_t cp = map_icon_name(name);
  preferred = cp != 0 ? cp : default_fallback;
  fallback = preferred;
}

inline uint32_t resolve_device_icon(const char *choice, const char *ha_icon, uint32_t fallback = ICON_FLASH) {
  uint32_t pref = fallback;
  uint32_t fb = fallback;
  preferred_icon_pair(choice, ha_icon, pref, fb, fallback);
  return fb;
}

inline float flow_duration_s(float watts, float max_power) {
  const float hi = std::max(MIN_EXPECTED_W + 1.0f, max_power);
  const float t = std::clamp((std::fabs(watts) - MIN_EXPECTED_W) / (hi - MIN_EXPECTED_W), 0.0f, 1.0f);
  return MAX_DURATION_S - t * (MAX_DURATION_S - MIN_DURATION_S);
}

inline void push_ring_arc(FlowState &st, float a0, float a1, Paint p) {
  if (a1 - a0 < 0.5f || st.ring_count >= st.ring_arcs.size()) return;
  if (a0 < 360.0f && a1 > 360.0f) {
    st.ring_arcs[st.ring_count++] = {a0, 360.0f, p};
    if (st.ring_count < st.ring_arcs.size()) {
      st.ring_arcs[st.ring_count++] = {0.0f, a1 - 360.0f, p};
    }
  } else if (a0 >= 360.0f) {
    st.ring_arcs[st.ring_count++] = {a0 - 360.0f, a1 - 360.0f, p};
  } else {
    st.ring_arcs[st.ring_count++] = {a0, a1, p};
  }
}

inline FlowState compute_flows(const RawReadings &in, const Config &cfg) {
  FlowState st;
  st.solar_w = std::max(0.0f, nz(in.solar_w));
  st.solar_secondary_w = nz(in.solar_secondary_w);
  st.solar_icon = in.solar_icon ? in.solar_icon : ICON_SOLAR;
  st.show_solar_secondary = cfg.has_solar_secondary && std::isfinite(in.solar_secondary_w);

  const float grid = cfg.invert_grid ? -nz(in.grid_w) : nz(in.grid_w);
  st.grid_in_w = std::max(0.0f, grid);
  st.grid_out_w = std::max(0.0f, -grid);
  st.grid_outage = cfg.has_grid_outage && in.grid_outage;

  const float batt = cfg.invert_battery ? -nz(in.battery_w) : nz(in.battery_w);
  st.batt_dis_w = std::max(0.0f, batt);
  st.batt_chg_w = std::max(0.0f, -batt);
  st.batt_soc = in.battery_soc;

  // Solar-first power allocation matching power-flow-card-plus.
  st.solar_to_batt = std::min(st.solar_w, st.batt_chg_w);
  st.grid_to_batt = std::min(st.grid_in_w, std::max(0.0f, st.batt_chg_w - st.solar_to_batt));
  const float solar_rem = st.solar_w - st.solar_to_batt;
  st.solar_to_grid = std::min(solar_rem, st.grid_out_w);
  st.batt_to_grid = std::min(st.batt_dis_w, std::max(0.0f, st.grid_out_w - st.solar_to_grid));
  st.solar_to_home = std::max(0.0f, solar_rem - st.solar_to_grid);
  st.batt_to_home = std::max(0.0f, st.batt_dis_w - st.batt_to_grid);
  st.grid_to_home = std::max(0.0f, st.grid_in_w - st.grid_to_batt);

  st.fossil_pct = in.fossil_pct;
  float clean_frac = 0.0f;
  if (cfg.has_fossil_fuel && std::isfinite(in.fossil_pct)) {
    clean_frac = std::clamp(1.0f - in.fossil_pct / 100.0f, 0.0f, 1.0f);
  }
  st.low_carbon_w = st.grid_in_w * clean_frac;
  st.low_carbon_to_home = st.grid_to_home * clean_frac;
  st.fossil_to_home = std::max(0.0f, st.grid_to_home - st.low_carbon_to_home);

  float dev_sum = 0.0f;
  for (int i = 0; i < NUM_DEVICES; ++i) {
    st.device_w[i] = cfg.has_device[i] ? std::max(0.0f, nz(in.device_w[i])) : 0.0f;
    st.device_icon[i] = in.device_icon[i] ? in.device_icon[i] : ICON_FLASH;
    dev_sum += st.device_w[i];
  }

  float raw_home = cfg.has_home && std::isfinite(in.home_w)
                       ? std::max(0.0f, in.home_w)
                       : (st.solar_to_home + st.grid_to_home + st.batt_to_home);
  if (cfg.subtract_individual) raw_home -= dev_sum;
  st.home_w = std::max(0.0f, raw_home);

  // Proportional Home ring segments starting at 270 deg (12 o'clock) clockwise.
  const float feed_total = st.solar_to_home + st.fossil_to_home + st.low_carbon_to_home + st.batt_to_home;
  if (feed_total >= MIN_FLOW_W) {
    float angle = 270.0f;
    const std::pair<float, Paint> parts[4] = {
        {st.solar_to_home, Paint::SOLAR},
        {st.fossil_to_home, Paint::GRID_IN},
        {st.low_carbon_to_home, Paint::LEAF},
        {st.batt_to_home, Paint::BATT_OUT},
    };
    float used = 0.0f;
    int last_active = -1;
    for (int i = 0; i < 4; ++i) {
      if (parts[i].first >= 0.5f) last_active = i;
    }
    for (int i = 0; i < 4; ++i) {
      if (parts[i].first < 0.5f) continue;
      const float span = (i == last_active) ? (360.0f - used) : (360.0f * parts[i].first / feed_total);
      push_ring_arc(st, angle, angle + span, parts[i].second);
      angle += span;
      used += span;
    }
  } else {
    push_ring_arc(st, 0.0f, 360.0f, Paint::BATT_OUT);
  }

  auto set_flow = [&](FlowId id, float w, Paint paint, bool rev = false) {
    const size_t idx = static_cast<size_t>(id);
    st.flow_w[idx] = std::max(0.0f, w);
    st.flow_active[idx] = st.flow_w[idx] >= MIN_FLOW_W;
    st.flow_duration[idx] = flow_duration_s(st.flow_w[idx], cfg.max_power);
    st.flow_paint[idx] = paint;
    st.flow_reverse[idx] = rev;
  };

  set_flow(FlowId::LEAF_GRID, st.low_carbon_w, Paint::LEAF);
  set_flow(FlowId::SOLAR_GRID, st.solar_to_grid, Paint::SOLAR);
  set_flow(FlowId::SOLAR_BATT, st.solar_to_batt, Paint::SOLAR);
  set_flow(FlowId::SOLAR_HOME, st.solar_to_home, Paint::SOLAR);
  set_flow(FlowId::GRID_HOME, st.grid_to_home, Paint::GRID_IN);
  if (st.batt_to_grid > st.grid_to_batt) {
    set_flow(FlowId::GRID_BATT, st.batt_to_grid, Paint::BATT_OUT, true);
  } else {
    set_flow(FlowId::GRID_BATT, st.grid_to_batt, Paint::GRID_IN, false);
  }
  set_flow(FlowId::BATT_HOME, st.batt_to_home, Paint::BATT_OUT);
  set_flow(FlowId::HOME_DEV1, st.device_w[0], Paint::DEV1);
  set_flow(FlowId::HOME_DEV2, st.device_w[1], Paint::DEV2);
  set_flow(FlowId::HOME_DEV3, st.device_w[2], Paint::DEV3);
  set_flow(FlowId::HOME_DEV4, st.device_w[3], Paint::DEV4);
  return st;
}

inline FlowPath make_vh_elbow(float x0, float y0, float x1, float y1, float max_r) {
  FlowPath fp;
  const float dx = x1 - x0;
  const float dy = y1 - y0;
  const float r = std::min({max_r, std::fabs(dx) * 0.5f, std::fabs(dy) * 0.5f});
  if (r < 1.5f) {
    if (std::fabs(dy) >= 0.5f) fp.add({false, {x0, y0}, {x0, y1}, {}, 0, 0, 0});
    if (std::fabs(dx) >= 0.5f) fp.add({false, {x0, y1}, {x1, y1}, {}, 0, 0, 0});
    return fp;
  }
  const float sx = dx >= 0.0f ? 1.0f : -1.0f;
  const float sy = dy >= 0.0f ? 1.0f : -1.0f;
  const float vy = y1 - sy * r;
  const float hx = x0 + sx * r;
  const P center{hx, vy};
  float t0 = 0.0f, t1 = 0.0f;
  if (sy > 0.0f && sx > 0.0f) {
    t0 = 180.0f;
    t1 = 90.0f;
  } else if (sy > 0.0f && sx < 0.0f) {
    t0 = 0.0f;
    t1 = 90.0f;
  } else if (sy < 0.0f && sx > 0.0f) {
    t0 = 180.0f;
    t1 = 270.0f;
  } else {
    t0 = 360.0f;
    t1 = 270.0f;
  }
  if (std::fabs(vy - y0) >= 0.5f) fp.add({false, {x0, y0}, {x0, vy}, {}, 0, 0, 0});
  fp.add({true, {}, {}, center, r, t0, t1});
  if (std::fabs(x1 - hx) >= 0.5f) fp.add({false, {hx, y1}, {x1, y1}, {}, 0, 0, 0});
  return fp;
}

inline FlowPath make_hv_elbow(float x0, float y0, float x1, float y1, float max_r) {
  FlowPath fp = make_vh_elbow(x1, y1, x0, y0, max_r);
  fp.reverse();
  return fp;
}

inline FlowPath make_straight(float x0, float y0, float x1, float y1) {
  FlowPath fp;
  fp.add({false, {x0, y0}, {x1, y1}, {}, 0, 0, 0});
  return fp;
}

inline void append_path(Scene &sc, const FlowPath &fp, int width, Paint paint, bool fg) {
  for (uint8_t i = 0; i < fp.count; ++i) {
    const Seg &s = fp.segs[i];
    if (s.arc) {
      int a0 = int(std::lround(std::min(s.t0_deg, s.t1_deg)));
      int a1 = int(std::lround(std::max(s.t0_deg, s.t1_deg)));
      const int rad = int(std::lround(s.r + width * 0.5f));
      if (fg && sc.fg_arc_count < sc.fg_arcs.size()) {
        sc.fg_arcs[sc.fg_arc_count++] = {s.c, rad, width, a0, a1, paint};
      } else if (!fg && sc.bg_arc_count < sc.bg_arcs.size()) {
        sc.bg_arcs[sc.bg_arc_count++] = {s.c, rad, width, a0, a1, paint};
      }
    } else {
      if (fg && sc.fg_line_count < sc.fg_lines.size()) {
        sc.fg_lines[sc.fg_line_count++] = {s.a, s.b, width, paint};
      } else if (!fg && sc.bg_line_count < sc.bg_lines.size()) {
        sc.bg_lines[sc.bg_line_count++] = {s.a, s.b, width, paint};
      }
    }
  }
}

inline void add_text(Scene &sc, const char *str, FontSlot font, int x, int y, int w, int h, Paint paint,
                     ArrowDir arrow = ArrowDir::NONE, bool center = true) {
  if (!str || str[0] == '\0' || sc.text_count >= sc.texts.size()) return;
  TextPrim &tp = sc.texts[sc.text_count++];
  std::snprintf(tp.text, sizeof(tp.text), "%s", str);
  tp.font = font;
  tp.x = x;
  tp.y = y;
  tp.w = w;
  tp.h = h;
  tp.center = center;
  tp.paint = paint;
  tp.arrow = arrow;
}

inline Scene build_scene(const FlowState &st, const Config &cfg, const FontMetrics &m, int width, int height) {
  Scene sc;
  if (width < 120 || height < 100) return sc;

  const bool show_leaf = cfg.has_fossil_fuel;
  const bool show_solar = cfg.has_solar || cfg.has_solar_secondary || st.solar_w >= MIN_FLOW_W;
  const bool show_grid = cfg.has_grid || st.grid_in_w >= MIN_FLOW_W || st.grid_out_w >= MIN_FLOW_W;
  const bool show_batt = cfg.has_battery || cfg.has_battery_soc || st.batt_dis_w >= MIN_FLOW_W ||
                         st.batt_chg_w >= MIN_FLOW_W;
  const bool show_dev[NUM_DEVICES] = {
      cfg.has_device[0] && (cfg.display_zero || st.device_w[0] >= MIN_FLOW_W),
      cfg.has_device[1] && (cfg.display_zero || st.device_w[1] >= MIN_FLOW_W),
      cfg.has_device[2] && (cfg.display_zero || st.device_w[2] >= MIN_FLOW_W),
      cfg.has_device[3] && (cfg.display_zero || st.device_w[3] >= MIN_FLOW_W),
  };

  const bool has_col3 = show_dev[1] || show_dev[3];
  const int cols = has_col3 ? 4 : 3;
  const int pad_x = std::max(2, width / 96);
  const int pad_y = std::max(3, height / 72);
  const int lbl_h = cfg.show_labels ? m.line_h[static_cast<size_t>(FontSlot::BODY)] + 2 : 0;

  const int avail_w = width - 2 * pad_x;
  const int avail_h = height - 2 * pad_y - (cfg.show_labels ? 2 * lbl_h : 0);

  // Reserve connector spacing proportional to circle size (4*d + 3*0.20*d = 4.60*d, 3*d + 2*0.22*d = 3.44*d).
  const float w_factor = float(cols) + float(cols - 1) * 0.20f;
  const float h_factor = 3.0f + 2.0f * 0.22f;
  const int d_w = int(float(avail_w) / w_factor);
  const int d_h = int(float(avail_h) / h_factor);
  const int d = std::min(d_w, d_h);
  if (d < 36) return sc;

  const int body_h = m.line_h[static_cast<size_t>(FontSlot::BODY)];
  const int title_h = m.line_h[static_cast<size_t>(FontSlot::TITLE)];
  const int icon_s_h = m.line_h[static_cast<size_t>(FontSlot::ICON_SMALL)];
  const int icon_h = m.line_h[static_cast<size_t>(FontSlot::ICON)];

  const bool use_large_font = (3 * title_h + icon_h) <= (d * 88 / 100);
  const FontSlot val_font = use_large_font ? FontSlot::TITLE : FontSlot::BODY;
  const FontSlot ico_font = use_large_font ? FontSlot::ICON : FontSlot::ICON_SMALL;
  const int vh = use_large_font ? title_h : body_h;
  const int ih = use_large_font ? icon_h : icon_s_h;

  // Use natural LVGL line heights when they fit (e.g. 10.1" 3x4), and tighten only the
  // empty vertical ascent/descent leading on compact circles (e.g. 4" full, where BODY
  // line_height is 19 px in LVGL vs ~12 px cap height) so dual Grid/Battery rows fit cleanly.
  const bool loose_dual = (3 * vh + ih) <= (d * 88 / 100);
  const int vh_step = loose_dual ? vh : std::max(12, vh * 75 / 100);
  const int ih_step = loose_dual ? ih : std::max(16, ih * 85 / 100);
  const bool grid_dual = (2 * vh_step + ih_step) <= (d * 88 / 100);
  const bool batt_dual = (3 * vh_step + ih_step) <= (d * 88 / 100);
  const bool dual_rows = grid_dual && batt_dual;

  sc.ok = true;
  sc.circle_d = d;
  sc.dual_rows = dual_rows;
  sc.line_w = std::max(2, d / 36);
  sc.dot_r = std::max(3.0f, float(d) * 0.052f);
  const int border = std::max(2, d / 34);
  const int home_ring_w = std::max(3, border * 2);

  // Spread columns/rows across the tile (capped so connectors remain graceful on ultra-wide panels).
  const float max_gap_x = float(d) * 0.70f;
  const float max_gap_y = float(d) * 0.55f;
  const float gap_x = std::min(max_gap_x, cols > 1 ? float(avail_w - cols * d) / float(cols - 1) : 0.0f);
  const float gap_y = std::min(max_gap_y, float(avail_h - 3 * d) / 2.0f);
  const float used_w = float(cols * d) + float(cols - 1) * gap_x;
  const float used_h = float(3 * d) + 2.0f * gap_y;
  const float x0 = float(pad_x) + (float(avail_w) - used_w) * 0.5f + float(d) * 0.5f;
  const float y0 = float(pad_y + (cfg.show_labels ? lbl_h : 0)) + (float(avail_h) - used_h) * 0.5f + float(d) * 0.5f;

  auto cx = [&](int col) { return x0 + float(col) * (float(d) + gap_x); };
  auto cy = [&](int row) { return y0 + float(row) * (float(d) + gap_y); };

  const float R = float(d) * 0.5f;
  const float off = float(d) * 0.16f;
  const float max_curve = std::min(gap_x, gap_y) * 0.9f;

  const P p_leaf{cx(0), cy(0)};
  const P p_grid{cx(0), cy(1)};
  const P p_solar{cx(1), cy(0)};
  const P p_batt{cx(1), cy(2)};
  const P p_home{cx(2), cy(1)};
  const P p_dev1{cx(2), cy(0)};
  const P p_dev2{cx(3), cy(0)};
  const P p_dev3{cx(2), cy(2)};
  const P p_dev4{cx(3), cy(2)};

  auto add_edge = [&](FlowId id, bool visible, const FlowPath &path) {
    if (!visible) return;
    const size_t idx = static_cast<size_t>(id);
    const bool active = st.flow_active[idx];
    const Paint paint = st.flow_paint[idx];
    int width = sc.line_w;
    if (active && cfg.flow_style == FlowStyle::LINES) {
      if (st.flow_w[idx] >= 2000.0f) {
        width = sc.line_w + 2;
      } else if (st.flow_w[idx] >= 500.0f) {
        width = sc.line_w + 1;
      }
    }
    if (!active) {
      if (cfg.display_zero) append_path(sc, path, sc.line_w, Paint::IDLE, false);
      return;
    }
    append_path(sc, path, width, paint, true);

    FlowPath anim_path = path;
    if (st.flow_reverse[idx]) anim_path.reverse();

    if (cfg.flow_style == FlowStyle::LINES) {
      const P mid = anim_path.at(0.5f);
      const P tan = anim_path.tangent(0.5f);
      const P nrm{-tan.y, tan.x};
      const float al = std::clamp(float(d) * 0.10f, 5.0f, 11.0f);
      const float aw = al * 0.65f;
      if (sc.arrow_count < sc.arrows.size()) {
        sc.arrows[sc.arrow_count++] = {
            {mid.x + tan.x * (al * 0.55f), mid.y + tan.y * (al * 0.55f)},
            {mid.x - tan.x * (al * 0.45f) + nrm.x * aw, mid.y - tan.y * (al * 0.45f) + nrm.y * aw},
            {mid.x - tan.x * (al * 0.45f) - nrm.x * aw, mid.y - tan.y * (al * 0.45f) - nrm.y * aw},
            paint,
        };
      }
    }

    if (sc.flow_count < sc.flows.size()) {
      sc.flows[sc.flow_count++] = {id, anim_path, st.flow_duration[idx], st.flow_w[idx], true, paint};
    }
  };

  // All 11 standard topology connections (drawn underneath circles).
  add_edge(FlowId::LEAF_GRID, show_leaf && show_grid,
           make_straight(p_leaf.x, p_leaf.y + R - 2, p_grid.x, p_grid.y - R + 2));
  add_edge(FlowId::SOLAR_GRID, show_solar && show_grid,
           make_vh_elbow(p_solar.x - off, p_solar.y + R - 2, p_grid.x + R - 2, p_grid.y - off, max_curve));
  add_edge(FlowId::SOLAR_BATT, show_solar && show_batt,
           make_straight(p_solar.x, p_solar.y + R - 2, p_batt.x, p_batt.y - R + 2));
  add_edge(FlowId::SOLAR_HOME, show_solar,
           make_vh_elbow(p_solar.x + off, p_solar.y + R - 2, p_home.x - R + 2, p_home.y - off, max_curve));
  add_edge(FlowId::GRID_HOME, show_grid,
           make_straight(p_grid.x + R - 2, p_grid.y, p_home.x - R + 2, p_home.y));
  add_edge(FlowId::GRID_BATT, show_grid && show_batt,
           make_hv_elbow(p_grid.x + R - 2, p_grid.y + off, p_batt.x - off, p_batt.y - R + 2, max_curve));
  add_edge(FlowId::BATT_HOME, show_batt,
           make_vh_elbow(p_batt.x + off, p_batt.y - R + 2, p_home.x - R + 2, p_home.y + off, max_curve));
  add_edge(FlowId::HOME_DEV1, show_dev[0],
           make_straight(p_home.x, p_home.y - R + 2, p_dev1.x, p_dev1.y + R - 2));
  add_edge(FlowId::HOME_DEV2, show_dev[1],
           make_hv_elbow(p_home.x + R - 2, p_home.y - off, p_dev2.x, p_dev2.y + R - 2, max_curve));
  add_edge(FlowId::HOME_DEV3, show_dev[2],
           make_straight(p_home.x, p_home.y + R - 2, p_dev3.x, p_dev3.y - R + 2));
  add_edge(FlowId::HOME_DEV4, show_dev[3],
           make_hv_elbow(p_home.x + R - 2, p_home.y + off, p_dev4.x, p_dev4.y - R + 2, max_curve));

  // Proportional Home ring arcs (rendered on top of Home circle border).
  const int ring_r = int(std::lround(R));
  for (uint8_t i = 0; i < st.ring_count && sc.ring_count < sc.ring_arcs.size(); ++i) {
    sc.ring_arcs[sc.ring_count++] = {p_home, ring_r, home_ring_w, int(std::lround(st.ring_arcs[i].start_deg)),
                                     int(std::lround(st.ring_arcs[i].end_deg)), st.ring_arcs[i].paint};
  }

  auto add_circle = [&](P center, Paint paint, int bw) {
    if (sc.circle_count < sc.circles.size()) {
      sc.circles[sc.circle_count++] = {center, d, bw, paint};
    }
  };

  auto add_label_outside = [&](P center, const char *lbl, bool above) {
    if (!cfg.show_labels || !lbl || lbl[0] == '\0') return;
    const int lw = int(float(d) * 1.4f);
    const int lx = int(std::lround(center.x)) - lw / 2;
    const int ly = above ? int(std::lround(center.y - R)) - lbl_h : int(std::lround(center.y + R)) + 2;
    add_text(sc, lbl, FontSlot::BODY, lx, ly, lw, body_h, Paint::MUTED);
  };

  char icon_buf[8];
  char val_buf[24];
  char val_buf2[24];
  const int tw = d - 2 * border - 4;

  // Low-carbon Leaf node.
  if (show_leaf) {
    add_circle(p_leaf, Paint::LEAF, border);
    const int total = ih + vh;
    const int ty = int(std::lround(p_leaf.y)) - total / 2;
    encode_utf8(ICON_LEAF, icon_buf, sizeof(icon_buf));
    format_power(st.low_carbon_w, cfg.kilo_threshold, cfg.decimal, val_buf, sizeof(val_buf));
    add_text(sc, icon_buf, ico_font, int(std::lround(p_leaf.x)) - tw / 2, ty, tw, ih, Paint::LEAF);
    add_text(sc, val_buf, val_font, int(std::lround(p_leaf.x)) - tw / 2, ty + ih, tw, vh, Paint::LEAF);
    add_label_outside(p_leaf, cfg.lbl_clean, true);
  }

  // Solar node (secondary on top, icon, primary on bottom).
  if (show_solar) {
    add_circle(p_solar, Paint::SOLAR, border);
    encode_utf8(st.solar_icon, icon_buf, sizeof(icon_buf));
    format_power(st.solar_w, cfg.kilo_threshold, cfg.decimal, val_buf, sizeof(val_buf));
    if (st.show_solar_secondary) {
      format_power(st.solar_secondary_w, cfg.kilo_threshold, cfg.decimal, val_buf2, sizeof(val_buf2));
      const int total = vh + ih + vh;
      const int ty = int(std::lround(p_solar.y)) - total / 2;
      add_text(sc, val_buf2, val_font, int(std::lround(p_solar.x)) - tw / 2, ty, tw, vh, Paint::SOLAR);
      add_text(sc, icon_buf, ico_font, int(std::lround(p_solar.x)) - tw / 2, ty + vh, tw, ih, Paint::SOLAR);
      add_text(sc, val_buf, val_font, int(std::lround(p_solar.x)) - tw / 2, ty + vh + ih, tw, vh, Paint::SOLAR);
    } else {
      const int total = ih + vh;
      const int ty = int(std::lround(p_solar.y)) - total / 2;
      add_text(sc, icon_buf, ico_font, int(std::lround(p_solar.x)) - tw / 2, ty, tw, ih, Paint::SOLAR);
      add_text(sc, val_buf, val_font, int(std::lround(p_solar.x)) - tw / 2, ty + ih, tw, vh, Paint::SOLAR);
    }
    add_label_outside(p_solar, cfg.lbl_solar, true);
  }

  // Grid node (dynamic border/icon, dual-direction export/import when space allows, outage alert).
  if (show_grid) {
    const Paint g_paint = st.grid_outage ? Paint::ALERT
                                         : (st.grid_out_w > st.grid_in_w ? Paint::GRID_OUT : Paint::GRID_IN);
    add_circle(p_grid, g_paint, border);
    encode_utf8(st.grid_outage ? ICON_ALERT : ICON_GRID, icon_buf, sizeof(icon_buf));
    if (grid_dual) {
      format_power(st.grid_out_w, cfg.kilo_threshold, cfg.decimal, val_buf, sizeof(val_buf));
      format_power(st.grid_in_w, cfg.kilo_threshold, cfg.decimal, val_buf2, sizeof(val_buf2));
      const float total = float(ih_step + vh_step + vh_step);
      const float top = p_grid.y - total * 0.5f;
      const int y_ico = int(std::lround(top + float(ih_step) * 0.5f - float(ih) * 0.5f));
      const int y_v1 = int(std::lround(top + float(ih_step) + float(vh_step) * 0.5f - float(vh) * 0.5f));
      const int y_v2 = int(std::lround(top + float(ih_step + vh_step) + float(vh_step) * 0.5f - float(vh) * 0.5f));
      add_text(sc, icon_buf, ico_font, int(std::lround(p_grid.x)) - tw / 2, y_ico, tw, ih, g_paint);
      add_text(sc, val_buf, val_font, int(std::lround(p_grid.x)) - tw / 2, y_v1, tw, vh, Paint::GRID_OUT,
               ArrowDir::LEFT);
      add_text(sc, val_buf2, val_font, int(std::lround(p_grid.x)) - tw / 2, y_v2, tw, vh, Paint::GRID_IN,
               ArrowDir::RIGHT);
    } else {
      const bool exporting = st.grid_out_w > st.grid_in_w;
      format_power(exporting ? st.grid_out_w : st.grid_in_w, cfg.kilo_threshold, cfg.decimal, val_buf, sizeof(val_buf));
      const int total = ih + vh;
      const int ty = int(std::lround(p_grid.y)) - total / 2;
      add_text(sc, icon_buf, ico_font, int(std::lround(p_grid.x)) - tw / 2, ty, tw, ih, g_paint);
      add_text(sc, val_buf, val_font, int(std::lround(p_grid.x)) - tw / 2, ty + ih, tw, vh,
               exporting ? Paint::GRID_OUT : Paint::GRID_IN, exporting ? ArrowDir::LEFT : ArrowDir::RIGHT);
    }
    add_label_outside(p_grid, cfg.lbl_grid, false);
  }

  // Battery node (SoC top, dynamic battery icon, dual-direction charge/discharge when space allows).
  if (show_batt) {
    const bool charging = st.batt_chg_w > st.batt_dis_w;
    const Paint b_paint = charging ? Paint::BATT_IN : Paint::BATT_OUT;
    add_circle(p_batt, b_paint, border);
    encode_utf8(battery_icon(st.batt_soc, charging), icon_buf, sizeof(icon_buf));
    const bool has_soc = std::isfinite(st.batt_soc);
    const bool show_batt_dual = has_soc ? batt_dual : grid_dual;
    if (show_batt_dual) {
      char soc_buf[16];
      format_soc(st.batt_soc, soc_buf, sizeof(soc_buf));
      format_power(st.batt_chg_w, cfg.kilo_threshold, cfg.decimal, val_buf, sizeof(val_buf));
      format_power(st.batt_dis_w, cfg.kilo_threshold, cfg.decimal, val_buf2, sizeof(val_buf2));
      const float total = float((has_soc ? vh_step : 0) + ih_step + vh_step + vh_step);
      float cur = p_batt.y - total * 0.5f;
      if (has_soc) {
        const int y_soc = int(std::lround(cur + float(vh_step) * 0.5f - float(vh) * 0.5f));
        add_text(sc, soc_buf, val_font, int(std::lround(p_batt.x)) - tw / 2, y_soc, tw, vh, Paint::INK);
        cur += float(vh_step);
      }
      const int y_ico = int(std::lround(cur + float(ih_step) * 0.5f - float(ih) * 0.5f));
      add_text(sc, icon_buf, ico_font, int(std::lround(p_batt.x)) - tw / 2, y_ico, tw, ih, b_paint);
      cur += float(ih_step);
      const int y_v1 = int(std::lround(cur + float(vh_step) * 0.5f - float(vh) * 0.5f));
      add_text(sc, val_buf, val_font, int(std::lround(p_batt.x)) - tw / 2, y_v1, tw, vh, Paint::BATT_IN, ArrowDir::DOWN);
      cur += float(vh_step);
      const int y_v2 = int(std::lround(cur + float(vh_step) * 0.5f - float(vh) * 0.5f));
      add_text(sc, val_buf2, val_font, int(std::lround(p_batt.x)) - tw / 2, y_v2, tw, vh, Paint::BATT_OUT, ArrowDir::UP);
    } else {
      char soc_buf[16];
      format_soc(st.batt_soc, soc_buf, sizeof(soc_buf));
      format_power(charging ? st.batt_chg_w : st.batt_dis_w, cfg.kilo_threshold, cfg.decimal, val_buf, sizeof(val_buf));
      const int total = (has_soc ? vh : 0) + ih + vh;
      int ty = int(std::lround(p_batt.y)) - total / 2;
      if (has_soc) {
        add_text(sc, soc_buf, val_font, int(std::lround(p_batt.x)) - tw / 2, ty, tw, vh, Paint::INK);
        ty += vh;
      }
      add_text(sc, icon_buf, ico_font, int(std::lround(p_batt.x)) - tw / 2, ty, tw, ih, b_paint);
      ty += ih;
      add_text(sc, val_buf, val_font, int(std::lround(p_batt.x)) - tw / 2, ty, tw, vh, b_paint,
               charging ? ArrowDir::DOWN : ArrowDir::UP);
    }
    add_label_outside(p_batt, cfg.lbl_battery, false);
  }

  // Home node (border covered by proportional ring_arcs).
  add_circle(p_home, Paint::BATT_OUT, 0);
  encode_utf8(ICON_HOME, icon_buf, sizeof(icon_buf));
  format_power(st.home_w, cfg.kilo_threshold, cfg.decimal, val_buf, sizeof(val_buf));
  {
    const int total = ih + vh;
    const int ty = int(std::lround(p_home.y)) - total / 2;
    add_text(sc, icon_buf, ico_font, int(std::lround(p_home.x)) - tw / 2, ty, tw, ih, Paint::BATT_OUT);
    add_text(sc, val_buf, val_font, int(std::lround(p_home.x)) - tw / 2, ty + ih, tw, vh, Paint::BATT_OUT);
  }

  // Individual Devices 1-4.
  const P dev_pos[NUM_DEVICES] = {p_dev1, p_dev2, p_dev3, p_dev4};
  const Paint dev_paint[NUM_DEVICES] = {Paint::DEV1, Paint::DEV2, Paint::DEV3, Paint::DEV4};
  const bool dev_above[NUM_DEVICES] = {true, true, false, false};
  for (int i = 0; i < NUM_DEVICES; ++i) {
    if (!show_dev[i]) continue;
    add_circle(dev_pos[i], dev_paint[i], border);
    encode_utf8(st.device_icon[i], icon_buf, sizeof(icon_buf));
    format_power(st.device_w[i], cfg.kilo_threshold, cfg.decimal, val_buf, sizeof(val_buf));
    const int total = ih + vh;
    const int ty = int(std::lround(dev_pos[i].y)) - total / 2;
    add_text(sc, icon_buf, ico_font, int(std::lround(dev_pos[i].x)) - tw / 2, ty, tw, ih, dev_paint[i]);
    add_text(sc, val_buf, val_font, int(std::lround(dev_pos[i].x)) - tw / 2, ty + ih, tw, vh, dev_paint[i]);
    add_label_outside(dev_pos[i], cfg.lbl_dev[i], dev_above[i]);
  }

  return sc;
}

}  // namespace pv_flow_layout
