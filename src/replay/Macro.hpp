#pragma once

#include "replay/Replay.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pulse {

// Editable replay timeline with a bounded undo/redo command stack.
//
// MacroEditor is constructed from a recording and keeps it immutable: every
// command runs on the editable copy, and undo/redo snapshots that copy. The
// original() recording is never modified by MacroEditor.
//
// Events are always stored in the canonical ReplayEvent order (see
// compareReplayEvents). Exact duplicate events created by paste/merge are
// collapsed; the resulting list is re-validated before every commit.
class MacroEditor {
public:
    static constexpr std::size_t kUndoLimit = 256;

    explicit MacroEditor(const Replay& original);
    explicit MacroEditor(Replay&& original);

    // The untouched source recording and the current editable timeline.
    const Replay& original() const { return m_original; }
    const Replay& replay() const { return m_current; }
    const std::vector<ReplayEvent>& events() const { return m_current.events; }
    std::uint32_t durationTicks() const { return m_current.metadata.durationTicks; }
    bool dirty() const { return m_dirty; }
    const std::string& lastCommand() const { return m_lastCommand; }

    // ---- selection (indices into the current, sorted event list) ----------
    void setSelection(std::vector<std::size_t> indices);
    void clearSelection();
    const std::vector<std::size_t>& selection() const { return m_selection; }
    std::vector<ReplayEvent> selectedEvents() const;
    // Selects events with startTick <= tick <= endTick. player == 0 selects
    // both players. Returns the newly selected indices.
    std::vector<std::size_t> selectBox(std::uint32_t startTick, std::uint32_t endTick, std::uint8_t player = 0);

    // ---- event commands ----------------------------------------------------
    OperationResult addEvent(const ReplayEvent& event);
    OperationResult removeSelected();
    OperationResult removeEvent(std::size_t index);
    // Shifts the selection (or one event) by deltaTicks. The group keeps its
    // relative spacing; the shift is clamped so no tick goes below zero.
    OperationResult moveSelected(std::int64_t deltaTicks);
    OperationResult moveEvent(std::size_t index, std::int64_t deltaTicks);
    // Sets the hold length of the press at `index`: the matching release moves
    // to press.tick + newDurationTicks. If no release follows the press yet,
    // one is created. Minimum duration is 1 tick (release at press.tick is not
    // representable in the canonical order).
    OperationResult resizeHold(std::size_t index, std::uint32_t newDurationTicks);
    // Adds deltaTicks to the release ticks of every selected press's hold.
    OperationResult resizeSelectedHolds(std::int64_t deltaTicks);

    // ---- clipboard ---------------------------------------------------------
    OperationResult copySelected();
    OperationResult cutSelected();
    // Pastes clipboard so its earliest event lands on `tick`. Preserves
    // relative spacing. Overlapping exact duplicates are collapsed.
    OperationResult pasteAt(std::uint32_t tick);
    // Duplicates the selection shifted by offsetTicks (negative allowed when
    // the result stays >= 0). Selection moves to the new copies.
    OperationResult duplicateSelected(std::int64_t offsetTicks);
    bool hasClipboard() const { return !m_clipboard.empty(); }
    const std::vector<ReplayEvent>& clipboard() const { return m_clipboard; }

    // ---- timeline ----------------------------------------------------------
    OperationResult shiftSelected(std::int64_t deltaTicks);
    OperationResult shiftAll(std::int64_t deltaTicks);
    // Inserts `count` empty ticks at `atTick`: events at or after atTick move
    // forward, duration grows by count.
    OperationResult insertTicks(std::uint32_t atTick, std::uint32_t count);
    // Removes the tick range [atTick, atTick+count): events inside are deleted,
    // later events move back by count, duration shrinks (clamped at zero).
    OperationResult removeTicks(std::uint32_t atTick, std::uint32_t count);
    // Keeps only events inside [startTick, endTick]; timeline is rebased so
    // startTick becomes 0 and duration becomes endTick - startTick.
    OperationResult trim(std::uint32_t startTick, std::uint32_t endTick);
    // Non-mutating split: returns {left, right} where left holds ticks [0,tick)
    // and right holds ticks [tick, duration) rebased to start at zero.
    std::optional<std::pair<Replay, Replay>> split(std::uint32_t tick) const;
    // Appends `other` events shifted by offsetTicks. Duration becomes
    // max(current, offsetTicks + other.durationTicks).
    OperationResult merge(const Replay& other, std::uint32_t offsetTicks = 0);

    // ---- player / order transforms ----------------------------------------
    // Exchanges the P1 and P2 labels on every event.
    OperationResult swapPlayers();
    // Mirrors the timeline: tick -> durationTicks - tick (player labels kept).
    OperationResult mirrorPlayers();
    // Reverses the order of the selected events across their occupied tick
    // slots, preserving the exact spacing between those slots.
    OperationResult reverseSelectedOrder();
    // Snaps selected presses to the nearest reference tick within
    // toleranceTicks (tie: earlier tick). Matching releases follow the shift.
    OperationResult snapSelectedToReference(const std::vector<std::uint32_t>& referenceTicks, std::uint32_t toleranceTicks);

    // ---- undo / redo -------------------------------------------------------
    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }
    std::size_t undoDepth() const { return m_undo.size(); }
    std::size_t redoDepth() const { return m_redo.size(); }
    bool undo();
    bool redo();

private:
    struct Snapshot {
        std::string label;
        std::vector<ReplayEvent> events;
        std::uint32_t durationTicks = 0;
    };

    Replay m_original;
    Replay m_current;
    std::vector<std::size_t> m_selection;
    std::vector<ReplayEvent> m_clipboard;
    std::vector<Snapshot> m_undo;
    std::vector<Snapshot> m_redo;
    std::string m_lastCommand;
    bool m_dirty = false;

    Snapshot capture(std::string label) const;
    OperationResult commit(const std::string& label, std::vector<ReplayEvent> events, std::uint32_t durationTicks, bool clearSelection);
    OperationResult commitShifted(const std::string& label, std::int64_t deltaTicks, bool selectedOnly);
    std::vector<std::size_t> sanitizedSelection() const;
};

} // namespace pulse
