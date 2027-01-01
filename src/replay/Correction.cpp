#include "replay/Correction.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <set>

namespace pulse {

namespace {

constexpr std::int64_t kMaxTick = static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max());

std::vector<std::uint32_t> sortedUnique(std::vector<std::uint32_t> ticks) {
    std::sort(ticks.begin(), ticks.end());
    ticks.erase(std::unique(ticks.begin(), ticks.end()), ticks.end());
    return ticks;
}

struct NearestResult {
    std::uint32_t tick = 0;
    std::uint64_t distance = std::numeric_limits<std::uint64_t>::max();
    bool within = false;
};

// Nearest reference tick; ties always resolve to the earlier tick.
NearestResult nearestReference(std::uint32_t tick, const std::vector<std::uint32_t>& sortedRefs, std::uint32_t tolerance) {
    NearestResult result;
    if (sortedRefs.empty()) return result;
    auto lower = std::lower_bound(sortedRefs.begin(), sortedRefs.end(), tick);
    auto consider = [&](std::uint32_t ref) {
        std::uint64_t distance = tick >= ref ? static_cast<std::uint64_t>(tick - ref) : static_cast<std::uint64_t>(ref - tick);
        if (distance < result.distance || (distance == result.distance && ref < result.tick)) {
            result.tick = ref;
            result.distance = distance;
        }
    };
    if (lower != sortedRefs.end()) consider(*lower);
    if (lower != sortedRefs.begin()) consider(*(lower - 1));
    result.within = result.distance <= tolerance;
    return result;
}

std::string timingLabel(bool matched, std::int64_t delta) {
    if (!matched) return "out of tolerance";
    if (delta == 0) return "on time";
    if (delta > 0) return "late +" + std::to_string(delta);
    return "early " + std::to_string(delta);
}

bool playerAllowed(PlayerScope scope, std::uint8_t player) {
    switch (scope) {
        case PlayerScope::Both: return true;
        case PlayerScope::P1: return player == 1;
        case PlayerScope::P2: return player == 2;
    }
    return false;
}

bool sectionAllows(const CorrectionSettings& settings, std::uint32_t tick) {
    if (!settings.sectionOnly) return true;
    if (settings.sectionEndTick < settings.sectionStartTick) return false;
    return tick >= settings.sectionStartTick && tick <= settings.sectionEndTick;
}

// Deterministic percentage gate: for `ordinal` (0-based) out of N matched
// events, exactly floor(N * percent / 100) are selected over the full range.
bool percentGate(std::uint64_t ordinal, std::uint8_t percent) {
    if (percent == 0) return false;
    if (percent >= 100) return true;
    std::uint64_t before = (ordinal * percent) / 100;
    std::uint64_t after = ((ordinal + 1) * percent) / 100;
    return after > before;
}

bool sameChannel(const ReplayEvent& a, const ReplayEvent& b) {
    return a.player == b.player && a.button == b.button;
}

std::size_t findReleaseIndex(const std::vector<ReplayEvent>& events, std::size_t pressIndex) {
    if (pressIndex >= events.size() || !events[pressIndex].down) return std::string::npos;
    for (std::size_t j = pressIndex + 1; j < events.size(); ++j) {
        if (!sameChannel(events[pressIndex], events[j])) continue;
        return events[j].down ? std::string::npos : j;
    }
    return std::string::npos;
}

struct EventKey {
    std::uint32_t tick;
    std::uint8_t player;
    std::uint8_t button;
    bool down;
    bool operator<(const EventKey& other) const {
        if (tick != other.tick) return tick < other.tick;
        if (player != other.player) return player < other.player;
        if (button != other.button) return button < other.button;
        return down < other.down;
    }
};

EventKey keyOf(const ReplayEvent& event) {
    return EventKey{event.tick, event.player, event.button, event.down};
}

EventKey keyFor(const ReplayEvent& event, std::uint32_t tick) {
    return EventKey{tick, event.player, event.button, event.down};
}

struct PlannedChange {
    std::size_t index = 0;
    std::uint32_t newTick = 0;
};

// Applies a list of planned groups (each group is a set of simultaneous
// tick changes, e.g. a press and its paired release). Groups whose result
// would collide with an existing event key or cross a neighbouring event on
// the same channel are rejected, keeping the original ticks for that group.
// `skipped` receives the number of rejected groups; `applied` the number of
// applied changes whose tick actually changed.
std::optional<Replay> applyPlannedGroups(const Replay& recorded,
                                         std::vector<std::vector<PlannedChange>>& groups,
                                         bool preserveSpacing,
                                         std::size_t* appliedOut,
                                         std::size_t* skippedOut) {
    Replay out = recorded;
    const auto& original = recorded.events;
    std::set<std::size_t> plannedIndices;
    for (const auto& group : groups) {
        for (const auto& change : group) plannedIndices.insert(change.index);
    }
    std::set<EventKey> occupied;
    for (std::size_t i = 0; i < original.size(); ++i) {
        if (!plannedIndices.contains(i)) occupied.insert(keyOf(original[i]));
    }
    std::size_t applied = 0;
    std::size_t skipped = 0;
    for (const auto& group : groups) {
        if (group.empty()) continue;
        std::set<std::size_t> groupIndices;
        for (const auto& change : group) groupIndices.insert(change.index);
        bool ok = true;
        std::vector<EventKey> keys;
        keys.reserve(group.size());
        for (const auto& change : group) {
            const auto& event = original[change.index];
            EventKey key = keyFor(event, change.newTick);
            if (occupied.contains(key)) {
                ok = false;
                break;
            }
            for (const auto& other : keys) {
                if (other.tick == key.tick && other.player == key.player && other.button == key.button && other.down == key.down) {
                    ok = false;
                    break;
                }
            }
            if (!ok) break;
            // Channel order bounds: with spacing preservation on, an event must
            // stay between its same-channel neighbours in the original timeline.
            if (preserveSpacing) {
                for (std::size_t j = change.index; j > 0;) {
                    --j;
                    if (!sameChannel(original[j], event)) continue;
                    if (!groupIndices.contains(j) && change.newTick < original[j].tick) ok = false;
                    break;
                }
                if (!ok) break;
                for (std::size_t j = change.index + 1; j < original.size(); ++j) {
                    if (!sameChannel(original[j], event)) continue;
                    if (!groupIndices.contains(j) && change.newTick > original[j].tick) ok = false;
                    break;
                }
                if (!ok) break;
            }
            keys.push_back(key);
        }
        if (!ok) {
            ++skipped;
            continue;
        }
        for (const auto& change : group) {
            if (out.events[change.index].tick != change.newTick) {
                out.events[change.index].tick = change.newTick;
                out.events[change.index].origin = static_cast<std::uint8_t>(ReplayOrigin::Corrected);
                ++applied;
            }
            occupied.insert(keyFor(original[change.index], change.newTick));
        }
    }
    std::sort(out.events.begin(), out.events.end(), replayEventLess);
    std::uint32_t maxTick = 0;
    for (const auto& event : out.events) maxTick = std::max(maxTick, event.tick);
    out.metadata.durationTicks = std::max(out.metadata.durationTicks, maxTick);
    if (!ReplayCodec::validate(out)) return std::nullopt;
    if (appliedOut) *appliedOut = applied;
    if (skippedOut) *skippedOut = skipped;
    return out;
}

} // namespace

CorrectionSettings CorrectionEngine::normalizeSettings(CorrectionSettings settings) {
    settings.pressToleranceTicks = std::clamp(settings.pressToleranceTicks, kCorrectionMinToleranceTicks, kCorrectionMaxToleranceTicks);
    settings.releaseToleranceTicks = std::clamp(settings.releaseToleranceTicks, kCorrectionMinToleranceTicks, kCorrectionMaxToleranceTicks);
    if (settings.correctionPercent > 100) settings.correctionPercent = 100;
    return settings;
}

std::vector<TimingComparison> CorrectionEngine::analyze(const Replay& recorded,
                                                        const std::vector<std::uint32_t>& referencePressTicks,
                                                        const CorrectionSettings& rawSettings) {
    const CorrectionSettings settings = normalizeSettings(rawSettings);
    const auto refs = sortedUnique(referencePressTicks);
    std::vector<TimingComparison> comparisons;
    std::uint64_t matchedOrdinal = 0;
    for (const auto& event : recorded.events) {
        if (!event.down || !settings.correctPresses) continue;
        if (!playerAllowed(settings.playerScope, event.player)) continue;
        if (!sectionAllows(settings, event.tick)) continue;
        TimingComparison comparison;
        comparison.recordedTick = event.tick;
        comparison.correctedTick = event.tick;
        comparison.isRelease = false;
        comparison.player = event.player;
        comparison.button = event.button;
        NearestResult nearest = nearestReference(event.tick, refs, settings.pressToleranceTicks);
        if (refs.empty()) {
            comparison.referenceTick = event.tick;
            comparison.deltaTicks = 0;
            comparison.label = timingLabel(false, 0);
        } else {
            comparison.referenceTick = nearest.tick;
            comparison.deltaTicks = static_cast<std::int64_t>(event.tick) - static_cast<std::int64_t>(nearest.tick);
            comparison.matched = nearest.within;
            comparison.late = nearest.within && comparison.deltaTicks > 0;
            comparison.early = nearest.within && comparison.deltaTicks < 0;
            comparison.label = timingLabel(nearest.within, comparison.deltaTicks);
            if (nearest.within) {
                comparison.correctedTick = nearest.tick;
                comparison.selectedByPercent = percentGate(matchedOrdinal, settings.correctionPercent);
                ++matchedOrdinal;
            }
        }
        comparisons.push_back(std::move(comparison));
    }
    return comparisons;
}

std::vector<TimingComparison> CorrectionEngine::analyze(const Replay& recorded,
                                                        const ReferenceTiming& reference,
                                                        const CorrectionSettings& rawSettings) {
    const CorrectionSettings settings = normalizeSettings(rawSettings);
    const auto pressRefs = sortedUnique(reference.pressTicks);
    const auto releaseRefs = sortedUnique(reference.releaseTicks);
    std::vector<TimingComparison> comparisons;
    std::uint64_t pressOrdinal = 0;
    std::uint64_t releaseOrdinal = 0;
    for (const auto& event : recorded.events) {
        if (!playerAllowed(settings.playerScope, event.player)) continue;
        if (!sectionAllows(settings, event.tick)) continue;
        if (event.down) {
            if (!settings.correctPresses) continue;
            TimingComparison comparison;
            comparison.recordedTick = event.tick;
            comparison.correctedTick = event.tick;
            comparison.isRelease = false;
            comparison.player = event.player;
            comparison.button = event.button;
            NearestResult nearest = nearestReference(event.tick, pressRefs, settings.pressToleranceTicks);
            if (pressRefs.empty()) {
                comparison.referenceTick = event.tick;
                comparison.label = timingLabel(false, 0);
            } else {
                comparison.referenceTick = nearest.tick;
                comparison.deltaTicks = static_cast<std::int64_t>(event.tick) - static_cast<std::int64_t>(nearest.tick);
                comparison.matched = nearest.within;
                comparison.late = nearest.within && comparison.deltaTicks > 0;
                comparison.early = nearest.within && comparison.deltaTicks < 0;
                comparison.label = timingLabel(nearest.within, comparison.deltaTicks);
                if (nearest.within) {
                    comparison.correctedTick = nearest.tick;
                    comparison.selectedByPercent = percentGate(pressOrdinal, settings.correctionPercent);
                    ++pressOrdinal;
                }
            }
            comparisons.push_back(std::move(comparison));
        } else {
            if (!settings.correctReleases || releaseRefs.empty()) continue;
            TimingComparison comparison;
            comparison.recordedTick = event.tick;
            comparison.correctedTick = event.tick;
            comparison.isRelease = true;
            comparison.player = event.player;
            comparison.button = event.button;
            NearestResult nearest = nearestReference(event.tick, releaseRefs, settings.releaseToleranceTicks);
            comparison.referenceTick = nearest.tick;
            comparison.deltaTicks = static_cast<std::int64_t>(event.tick) - static_cast<std::int64_t>(nearest.tick);
            comparison.matched = nearest.within;
            comparison.late = nearest.within && comparison.deltaTicks > 0;
            comparison.early = nearest.within && comparison.deltaTicks < 0;
            comparison.label = timingLabel(nearest.within, comparison.deltaTicks);
            if (nearest.within) {
                comparison.correctedTick = nearest.tick;
                comparison.selectedByPercent = percentGate(releaseOrdinal, settings.correctionPercent);
                ++releaseOrdinal;
            }
            comparisons.push_back(std::move(comparison));
        }
    }
    return comparisons;
}

Replay CorrectionEngine::generateCorrected(const Replay& recorded,
                                           const std::vector<std::uint32_t>& referencePressTicks,
                                           const CorrectionSettings& rawSettings) {
    return generateCorrected(recorded, ReferenceTiming{referencePressTicks, {}}, rawSettings);
}

Replay CorrectionEngine::generateCorrected(const Replay& recorded,
                                           const ReferenceTiming& reference,
                                           const CorrectionSettings& rawSettings) {
    const CorrectionSettings settings = normalizeSettings(rawSettings);
    if (settings.mode == CorrectionMode::Analysis || settings.mode == CorrectionMode::ManualSnap) {
        return recorded;
    }
    const auto pressRefs = sortedUnique(reference.pressTicks);
    const auto releaseRefs = sortedUnique(reference.releaseTicks);
    const auto& events = recorded.events;
    std::vector<std::vector<PlannedChange>> groups;
    std::uint64_t pressOrdinal = 0;
    std::uint64_t releaseOrdinal = 0;
    const bool independentReleases = settings.correctReleases && !settings.preserveHoldDuration && !releaseRefs.empty();

    for (std::size_t i = 0; i < events.size(); ++i) {
        const auto& event = events[i];
        if (!playerAllowed(settings.playerScope, event.player)) continue;
        if (!sectionAllows(settings, event.tick)) continue;
        if (event.down) {
            if (!settings.correctPresses) continue;
            NearestResult nearest = nearestReference(event.tick, pressRefs, settings.pressToleranceTicks);
            if (!nearest.within) continue;
            const bool selected = percentGate(pressOrdinal, settings.correctionPercent);
            ++pressOrdinal;
            if (!selected) continue;
            std::vector<PlannedChange> group;
            std::uint32_t pressTarget = nearest.tick;
            group.push_back(PlannedChange{i, pressTarget});
            if (settings.correctReleases && !independentReleases) {
                std::size_t releaseIndex = findReleaseIndex(events, i);
                if (releaseIndex != std::string::npos) {
                    if (settings.preserveHoldDuration) {
                        std::int64_t hold = static_cast<std::int64_t>(events[releaseIndex].tick) - static_cast<std::int64_t>(event.tick);
                        std::int64_t target = static_cast<std::int64_t>(pressTarget) + hold;
                        if (target > kMaxTick) continue;
                        group.push_back(PlannedChange{releaseIndex, static_cast<std::uint32_t>(target)});
                    }
                }
            }
            groups.push_back(std::move(group));
        }
    }

    if (independentReleases) {
        for (std::size_t i = 0; i < events.size(); ++i) {
            const auto& event = events[i];
            if (event.down) continue;
            if (!playerAllowed(settings.playerScope, event.player)) continue;
            if (!sectionAllows(settings, event.tick)) continue;
            NearestResult nearest = nearestReference(event.tick, releaseRefs, settings.releaseToleranceTicks);
            if (!nearest.within) continue;
            const bool selected = percentGate(releaseOrdinal, settings.correctionPercent);
            ++releaseOrdinal;
            if (!selected) continue;
            groups.push_back(std::vector<PlannedChange>{PlannedChange{i, nearest.tick}});
        }
    }

    std::size_t applied = 0;
    std::size_t skipped = 0;
    auto result = applyPlannedGroups(recorded, groups, settings.preserveSpacing, &applied, &skipped);
    if (!result) return recorded;
    return *result;
}

std::optional<Replay> CorrectionEngine::snapSelected(const Replay& recorded,
                                                      const std::vector<std::uint32_t>& referenceTicks,
                                                      std::uint32_t toleranceTicks,
                                                      const std::vector<std::size_t>& selectedIndices,
                                                      const CorrectionSettings* settings) {
    CorrectionSettings defaults;
    if (settings) defaults = *settings;
    defaults.correctReleases = true;
    defaults.preserveHoldDuration = true;
    defaults.preserveSpacing = true;
    const CorrectionSettings normalized = normalizeSettings(defaults);
    const std::uint32_t tolerance = std::clamp(toleranceTicks, kCorrectionMinToleranceTicks, kCorrectionMaxToleranceTicks);
    const auto refs = sortedUnique(referenceTicks);
    const auto& events = recorded.events;
    if (refs.empty()) return std::nullopt;

    std::vector<std::size_t> selection;
    for (std::size_t index : selectedIndices) {
        if (index < events.size()) selection.push_back(index);
    }
    std::sort(selection.begin(), selection.end());
    selection.erase(std::unique(selection.begin(), selection.end()), selection.end());
    if (selection.empty()) return std::nullopt;

    std::vector<std::vector<PlannedChange>> groups;
    bool anyMatched = false;
    for (std::size_t index : selection) {
        const auto& event = events[index];
        if (!event.down) continue;
        NearestResult nearest = nearestReference(event.tick, refs, tolerance);
        if (!nearest.within) continue;
        anyMatched = true;
        if (nearest.tick == event.tick) continue;
        std::vector<PlannedChange> group;
        group.push_back(PlannedChange{index, nearest.tick});
        std::size_t releaseIndex = findReleaseIndex(events, index);
        if (releaseIndex != std::string::npos) {
            std::int64_t hold = static_cast<std::int64_t>(events[releaseIndex].tick) - static_cast<std::int64_t>(event.tick);
            std::int64_t target = static_cast<std::int64_t>(nearest.tick) + hold;
            if (target > kMaxTick) continue;
            group.push_back(PlannedChange{releaseIndex, static_cast<std::uint32_t>(target)});
        }
        groups.push_back(std::move(group));
    }
    if (!anyMatched) return std::nullopt;
    if (groups.empty()) return recorded;

    std::size_t applied = 0;
    std::size_t skipped = 0;
    auto result = applyPlannedGroups(recorded, groups, normalized.preserveSpacing, &applied, &skipped);
    if (!result) return std::nullopt;
    return *result;
}

} // namespace pulse
