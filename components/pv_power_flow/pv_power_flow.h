#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::pv_power_flow {

class FlowTile;

// Configurable PV Power Flow plugin for Tessera.
// Drives smooth 25 fps dot animation via Component::loop() (paused during standby,
// backed off automatically when tessera::squeeze reports the screen is busy).
class PvPowerFlow : public Component, public tessera::Plugin {
 public:
  void setup() override;
  void loop() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void on_ready() override;
  void on_standby(bool dark) override;

  void attach(FlowTile *tile);
  void detach(FlowTile *tile);

 private:
  FlowTile *tiles_[16]{};
  bool ready_ = false;
  bool standby_ = false;
  uint32_t last_frame_ms_ = 0;
};

}  // namespace esphome::pv_power_flow
