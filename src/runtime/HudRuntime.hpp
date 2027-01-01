#pragma once

// Runtime entry points for the HUD / status label runtime (task db41d36d).
//
// HudRuntime owns its own `cocos2d::CCLayer` attached to the running scene and
// renders `labels.hud`, `label.custom-text`, `label.custom-formatting` and the
// live `status.*` / `stats.*` readouts. Nothing here mutates gameplay state.

namespace pulse::runtime::hud {

// Creates and schedules the HUD ticker if it is not already running. The
// ticker attaches its label layer to the active scene and hides it outside
// gameplay and while the PULSE overlay panel is open.
void ensure();

// Stops the ticker and releases every label node owned by the runtime.
void shutdown();

} // namespace pulse::runtime::hud
