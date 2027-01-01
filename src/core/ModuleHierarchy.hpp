#pragma once

#include "core/Modules.hpp"

namespace pulse {

// Applies the presentation hierarchy to the registered module catalog:
//  - long catalog names are shortened to concise human labels,
//  - setting-like modules are attached to a parent module (def.parentId) so
//    they render inside the parent's settings popover instead of as separate
//    top-level cheats,
//  - primary numeric settings are named on the parent (def.valueKey).
// Module ids never change: configs, profiles and keybinds keep working.
void applyModuleHierarchy(ModuleManager& modules);

} // namespace pulse
