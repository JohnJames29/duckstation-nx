// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/settings.h"
#include "util/switch_input_policy.h"
#include <iostream>
#include <stdexcept>

int main()
{
  Settings settings;
  const MultitapMode modes[] = {MultitapMode::Disabled, MultitapMode::Port1Only,
                               MultitapMode::Port2Only, MultitapMode::BothPorts};
  const bool enabled[][2] = {{false, false}, {true, false}, {false, true}, {true, true}};
  // Physical port order expressed as the saved settings' pad indices.
  const unsigned order[][8] = {{0, 1}, {0, 2, 3, 4, 1}, {0, 1, 5, 6, 7}, {0, 2, 3, 4, 1, 5, 6, 7}};
  const unsigned capacity[] = {2, 5, 5, 8};
  unsigned checks = 0;
  auto check = [&](bool value) { ++checks; if (!value) throw std::runtime_error("multitap settings/routing mismatch"); };
  for (unsigned mode = 0; mode < 4; mode++)
  {
    settings.multitap_mode = modes[mode];
    for (unsigned port = 0; port < 2; port++)
      check(settings.IsMultitapPortEnabled(port) == enabled[mode][port]);
    for (unsigned limit = 1; limit <= 8; limit++)
      for (unsigned pad = 0; pad < 8; pad++)
      {
        int expected = -1;
        for (unsigned player = 0; player < capacity[mode] && player < limit; player++)
          if (order[mode][player] == pad) expected = static_cast<int>(player);
        check(SwitchInputPolicy::PlayerForSlot(pad, settings.IsPort1MultitapEnabled(),
                                               settings.IsPort2MultitapEnabled(), limit) == expected);
      }
  }
  std::cout << "PASS " << checks << " production multitap settings/player routing checks\n";
}
