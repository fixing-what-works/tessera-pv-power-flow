# Changelog

## 0.1.0

- Initial release of the configurable `pv_power_flow` Tessera plugin (Plugin API `0.27`).
- Adds single-canvas LVGL 9 rendering with curved quarter-turn connectors and proportional multi-segment Home ring.
- Supports primary + secondary solar, low-carbon grid leaf node, grid outage alert, battery SoC with dynamic icons, and 4 configurable individual device nodes.
- Adds 4 fps `on_interval` moving dots (paused in standby), calm `lines` with directional arrows, and `static` flow styles.
- Includes live unit scaling (`W`, `kW`, `MW`, `mW`), Light/Dark theme support, responsive dual-direction/compact circle layouts, and C++17 host unit tests.
