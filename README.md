# PV Power Flow

A configurable power flow diagram plugin for [Tessera](https://github.com/MaxGramser/homeassistant_espscreen) ESP32 touchscreens.

Unlike Tessera's built-in `screen.energy` card (which reads fixed Home Assistant Energy Dashboard settings), **PV Power Flow** lets you choose every sensor directly inside Tessera's visual editor using Plugin API `0.27` — with **no firmware rebuild** when changing entities, icons, or display options.

## Previews

| 4-inch full page (`480×480`, `full` `2×3`) | 10.1-inch panel (`1280×800`, `3×4` on `5×6`) |
| :---: | :---: |
| ![4-inch full-page preview](images/preview-4inch.jpg) | ![10.1-inch 3x4 preview](images/preview-10inch.jpg) |

*Mockups showing dark-mode styling, `solar-power-variant` / `heat-pump-outline` / `power-socket-de` optional icons, crisp directional arrows, proportional Home ring, and curved quarter-turn flow paths.*

## Features

- **Primary + secondary solar** (e.g. DC PV power and AC microinverter power stacked inside the solar circle)
- **Low-carbon grid leaf node** computed from a grid fossil-fuel percentage sensor (`grid_import * (1 - fossil% / 100)`)
- **Grid import / export & outage alert** (`binary_sensor` turns the grid circle into a red alert icon when `off`)
- **Battery power + SoC** with dynamic 10%-step / charging battery icons
- **Home load override & proportional multi-segment ring** split across Solar, Fossil Grid, Low-Carbon Grid, and Battery
- **Up to 4 individual devices** (e.g. EV wallbox, socket charger, heat pump, inverter losses) with automatic `W`/`kW`/`MW` scaling and auto-mapped or custom icons
- **Single-canvas LVGL 9 renderer** with curved quarter-turn connectors, Light/Dark theme support, and low PSRAM memory footprint (`4096` B budget)
- **Three flow styles**: smooth animated dots (25 fps via `Component::loop()`, paused in standby and auto-throttled when busy), calm lines with directional arrows, or static lines
- **Optional exact icons**: automatically detects `solar-power-variant`, `heat-pump-outline`, and `power-socket-de` if added under **Screen settings → Icons**, cleanly falling back to built-in equivalents otherwise
- **Responsive layout**: full dual-direction Grid & Battery readouts on 4" `full` (`2×3`) and 10.1" `3×4` tiles, graceful active-direction fallback on tighter `2×2` tiles

## Recommended Tile Sizes

| Screen | Resolution / Grid | Recommended Span | Notes |
| --- | --- | --- | --- |
| 4-inch square (e.g. Guition 480×480) | `480×480`, `2×3` | `full` (`2×3`) | Dual-direction Grid & Battery, best readability (`d ≈ 91 px`) |
| 10.1-inch wide (e.g. JC8012P4A1 V3) | `1280×800`, `5×6` | `3×4` | Matches `1.56:1` aspect ratio with large icons & dual-direction values (`d ≈ 128 px`) |

Turning off page buttons in Tessera recovers extra vertical pixels for larger circles.

## Set up

### Install directly from GitHub (Add with a link)

1. Open **Tessera → Plugins** in Home Assistant.
2. Click **Add with a link** and paste:
   ```text
   https://github.com/fixing-what-works/tessera-pv-power-flow
   ```
3. Because this repository has no tagged release yet, Tessera automatically tracks the default branch (`main`) and labels it **Test**.
4. Add **PV Power Flow** to your target screen(s) and build/flash via the screen's **Plugins** tab.
5. Open the **Layout** editor, place **PV Power Flow** (`full` on 4", `3×4` on 10.1"), and bind your entities in the inspector.

To pull a newer commit immediately after a push, open the plugin's details on the screen's **Plugins** tab and click **Build again** (otherwise Tessera polls GitHub at most once per hour and offers an update when available).

### Alternative: Install from a local test folder

For offline/local iteration without pushing to GitHub, copy this repository into your Home Assistant config directory at:

```text
/config/tessera-plugins/pv_power_flow/
```

Make sure `tessera-plugin.yaml`, `plugin.yaml`, `components/pv_power_flow/`, and `translations/en.json` sit directly inside that folder. **PV Power Flow** will appear in **Tessera → Plugins** with the **Test** label.

## Options

All 24 tile options are configured live in the Tessera editor:

- **Core sources**: `solar`, `solar_secondary`, `grid`, `battery`, `battery_soc`, `home`
- **Grid & carbon**: `fossil_fuel`, `grid_outage`
- **Individual devices**: `device_1`–`device_4` and matching `device_1_icon`–`device_4_icon` (`auto` reads Home Assistant's `icon` attribute)
- **Display & behavior**: `invert_grid`, `invert_battery`, `subtract_individual`, `display_zero`, `show_labels`, `flow_style` (`dots`, `lines`, `static`), `max_power`, `kilo_threshold`

## Development & Tests

Run the standalone C++17 layout and power-routing tests:

```sh
g++ -std=c++17 -Wall -Wextra -Werror -O2 tests/test_pv_flow_layout.cpp -o test_layout
./test_layout
```

Run Tessera's plugin checker from the `tessera-plugins` repository:

```sh
python3 tools/check.py path/to/pv_power_flow
```
