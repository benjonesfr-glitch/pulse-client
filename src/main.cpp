#include <Geode/Geode.hpp>

#include "app/PulseClient.hpp"

using namespace geode::prelude;

$on_mod(Loaded) {
    pulse::PulseClient::get().initialize();
}
