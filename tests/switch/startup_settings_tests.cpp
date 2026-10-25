// SPDX-License-Identifier: GPL-3.0-or-later
// Exercises the actual settings container used by native controller startup.
#include "common/memory_settings_interface.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>
static unsigned checks=0;
#define CHECK(x) do {++checks; if(!(x)) throw std::runtime_error(#x);} while(0)
int main()
{
  MemorySettingsInterface saved;
  saved.SetStringValue("Pad1","Type","AnalogController");
  saved.SetStringList("Pad1","Cross",{"P0/B","P0/ZR"});
  saved.SetStringValue("Pad1","Circle","");
  const auto original=saved.GetKeyValueList("Pad1");
  for(unsigned pass=0;pass<64;pass++) {
    // This exact call pattern crashed Candidate 1 before the first frame.
    MemorySettingsInterface resolved;
    resolved.SetKeyValueList("Pad1",saved.GetKeyValueList("Pad1"));
    CHECK(resolved.GetStringValue("Pad1","Type")=="AnalogController");
    auto bindings=resolved.GetStringList("Pad1","Cross"); std::sort(bindings.begin(),bindings.end());
    CHECK((bindings==std::vector<std::string>{"P0/B","P0/ZR"}));
    CHECK(resolved.ContainsValue("Pad1","Circle"));
    CHECK(resolved.GetStringValue("Pad1","Circle")=="");
    resolved.SetStringValue("Pad1","Cross","P0/A");
    CHECK(saved.GetKeyValueList("Pad1")==original);
    resolved.SetKeyValueList("Pad1",{{"Start","P0/Plus"}});
    CHECK(!resolved.ContainsValue("Pad1","Cross"));
    CHECK(resolved.GetStringValue("Pad1","Start")=="P0/Plus");
    resolved.SetKeyValueList("Pad1",{});
    CHECK(resolved.GetKeyValueList("Pad1").empty());
    resolved.SetKeyValueList("Pad2",saved.GetKeyValueList("Pad2"));
    CHECK(resolved.GetKeyValueList("Pad2").empty());
    for(unsigned player=1;player<=8;player++) {
      const std::string section="Pad"+std::to_string(player);
      resolved.SetKeyValueList(section.c_str(),{{"Type","DigitalController"}});
      CHECK(resolved.GetStringValue(section.c_str(),"Type")=="DigitalController");
    }
  }
  std::cout<<"PASS "<<checks<<" production settings checks: fresh/empty sections, replacement, duplicate bindings, explicit unbound, eight players, repeated startup, and saved settings unchanged.\n";
}
