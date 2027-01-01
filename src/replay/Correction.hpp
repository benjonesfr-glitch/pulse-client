#pragma once

#include "replay/Replay.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace pulse {

// Correction modes:
//  - Analysis: compare recording against reference timing, never edit.
//  - ReplayCorrection: generate a corrected copy of the recording.
//  - PracticeDemonstration: generate a corrected copy for practice playback
//    (same correction rules as ReplayCorrection, different session intent).
//  - ManualSnap: only explicit selection-based snapping (see snapSelected).
//
// All corrections are confined to replay editing and isolated playback. They
// never alter a live attempt, verified run, or submitted score; corrected
// copies carry origin=1 on every moved event so the source stays auditable.
enum class CorrectionMode : std::uint8_t {
    Analysis = 0,
    ReplayCorrection,
    PracticeDemonstration,
    ManualSnap
};

enum class PlayerScope : std::uint8_t {
    Both = 0,
    P1,
    P2
};

inline constexpr std::uint32_t kCorrectionMinToleranceTicks = 1;
inline constexpr std::uint32_t kCorrectionMaxToleranceTicks = 30;

struct CorrectionSettings {
    CorrectionMode mode = CorrectionMode::ReplayCorrection;
    std::uint32_t pressToleranceTicks = 5;    // clamped to [1, 30]
    std::uint32_t releaseToleranceTicks = 5;  // clamped to [1, 30]
    std::uint8_t correctionPercent = 100;     // clamped to [0, 100]
    bool sectionOnly = false;
    std::uint32_t sectionStartTick = 0;
    std::uint32_t sectionEndTick = 0;
    PlayerScope playerScope = PlayerScope::Both;
    bool preserveHoldDuration = true;
    bool preserveSpacing = true;
    bool correctPresses = true;
    bool correctReleases = true;
};

// Optional reference release timings for release-side matching. Press ticks
// are mandatory; release ticks are only consulted when a release-referenced
// overload is used and preserveHoldDuration is false.
struct ReferenceTiming {
    std::vector<std::uint32_t> pressTicks;
    std::vector<std::uint32_t> releaseTicks;
};

struct TimingComparison {
    std::uint32_t recordedTick = 0;
    std::uint32_t referenceTick = 0;   // 0 when unmatched (no reference in tolerance)
    std::int64_t deltaTicks = 0;       // recordedTick - referenceTick
    bool late = false;
    bool early = false;
    std::uint32_t correctedTick = 0;   // referenceTick when matched, recordedTick otherwise
    std::string label;                 // "on time", "late +N", "early -N", "out of tolerance"
    bool matched = false;
    // Extended context (not part of the required comparison core):
    bool isRelease = false;
    std::uint8_t player = 1;
    std::uint8_t button = 0;
    bool selectedByPercent = false;    // whether correctionPercent includes this match
};

class CorrectionEngine {
public:
    // Clamps tolerances to [1, 30] and percent to [0, 100].
    static CorrectionSettings normalizeSettings(CorrectionSettings settings);

    // Pure analysis. Never mutates the recording. The vector overload matches
    // press events against reference press ticks; the ReferenceTiming overload
    // also matches releases against releaseTicks when correctReleases is set.
    static std::vector<TimingComparison> analyze(const Replay& recorded,
                                                 const std::vector<std::uint32_t>& referencePressTicks,
                                                 const CorrectionSettings& settings);
    static std::vector<TimingComparison> analyze(const Replay& recorded,
                                                 const ReferenceTiming& reference,
                                                 const CorrectionSettings& settings);

    // Returns a corrected copy. The input recording is never modified.
    // Analysis and ManualSnap modes return an unchanged copy. Unmatched events
    // are always preserved. Each matched event within tolerance is moved to its
    // reference tick when the deterministic percentage gate selects it (exactly
    // floor(matched * percent / 100) matches are corrected, in timeline order).
    static Replay generateCorrected(const Replay& recorded,
                                    const std::vector<std::uint32_t>& referencePressTicks,
                                    const CorrectionSettings& settings);
    static Replay generateCorrected(const Replay& recorded,
                                    const ReferenceTiming& reference,
                                    const CorrectionSettings& settings);

    // Snaps the selected press events (indices into recorded.events) to the
    // nearest reference tick within toleranceTicks. Ties prefer the earlier
    // reference tick. Paired releases follow to preserve hold duration.
    // Returns std::nullopt when nothing could be snapped.
    static std::optional<Replay> snapSelected(const Replay& recorded,
                                              const std::vector<std::uint32_t>& referenceTicks,
                                              std::uint32_t toleranceTicks,
                                              const std::vector<std::size_t>& selectedIndices,
                                              const CorrectionSettings* settings = nullptr);
};

} // namespace pulse
