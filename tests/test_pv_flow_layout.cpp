#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../components/pv_power_flow/pv_flow_layout.h"

namespace fl = pv_flow_layout;

static bool approx(float a, float b, float eps = 0.5f) { return std::fabs(a - b) <= eps; }

static fl::Config full_config() {
  fl::Config cfg;
  cfg.has_solar = true;
  cfg.has_solar_secondary = true;
  cfg.has_grid = true;
  cfg.has_battery = true;
  cfg.has_battery_soc = true;
  cfg.has_home = true;
  cfg.has_fossil_fuel = true;
  cfg.has_grid_outage = true;
  cfg.has_device = {true, true, true, true};
  cfg.display_zero = true;
  cfg.show_labels = false;
  cfg.flow_style = fl::FlowStyle::DOTS;
  cfg.max_power = 12000.0f;
  cfg.kilo_threshold = 1000.0f;
  return cfg;
}

static fl::RawReadings screenshot_readings() {
  fl::RawReadings r;
  r.solar_w = 72.0f;
  r.solar_secondary_w = 29.0f;
  r.grid_w = 23.0f;
  r.battery_w = 540.0f;
  r.battery_soc = 47.0f;
  r.home_w = 623.0f;
  r.fossil_pct = 71.86f;
  r.grid_outage = false;
  r.device_w = {0.0f, 0.0f, 0.0f, 41.0f};
  return r;
}

static void test_unit_parsing_and_formatting() {
  assert(approx(fl::parse_watts("72", "W"), 72.0f));
  assert(approx(fl::parse_watts("1.5", "kW"), 1500.0f));
  assert(approx(fl::parse_watts("0.002", "MW"), 2000.0f));
  assert(approx(fl::parse_watts("500", "mW"), 0.5f, 0.01f));
  assert(std::isnan(fl::parse_watts("unavailable", "W")));
  assert(std::isnan(fl::parse_watts("unknown", "kW")));
  assert(std::isnan(fl::parse_watts("", "W")));

  char buf[24];
  fl::format_power(623.0f, 1000.0f, '.', buf, sizeof(buf));
  assert(std::strcmp(buf, "623 W") == 0);
  fl::format_power(1450.0f, 1000.0f, '.', buf, sizeof(buf));
  assert(std::strcmp(buf, "1.5 kW") == 0);
  fl::format_power(1450.0f, 1000.0f, ',', buf, sizeof(buf));
  assert(std::strcmp(buf, "1,5 kW") == 0);
  fl::format_power(NAN, 1000.0f, '.', buf, sizeof(buf));
  assert(std::strcmp(buf, "--") == 0);
}

static void test_icon_mapping() {
  assert(fl::resolve_device_icon("auto", "mdi:ev-station") == fl::ICON_EV_STATION);
  assert(fl::resolve_device_icon("auto", "mdi:heat-pump-outline") == fl::ICON_HEAT_PUMP);
  assert(fl::resolve_device_icon("auto", "mdi:power-socket-de") == fl::ICON_SOCKET_EU);
  assert(fl::resolve_device_icon("car-electric", "mdi:ev-station") == fl::ICON_CAR_ELECTRIC);
  assert(fl::resolve_device_icon("auto", "mdi:unknown-thing") == fl::ICON_FLASH);
  uint32_t pref = 0, fb = 0;
  fl::preferred_icon_pair("auto", "mdi:solar-power-variant", pref, fb);
  assert(pref == fl::ICON_SOLAR_VARIANT && fb == fl::ICON_SOLAR);
  fl::preferred_icon_pair("auto", "mdi:heat-pump-outline", pref, fb);
  assert(pref == fl::ICON_HEAT_PUMP_OUTLINE && fb == fl::ICON_HEAT_PUMP);
  fl::preferred_icon_pair("auto", "mdi:power-socket-de", pref, fb);
  assert(pref == fl::ICON_SOCKET_DE && fb == fl::ICON_SOCKET_EU);
  assert(fl::battery_icon(47.0f, false) == fl::ICON_BATT_10 + 4);
  assert(fl::battery_icon(47.0f, true) == fl::ICON_BATT_CHARGING);
  assert(fl::battery_icon(0.0f, false) == fl::ICON_BATT_EMPTY);
  assert(fl::battery_icon(100.0f, false) == fl::ICON_BATT_FULL);
}

static void test_screenshot_math_and_ring() {
  fl::Config cfg = full_config();
  fl::RawReadings raw = screenshot_readings();
  fl::FlowState st = fl::compute_flows(raw, cfg);

  assert(approx(st.solar_w, 72.0f));
  assert(st.show_solar_secondary && approx(st.solar_secondary_w, 29.0f));
  assert(approx(st.grid_in_w, 23.0f));
  assert(approx(st.grid_out_w, 0.0f));
  assert(approx(st.batt_dis_w, 540.0f));
  assert(approx(st.batt_chg_w, 0.0f));
  assert(approx(st.home_w, 623.0f));
  assert(approx(st.low_carbon_w, 23.0f * (1.0f - 0.7186f), 0.1f));
  assert(approx(st.solar_to_home, 72.0f));
  assert(approx(st.grid_to_home, 23.0f));
  assert(approx(st.batt_to_home, 540.0f));

  float arc_sum = 0.0f;
  for (uint8_t i = 0; i < st.ring_count; ++i) {
    assert(st.ring_arcs[i].start_deg >= 0.0f && st.ring_arcs[i].start_deg <= 360.0f);
    assert(st.ring_arcs[i].end_deg >= st.ring_arcs[i].start_deg && st.ring_arcs[i].end_deg <= 360.0f);
    arc_sum += (st.ring_arcs[i].end_deg - st.ring_arcs[i].start_deg);
  }
  assert(approx(arc_sum, 360.0f, 0.5f));
}

static void test_sign_inversion_and_outage() {
  fl::Config cfg = full_config();
  cfg.invert_grid = true;
  cfg.invert_battery = true;
  fl::RawReadings raw;
  raw.solar_w = 4000.0f;
  raw.grid_w = 1000.0f;     // inverted -> exporting 1000 W
  raw.battery_w = 1500.0f;  // inverted -> charging 1500 W
  raw.grid_outage = true;
  raw.home_w = NAN;
  cfg.has_home = false;

  fl::FlowState st = fl::compute_flows(raw, cfg);
  assert(st.grid_outage);
  assert(approx(st.grid_out_w, 1000.0f));
  assert(approx(st.batt_chg_w, 1500.0f));
  assert(approx(st.solar_to_batt, 1500.0f));
  assert(approx(st.solar_to_grid, 1000.0f));
  assert(approx(st.solar_to_home, 1500.0f));
  assert(approx(st.home_w, 1500.0f));
}

static void verify_scene_bounds(const char *label, int w, int h, const fl::FontMetrics &m, bool expect_dual) {
  fl::Config cfg = full_config();
  fl::FlowState st = fl::compute_flows(screenshot_readings(), cfg);
  fl::Scene sc = fl::build_scene(st, cfg, m, w, h);
  assert(sc.ok);
  assert(sc.circle_count == 9);
  assert(sc.dual_rows == expect_dual);

  for (uint8_t i = 0; i < sc.circle_count; ++i) {
    const fl::CirclePrim &c = sc.circles[i];
    const float r = c.d * 0.5f;
    assert(c.c.x - r >= -1.0f && c.c.x + r <= w + 1.0f);
    assert(c.c.y - r >= -1.0f && c.c.y + r <= h + 1.0f);
    for (uint8_t j = i + 1; j < sc.circle_count; ++j) {
      const fl::CirclePrim &o = sc.circles[j];
      const float dx = c.c.x - o.c.x;
      const float dy = c.c.y - o.c.y;
      const float dist = std::sqrt(dx * dx + dy * dy);
      assert(dist >= c.d + 10.0f);
    }
  }

  for (uint8_t i = 0; i < sc.flow_count; ++i) {
    const fl::FlowPath &fp = sc.flows[i].path;
    assert(fp.total_length() > 5.0f);
    // Verify continuity across segment joins.
    for (uint8_t s = 0; s + 1 < fp.count; ++s) {
      const fl::P end_a = fp.segs[s].at(1.0f);
      const fl::P start_b = fp.segs[s + 1].at(0.0f);
      assert(approx(end_a.x, start_b.x, 0.75f));
      assert(approx(end_a.y, start_b.y, 0.75f));
    }
  }

  for (uint8_t i = 0; i < sc.ring_count; ++i) {
    assert(sc.ring_arcs[i].start_deg >= 0 && sc.ring_arcs[i].end_deg <= 360);
    assert(sc.ring_arcs[i].end_deg >= sc.ring_arcs[i].start_deg);
  }

  std::printf("OK %-22s %4dx%-4d d=%3d dual=%d flows=%u arcs=%u texts=%u\n", label, w, h, sc.circle_d,
              int(sc.dual_rows), unsigned(sc.flow_count), unsigned(sc.ring_count), unsigned(sc.text_count));
}

static void test_lines_mode_arrows() {
  fl::Config cfg = full_config();
  cfg.flow_style = fl::FlowStyle::LINES;
  fl::FontMetrics m;
  fl::FlowState st = fl::compute_flows(screenshot_readings(), cfg);
  fl::Scene sc = fl::build_scene(st, cfg, m, 723, 463);
  assert(sc.ok);
  assert(sc.arrow_count == sc.flow_count && sc.arrow_count > 0);
}

int main() {
  test_unit_parsing_and_formatting();
  test_icon_mapping();
  test_screenshot_math_and_ring();
  test_sign_inversion_and_outage();
  test_lines_mode_arrows();

  // Real LVGL line heights (size * 1.172 for text fonts, size for icon fonts — matches Tessera test_energy_card.cpp).
  fl::FontMetrics guition_m{{19, 21, 26, 42}};
  fl::FontMetrics panel10_m{{16, 19, 23, 37}};

  verify_scene_bounds("guition-2x2-compact", 424, 244, guition_m, false);
  verify_scene_bounds("guition-full-pagebar", 424, 341, guition_m, false);
  verify_scene_bounds("guition-full-nopbar", 424, 384, guition_m, false);
  {
    fl::Config cfg = full_config();
    fl::FlowState st = fl::compute_flows(screenshot_readings(), cfg);
    fl::Scene sc = fl::build_scene(st, cfg, guition_m, 424, 384);
    assert(sc.circle_d >= 88);
    assert(!sc.dual_rows);

    // Idle 0 W grid/battery should show no misleading direction arrow on compact circles.
    fl::RawReadings idle = screenshot_readings();
    idle.grid_w = 0.0f;
    idle.battery_w = 0.0f;
    fl::Scene sc_idle = fl::build_scene(fl::compute_flows(idle, cfg), cfg, guition_m, 424, 384);
    int arrow_texts = 0;
    for (uint8_t i = 0; i < sc_idle.text_count; ++i) {
      if (sc_idle.texts[i].arrow != fl::ArrowDir::NONE) ++arrow_texts;
    }
    assert(arrow_texts == 0);
  }
  verify_scene_bounds("10in-3x4", 723, 463, panel10_m, true);
  verify_scene_bounds("10in-full", 1230, 714, panel10_m, true);

  std::printf("ALL PV_FLOW_LAYOUT TESTS PASSED\n");
  return 0;
}
