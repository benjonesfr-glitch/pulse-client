#include "modules/ModuleCatalog.hpp"

#include "modules/ModuleCatalogSupport.hpp"

#include "core/ModuleHierarchy.hpp"

namespace pulse {

void registerModuleCatalog(ModuleManager& modules) {
    catalog::registerCatalogCore(modules);
    catalog::registerCatalogPulse(modules);
    catalog::registerCatalogUniversal(modules);
    catalog::registerCatalogGameplay(modules);
    catalog::registerCatalogPractice(modules);
    catalog::registerCatalogSpeedhack(modules);
    catalog::registerCatalogPlayer(modules);
    catalog::registerCatalogCosmetic(modules);
    catalog::registerCatalogEffects(modules);
    catalog::registerCatalogHitboxes(modules);
    catalog::registerCatalogPhysics(modules);
    catalog::registerCatalogStartPositions(modules);
    catalog::registerCatalogInput(modules);
    catalog::registerCatalogReplay(modules);
    catalog::registerCatalogStatus(modules);
    catalog::registerCatalogLabels(modules);
    catalog::registerCatalogDisplay(modules);
    catalog::registerCatalogPerformance(modules);
    catalog::registerCatalogAudio(modules);
    catalog::registerCatalogCreator(modules);
    catalog::registerCatalogSession(modules);
    catalog::registerCatalogUtilities(modules);
    applyModuleHierarchy(modules);
}

} // namespace pulse
