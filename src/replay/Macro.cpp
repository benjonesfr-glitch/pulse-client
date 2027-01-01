#include "replay/Macro.hpp"

#include <algorithm>
#include <limits>
#include <set>

namespace pulse {

namespace {

constexpr std::int64_t kMaxTick = static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max());

bool normalizeEvents(std::vector<ReplayEvent>& events, std::uint32_t& duration, std::string& error) {
    std::sort(events.begin(), events.end(), replayEventLess);
    auto uniqueEnd = std::unique(events.begin(), events.end(), [](const ReplayEvent& a, const ReplayEvent& b) {
        return compareReplayEvents(a, b) == 0;
    });
    events.erase(uniqueEnd, events.end());
    for (const auto& event : events) {
        if (!isValidReplayPlayer(event.player)) {
            error = "event has invalid player id " + std::to_string(event.player);
            return false;
        }
        if (!isValidReplayButton(event.button)) {
            error = "event has invalid button id " + std::to_string(event.button);
            return false;
        }
        if (!isValidReplayOrigin(event.origin)) {
            error = "event has invalid origin " + std::to_string(event.origin);
            return false;
        }
    }
    if (!events.empty() && events.back().tick > duration) duration = events.back().tick;
    return true;
}

bool sameChannel(const ReplayEvent& a, const ReplayEvent& b) {
    return a.player == b.player && a.button == b.button;
}

// Index of the release closing the press at pressIndex, or npos when the press
// is unpaired (no release, or another press on the same channel intervenes).
std::size_t findReleaseIndex(const std::vector<ReplayEvent>& events, std::size_t pressIndex) {
    if (pressIndex >= events.size() || !events[pressIndex].down) return std::string::npos;
    for (std::size_t j = pressIndex + 1; j < events.size(); ++j) {
        if (!sameChannel(events[pressIndex], events[j])) continue;
        return events[j].down ? std::string::npos : j;
    }
    return std::string::npos;
}

// Nearest reference tick within tolerance; ties prefer the earlier tick.
std::optional<std::uint32_t> nearestReference(std::uint32_t tick, const std::vector<std::uint32_t>& sortedRefs, std::uint32_t tolerance) {
    if (sortedRefs.empty()) return std::nullopt;
    auto lower = std::lower_bound(sortedRefs.begin(), sortedRefs.end(), tick);
    std::optional<std::uint32_t> best;
    std::uint64_t bestDistance = std::numeric_limits<std::uint64_t>::max();
    auto consider = [&](std::uint32_t ref) {
        std::uint64_t distance = tick >= ref ? static_cast<std::uint64_t>(tick - ref) : static_cast<std::uint64_t>(ref - tick);
        if (distance <= tolerance && (distance < bestDistance || (distance == bestDistance && (!best || ref < *best)))) {
            best = ref;
            bestDistance = distance;
        }
    };
    if (lower != sortedRefs.end()) consider(*lower);
    if (lower != sortedRefs.begin()) consider(*(lower - 1));
    return best;
}

} // namespace

MacroEditor::MacroEditor(const Replay& original)
    : m_original(original), m_current(original) {
    m_current.metadata.formatVersion = kReplayFormatVersion;
    std::string error;
    normalizeEvents(m_current.events, m_current.metadata.durationTicks, error);
}

MacroEditor::MacroEditor(Replay&& original) {
    m_original = original;
    m_current = std::move(original);
    m_current.metadata.formatVersion = kReplayFormatVersion;
    std::string error;
    normalizeEvents(m_current.events, m_current.metadata.durationTicks, error);
}

MacroEditor::Snapshot MacroEditor::capture(std::string label) const {
    Snapshot snapshot;
    snapshot.label = std::move(label);
    snapshot.events = m_current.events;
    snapshot.durationTicks = m_current.metadata.durationTicks;
    return snapshot;
}

std::vector<std::size_t> MacroEditor::sanitizedSelection() const {
    std::vector<std::size_t> out;
    for (std::size_t index : m_selection) {
        if (index < m_current.events.size()) out.push_back(index);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

OperationResult MacroEditor::commit(const std::string& label, std::vector<ReplayEvent> events, std::uint32_t durationTicks, bool clearSelection) {
    std::string error;
    if (!normalizeEvents(events, durationTicks, error)) return OperationResult::failure(error);
    Replay candidate = m_current;
    candidate.events = std::move(events);
    candidate.metadata.durationTicks = durationTicks;
    auto valid = ReplayCodec::validate(candidate);
    if (!valid) return OperationResult::failure(valid.message);

    Snapshot before = capture(label);
    m_undo.push_back(std::move(before));
    if (m_undo.size() > kUndoLimit) m_undo.erase(m_undo.begin());
    m_redo.clear();
    m_current = std::move(candidate);
    if (clearSelection) m_selection.clear();
    m_dirty = true;
    m_lastCommand = label;
    return OperationResult::success(label);
}

void MacroEditor::setSelection(std::vector<std::size_t> indices) {
    m_selection = std::move(indices);
    m_selection.erase(std::remove_if(m_selection.begin(), m_selection.end(), [&](std::size_t index) {
                          return index >= m_current.events.size();
                      }),
                      m_selection.end());
    std::sort(m_selection.begin(), m_selection.end());
    m_selection.erase(std::unique(m_selection.begin(), m_selection.end()), m_selection.end());
}

void MacroEditor::clearSelection() {
    m_selection.clear();
}

std::vector<ReplayEvent> MacroEditor::selectedEvents() const {
    std::vector<ReplayEvent> out;
    for (std::size_t index : sanitizedSelection()) out.push_back(m_current.events[index]);
    return out;
}

std::vector<std::size_t> MacroEditor::selectBox(std::uint32_t startTick, std::uint32_t endTick, std::uint8_t player) {
    if (startTick > endTick) std::swap(startTick, endTick);
    m_selection.clear();
    for (std::size_t i = 0; i < m_current.events.size(); ++i) {
        const auto& event = m_current.events[i];
        if (event.tick < startTick || event.tick > endTick) continue;
        if (player != 0 && event.player != player) continue;
        m_selection.push_back(i);
    }
    return m_selection;
}

OperationResult MacroEditor::addEvent(const ReplayEvent& event) {
    if (!isValidReplayPlayer(event.player)) return OperationResult::failure("invalid player id");
    if (!isValidReplayButton(event.button)) return OperationResult::failure("invalid button id");
    if (!isValidReplayOrigin(event.origin)) return OperationResult::failure("invalid event origin");
    std::vector<ReplayEvent> events = m_current.events;
    events.push_back(event);
    return commit("add event", std::move(events), std::max(m_current.metadata.durationTicks, event.tick), false);
}

OperationResult MacroEditor::removeSelected() {
    auto selection = sanitizedSelection();
    if (selection.empty()) return OperationResult::failure("no events selected");
    std::set<std::size_t> drop(selection.begin(), selection.end());
    std::vector<ReplayEvent> events;
    events.reserve(m_current.events.size() - selection.size());
    for (std::size_t i = 0; i < m_current.events.size(); ++i) {
        if (!drop.contains(i)) events.push_back(m_current.events[i]);
    }
    return commit("remove selected", std::move(events), m_current.metadata.durationTicks, true);
}

OperationResult MacroEditor::removeEvent(std::size_t index) {
    if (index >= m_current.events.size()) return OperationResult::failure("event index out of range");
    std::vector<ReplayEvent> events = m_current.events;
    events.erase(events.begin() + static_cast<std::ptrdiff_t>(index));
    return commit("remove event", std::move(events), m_current.metadata.durationTicks, true);
}

OperationResult MacroEditor::commitShifted(const std::string& label, std::int64_t deltaTicks, bool selectedOnly) {
    auto selection = sanitizedSelection();
    if (selectedOnly && selection.empty()) return OperationResult::failure("no events selected");
    std::vector<ReplayEvent> events = m_current.events;
    std::int64_t minTick = kMaxTick;
    std::int64_t maxTick = 0;
    auto visit = [&](std::size_t i) {
        minTick = std::min(minTick, static_cast<std::int64_t>(events[i].tick));
        maxTick = std::max(maxTick, static_cast<std::int64_t>(events[i].tick));
    };
    if (selectedOnly) {
        for (std::size_t index : selection) visit(index);
    } else {
        for (std::size_t i = 0; i < events.size(); ++i) visit(i);
    }
    if (selectedOnly || !events.empty()) {
        if (deltaTicks < 0 && minTick + deltaTicks < 0) deltaTicks = -minTick;
        if (deltaTicks > 0 && maxTick + deltaTicks > kMaxTick) return OperationResult::failure("shift would overflow the tick range");
    }
    auto applyShift = [&](std::size_t i) {
        events[i].tick = static_cast<std::uint32_t>(static_cast<std::int64_t>(events[i].tick) + deltaTicks);
    };
    std::vector<ReplayEvent> movedEvents;
    if (selectedOnly) {
        for (std::size_t index : selection) {
            applyShift(index);
            movedEvents.push_back(events[index]);
        }
    } else {
        for (std::size_t i = 0; i < events.size(); ++i) applyShift(i);
    }
    std::int64_t newDuration = static_cast<std::int64_t>(m_current.metadata.durationTicks);
    if (selectedOnly) {
        // Duration grows if events were pushed past the old horizon.
        std::uint32_t maxEventTick = 0;
        for (const auto& event : events) maxEventTick = std::max(maxEventTick, event.tick);
        newDuration = std::max(newDuration, static_cast<std::int64_t>(maxEventTick));
    } else if (!events.empty()) {
        newDuration = std::max(newDuration + deltaTicks, static_cast<std::int64_t>(events.back().tick));
    }
    if (newDuration < 0) newDuration = 0;
    if (newDuration > kMaxTick) return OperationResult::failure("shift would overflow the replay duration");
    auto result = commit(label, std::move(events), static_cast<std::uint32_t>(newDuration), true);
    if (!result) return result;
    if (selectedOnly) {
        // Keep the moved events selected after they are re-sorted.
        std::vector<std::size_t> newSelection;
        for (const auto& moved : movedEvents) {
            auto it = std::lower_bound(m_current.events.begin(), m_current.events.end(), moved, replayEventLess);
            if (it != m_current.events.end() && compareReplayEvents(*it, moved) == 0) {
                newSelection.push_back(static_cast<std::size_t>(std::distance(m_current.events.begin(), it)));
            }
        }
        setSelection(std::move(newSelection));
    }
    return result;
}

OperationResult MacroEditor::moveSelected(std::int64_t deltaTicks) {
    return commitShifted("move selected", deltaTicks, true);
}

OperationResult MacroEditor::moveEvent(std::size_t index, std::int64_t deltaTicks) {
    if (index >= m_current.events.size()) return OperationResult::failure("event index out of range");
    const auto& event = m_current.events[index];
    std::int64_t target = static_cast<std::int64_t>(event.tick) + deltaTicks;
    if (target < 0) return OperationResult::failure("event cannot move before tick 0");
    if (target > kMaxTick) return OperationResult::failure("event cannot move past the maximum tick");
    std::vector<ReplayEvent> events = m_current.events;
    events[index].tick = static_cast<std::uint32_t>(target);
    std::uint32_t duration = std::max(m_current.metadata.durationTicks, static_cast<std::uint32_t>(target));
    return commit("move event", std::move(events), duration, true);
}

OperationResult MacroEditor::resizeHold(std::size_t index, std::uint32_t newDurationTicks) {
    if (index >= m_current.events.size()) return OperationResult::failure("event index out of range");
    const auto& press = m_current.events[index];
    if (!press.down) return OperationResult::failure("event is not a press");
    if (newDurationTicks == 0) return OperationResult::failure("hold duration must be at least 1 tick");
    std::uint64_t releaseTick = static_cast<std::uint64_t>(press.tick) + newDurationTicks;
    if (releaseTick > static_cast<std::uint64_t>(kMaxTick)) return OperationResult::failure("hold duration overflows the tick range");
    std::vector<ReplayEvent> events = m_current.events;
    std::size_t releaseIndex = findReleaseIndex(events, index);
    if (releaseIndex == std::string::npos) {
        ReplayEvent release{static_cast<std::uint32_t>(releaseTick), press.player, press.button, false, press.origin};
        events.push_back(release);
    } else {
        events[releaseIndex].tick = static_cast<std::uint32_t>(releaseTick);
    }
    return commit("resize hold", std::move(events), m_current.metadata.durationTicks, true);
}

OperationResult MacroEditor::resizeSelectedHolds(std::int64_t deltaTicks) {
    auto selection = sanitizedSelection();
    if (selection.empty()) return OperationResult::failure("no events selected");
    const auto& original = m_current.events;
    std::vector<std::pair<std::size_t, std::uint32_t>> newTicks;
    for (std::size_t index : selection) {
        if (!original[index].down) continue;
        std::size_t releaseIndex = findReleaseIndex(original, index);
        if (releaseIndex == std::string::npos) continue;
        std::int64_t minimum = static_cast<std::int64_t>(original[index].tick) + 1;
        std::int64_t target = static_cast<std::int64_t>(original[releaseIndex].tick) + deltaTicks;
        if (target < minimum) target = minimum;
        if (target > kMaxTick) return OperationResult::failure("hold resize would overflow the tick range");
        bool already = false;
        for (const auto& [existingIndex, tick] : newTicks) {
            if (existingIndex == releaseIndex) {
                already = true;
                break;
            }
        }
        if (!already) newTicks.emplace_back(releaseIndex, static_cast<std::uint32_t>(target));
    }
    if (newTicks.empty()) return OperationResult::failure("no paired releases for the selected presses");
    std::vector<ReplayEvent> events = original;
    for (const auto& [releaseIndex, tick] : newTicks) events[releaseIndex].tick = tick;
    return commit("resize selected holds", std::move(events), m_current.metadata.durationTicks, true);
}

OperationResult MacroEditor::copySelected() {
    auto selection = sanitizedSelection();
    if (selection.empty()) return OperationResult::failure("no events selected");
    m_clipboard.clear();
    for (std::size_t index : selection) m_clipboard.push_back(m_current.events[index]);
    return OperationResult::success("copied " + std::to_string(m_clipboard.size()) + " events");
}

OperationResult MacroEditor::cutSelected() {
    auto selection = sanitizedSelection();
    if (selection.empty()) return OperationResult::failure("no events selected");
    m_clipboard.clear();
    for (std::size_t index : selection) m_clipboard.push_back(m_current.events[index]);
    std::set<std::size_t> drop(selection.begin(), selection.end());
    std::vector<ReplayEvent> events;
    for (std::size_t i = 0; i < m_current.events.size(); ++i) {
        if (!drop.contains(i)) events.push_back(m_current.events[i]);
    }
    return commit("cut selected", std::move(events), m_current.metadata.durationTicks, true);
}

OperationResult MacroEditor::pasteAt(std::uint32_t tick) {
    if (m_clipboard.empty()) return OperationResult::failure("clipboard is empty");
    std::uint32_t firstTick = m_clipboard.front().tick;
    std::vector<ReplayEvent> pasted;
    pasted.reserve(m_clipboard.size());
    for (const auto& clip : m_clipboard) {
        std::int64_t newTick = static_cast<std::int64_t>(tick) + (static_cast<std::int64_t>(clip.tick) - static_cast<std::int64_t>(firstTick));
        if (newTick < 0) return OperationResult::failure("paste would place events before tick 0");
        if (newTick > kMaxTick) return OperationResult::failure("paste would overflow the tick range");
        ReplayEvent event = clip;
        event.tick = static_cast<std::uint32_t>(newTick);
        pasted.push_back(event);
    }
    std::vector<ReplayEvent> events = m_current.events;
    events.insert(events.end(), pasted.begin(), pasted.end());
    std::uint32_t newDuration = std::max(m_current.metadata.durationTicks, pasted.back().tick);
    auto result = commit("paste", std::move(events), newDuration, true);
    if (!result) return result;
    std::vector<std::size_t> newSelection;
    for (const auto& clip : pasted) {
        auto it = std::lower_bound(m_current.events.begin(), m_current.events.end(), clip, replayEventLess);
        if (it != m_current.events.end() && compareReplayEvents(*it, clip) == 0) {
            newSelection.push_back(static_cast<std::size_t>(std::distance(m_current.events.begin(), it)));
        }
    }
    setSelection(std::move(newSelection));
    return result;
}

OperationResult MacroEditor::duplicateSelected(std::int64_t offsetTicks) {
    if (offsetTicks == 0) return OperationResult::failure("duplicate offset must be non-zero");
    auto selection = sanitizedSelection();
    if (selection.empty()) return OperationResult::failure("no events selected");
    std::vector<ReplayEvent> copies;
    copies.reserve(selection.size());
    std::uint32_t newDuration = m_current.metadata.durationTicks;
    for (std::size_t index : selection) {
        ReplayEvent copy = m_current.events[index];
        std::int64_t target = static_cast<std::int64_t>(copy.tick) + offsetTicks;
        if (target < 0) return OperationResult::failure("duplicate would place events before tick 0");
        if (target > kMaxTick) return OperationResult::failure("duplicate would overflow the tick range");
        copy.tick = static_cast<std::uint32_t>(target);
        newDuration = std::max(newDuration, copy.tick);
        copies.push_back(copy);
    }
    std::vector<ReplayEvent> events = m_current.events;
    events.insert(events.end(), copies.begin(), copies.end());
    auto result = commit("duplicate selected", std::move(events), newDuration, true);
    if (!result) return result;
    std::vector<std::size_t> newSelection;
    for (const auto& copy : copies) {
        auto it = std::lower_bound(m_current.events.begin(), m_current.events.end(), copy, replayEventLess);
        if (it != m_current.events.end() && compareReplayEvents(*it, copy) == 0) {
            newSelection.push_back(static_cast<std::size_t>(std::distance(m_current.events.begin(), it)));
        }
    }
    setSelection(std::move(newSelection));
    return result;
}

OperationResult MacroEditor::shiftSelected(std::int64_t deltaTicks) {
    return moveSelected(deltaTicks);
}

OperationResult MacroEditor::shiftAll(std::int64_t deltaTicks) {
    return commitShifted("shift all", deltaTicks, false);
}

OperationResult MacroEditor::insertTicks(std::uint32_t atTick, std::uint32_t count) {
    if (count == 0) return OperationResult::failure("tick count must be positive");
    if (static_cast<std::uint64_t>(m_current.metadata.durationTicks) + count > static_cast<std::uint64_t>(kMaxTick)) {
        return OperationResult::failure("insert would overflow the replay duration");
    }
    std::vector<ReplayEvent> events = m_current.events;
    for (auto& event : events) {
        if (event.tick >= atTick) {
            std::uint64_t shifted = static_cast<std::uint64_t>(event.tick) + count;
            if (shifted > static_cast<std::uint64_t>(kMaxTick)) return OperationResult::failure("insert would overflow the tick range");
            event.tick = static_cast<std::uint32_t>(shifted);
        }
    }
    std::uint32_t newDuration = m_current.metadata.durationTicks + count;
    if (!events.empty()) newDuration = std::max(newDuration, events.back().tick);
    return commit("insert ticks", std::move(events), newDuration, true);
}

OperationResult MacroEditor::removeTicks(std::uint32_t atTick, std::uint32_t count) {
    if (count == 0) return OperationResult::failure("tick count must be positive");
    std::uint64_t endTick = static_cast<std::uint64_t>(atTick) + count;
    std::vector<ReplayEvent> events;
    for (const auto& event : m_current.events) {
        if (event.tick < atTick) {
            events.push_back(event);
        } else if (static_cast<std::uint64_t>(event.tick) < endTick) {
            continue;
        } else {
            ReplayEvent shifted = event;
            shifted.tick = static_cast<std::uint32_t>(static_cast<std::uint64_t>(event.tick) - count);
            events.push_back(shifted);
        }
    }
    std::uint32_t duration = m_current.metadata.durationTicks;
    if (duration > atTick) {
        if (static_cast<std::uint64_t>(duration) <= endTick) {
            duration = atTick;
        } else {
            duration -= count;
        }
    }
    return commit("remove ticks", std::move(events), duration, true);
}

OperationResult MacroEditor::trim(std::uint32_t startTick, std::uint32_t endTick) {
    if (startTick >= endTick) return OperationResult::failure("trim range is empty");
    std::vector<ReplayEvent> events;
    for (const auto& event : m_current.events) {
        if (event.tick < startTick || event.tick > endTick) continue;
        ReplayEvent shifted = event;
        shifted.tick = event.tick - startTick;
        events.push_back(shifted);
    }
    return commit("trim", std::move(events), endTick - startTick, true);
}

std::optional<std::pair<Replay, Replay>> MacroEditor::split(std::uint32_t tick) const {
    Replay left = m_current;
    Replay right = m_current;
    left.events.clear();
    right.events.clear();
    for (const auto& event : m_current.events) {
        if (event.tick < tick) {
            left.events.push_back(event);
        } else {
            ReplayEvent shifted = event;
            shifted.tick = event.tick - tick;
            right.events.push_back(shifted);
        }
    }
    left.metadata.durationTicks = std::min(m_current.metadata.durationTicks, tick);
    right.metadata.durationTicks = m_current.metadata.durationTicks > tick ? m_current.metadata.durationTicks - tick : 0;
    std::string error;
    normalizeEvents(left.events, left.metadata.durationTicks, error);
    normalizeEvents(right.events, right.metadata.durationTicks, error);
    if (!ReplayCodec::validate(left) || !ReplayCodec::validate(right)) return std::nullopt;
    return std::make_pair(std::move(left), std::move(right));
}

OperationResult MacroEditor::merge(const Replay& other, std::uint32_t offsetTicks) {
    if (static_cast<std::uint64_t>(other.metadata.durationTicks) + offsetTicks > static_cast<std::uint64_t>(kMaxTick)) {
        return OperationResult::failure("merge would overflow the replay duration");
    }
    std::vector<ReplayEvent> events = m_current.events;
    for (const auto& event : other.events) {
        if (static_cast<std::uint64_t>(event.tick) + offsetTicks > static_cast<std::uint64_t>(kMaxTick)) {
            return OperationResult::failure("merge would overflow the tick range");
        }
        ReplayEvent shifted = event;
        shifted.tick = event.tick + offsetTicks;
        events.push_back(shifted);
    }
    std::uint32_t newDuration = std::max(m_current.metadata.durationTicks, other.metadata.durationTicks + offsetTicks);
    return commit("merge", std::move(events), newDuration, true);
}

OperationResult MacroEditor::swapPlayers() {
    std::vector<ReplayEvent> events = m_current.events;
    for (auto& event : events) {
        if (event.player == 1) event.player = 2;
        else if (event.player == 2) event.player = 1;
    }
    return commit("swap players", std::move(events), m_current.metadata.durationTicks, true);
}

OperationResult MacroEditor::mirrorPlayers() {
    std::vector<ReplayEvent> events = m_current.events;
    std::uint32_t duration = m_current.metadata.durationTicks;
    for (auto& event : events) event.tick = duration - event.tick;
    return commit("mirror players", std::move(events), duration, true);
}

OperationResult MacroEditor::reverseSelectedOrder() {
    auto selection = sanitizedSelection();
    if (selection.size() < 2) return OperationResult::failure("select at least two events to reverse");
    std::vector<ReplayEvent> events = m_current.events;
    std::vector<std::uint32_t> ticks;
    std::vector<ReplayEvent> selected;
    ticks.reserve(selection.size());
    selected.reserve(selection.size());
    for (std::size_t index : selection) {
        ticks.push_back(events[index].tick);
        selected.push_back(events[index]);
    }
    for (std::size_t k = 0; k < selection.size(); ++k) {
        ReplayEvent replacement = selected[selection.size() - 1 - k];
        replacement.tick = ticks[k];
        events[selection[k]] = replacement;
    }
    return commit("reverse selected order", std::move(events), m_current.metadata.durationTicks, true);
}

OperationResult MacroEditor::snapSelectedToReference(const std::vector<std::uint32_t>& referenceTicks, std::uint32_t toleranceTicks) {
    auto selection = sanitizedSelection();
    if (selection.empty()) return OperationResult::failure("no events selected");
    std::vector<std::uint32_t> refs = referenceTicks;
    std::sort(refs.begin(), refs.end());
    refs.erase(std::unique(refs.begin(), refs.end()), refs.end());
    if (refs.empty()) return OperationResult::failure("no reference ticks");

    const auto& original = m_current.events;
    std::vector<ReplayEvent> events = original;
    std::set<std::size_t> handled;
    std::set<std::size_t> selectedSet(selection.begin(), selection.end());
    bool changed = false;
    for (std::size_t index : selection) {
        if (handled.contains(index)) continue;
        if (!original[index].down) continue;
        auto target = nearestReference(original[index].tick, refs, toleranceTicks);
        if (!target) {
            handled.insert(index);
            continue;
        }
        std::int64_t delta = static_cast<std::int64_t>(*target) - static_cast<std::int64_t>(original[index].tick);
        events[index].tick = *target;
        if (delta != 0) events[index].origin = static_cast<std::uint8_t>(ReplayOrigin::Corrected);
        handled.insert(index);
        changed = changed || delta != 0;
        std::size_t releaseIndex = findReleaseIndex(original, index);
        if (releaseIndex != std::string::npos) {
            std::int64_t hold = static_cast<std::int64_t>(original[releaseIndex].tick) - static_cast<std::int64_t>(original[index].tick);
            std::int64_t newRelease = static_cast<std::int64_t>(*target) + hold;
            if (newRelease > kMaxTick) return OperationResult::failure("snap would overflow the tick range");
            if (events[releaseIndex].tick != static_cast<std::uint32_t>(newRelease)) {
                events[releaseIndex].origin = static_cast<std::uint8_t>(ReplayOrigin::Corrected);
            }
            events[releaseIndex].tick = static_cast<std::uint32_t>(newRelease);
            handled.insert(releaseIndex);
            changed = true;
        }
    }
    // Selected releases whose press was not snapped stay put.
    (void)selectedSet;
    if (!changed) return OperationResult::failure("no selected presses within tolerance of a reference tick");
    return commit("snap selected to reference", std::move(events), m_current.metadata.durationTicks, true);
}

bool MacroEditor::undo() {
    if (m_undo.empty()) return false;
    Snapshot snapshot = std::move(m_undo.back());
    m_undo.pop_back();
    m_redo.push_back(capture(snapshot.label));
    if (m_redo.size() > kUndoLimit) m_redo.erase(m_redo.begin());
    m_current.events = std::move(snapshot.events);
    m_current.metadata.durationTicks = snapshot.durationTicks;
    m_selection.clear();
    m_lastCommand = snapshot.label;
    m_dirty = true;
    return true;
}

bool MacroEditor::redo() {
    if (m_redo.empty()) return false;
    Snapshot snapshot = std::move(m_redo.back());
    m_redo.pop_back();
    m_undo.push_back(capture(snapshot.label));
    if (m_undo.size() > kUndoLimit) m_undo.erase(m_undo.begin());
    m_current.events = std::move(snapshot.events);
    m_current.metadata.durationTicks = snapshot.durationTicks;
    m_selection.clear();
    m_lastCommand = snapshot.label;
    m_dirty = true;
    return true;
}

} // namespace pulse
