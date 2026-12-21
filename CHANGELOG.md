# Changelog

## 0.2.2

- Keeps 4-inch circles clean and uncrowded with a single active-direction value and crisp `12 px` shaft-and-chevron arrow (`→`/`←` for Grid, `↑`/`↓` for Battery), while 10.1" panels continue showing both directions.
- Hides the direction arrow when Grid or Battery power is `0 W` (idle) on single-row circles.

## 0.2.1

- Fixes dual-direction Grid & Battery rows collapsing to a single value on 4-inch screens (real LVGL `BODY` line height is `19 px`, not `16 px`), tightening only the empty vertical font leading on compact circles while leaving 10.1" spacing unchanged.
- Slightly refines arrow length/gap inside circles under `105 px` so dual rows with arrows stay cleanly inside the circular rim.
- Updates host unit tests to use real LVGL `1.172×` text line heights.

## 0.2.0

- Upgrades animated dot motion from 4 fps (`on_interval`) to smooth 25 fps (`Component::loop()`, paused in standby and auto-throttled via `tessera::squeeze`).
- Replaces tiny triangle direction arrows with crisp 11 px shaft-and-chevron vector arrows (`←`, `→`, `↑`, `↓`) readable on 4" screens.
- Widens circle layout slightly on 4" `full` (`2×3`) tiles for cleaner margin around dual-direction Grid & Battery readouts.
- Automatically uses optional screen-installed icons (`solar-power-variant`, `heat-pump-outline`, `power-socket-de`) via `tessera::ui::covers()`, falling back to built-in equivalents when absent.

## 0.1.0

- Initial release of the configurable `pv_power_flow` Tessera plugin (Plugin API `0.27`).
- Adds single-canvas LVGL 9 rendering with curved quarter-turn connectors and proportional multi-segment Home ring.
- Supports primary + secondary solar, low-carbon grid leaf node, grid outage alert, battery SoC with dynamic icons, and 4 configurable individual device nodes.
- Adds 4 fps `on_interval` moving dots (paused in standby), calm `lines` with directional arrows, and `static` flow styles.
- Includes live unit scaling (`W`, `kW`, `MW`, `mW`), Light/Dark theme support, responsive dual-direction/compact circle layouts, and C++17 host unit tests.
