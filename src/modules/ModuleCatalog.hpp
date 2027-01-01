#pragma once

#include "core/Modules.hpp"

namespace pulse {

// Registers every runtime-backed PULSE module with its settings schema and
// assistance classification. Modules listed here have real hook/overlay
// behaviour; planned features that are not wired yet are deliberately absent
// (see FEATURES.md) so the menu never advertises a switch that does nothing.
void registerModuleCatalog(ModuleManager& modules);

} // namespace pulse
