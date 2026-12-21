#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::pv_power_flow {

class FlowTile;

// Configurable PV Power Flow plugin for Tessera.
// Drives sanctioned 4 fps dot animation via on_interval() and pauses during standby.
class PvPowerFlow : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void on_interval(uint32_t now_ms) override;
  void on_standby(bool dark) override;

  void attach(FlowTile *tile);
  void detach(FlowTile *tile);

 private:
  FlowTile *tiles_[16]{};
  bool standby_ = false;
};

}  // namespace esphome::pv_power_flow
