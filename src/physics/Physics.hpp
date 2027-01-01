#pragma once

// PULSE offline physics model.
//
// IMPORTANT: this is a deterministic, hand-tuned offline approximation of
// Geometry Dash movement. It is NOT a verified reimplementation of the GD
// 2.2091 engine and none of the constants below were measured from or checked
// against the real game. Ticks are 1/240 s (pulse::kSimulationTickHz).
//
// Coordinate system: x grows right, y grows up, units are game pixels at
// 1.0 scale. A full-size player is 30x30 units with x/y at its centre.

#include "core/Types.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace pulse {

// ---------------------------------------------------------------------------
// Approximate model constants (hand-tuned, not engine-verified).
// ---------------------------------------------------------------------------

inline constexpr double kSimTickSeconds = 1.0 / kSimulationTickHz;
inline constexpr double kSimDefaultBaseSpeed = 311.58;        // units/s at 1x
inline constexpr double kSimDefaultGravity = 3400.0;          // units/s^2
inline constexpr double kSimDefaultCubeJumpVelocity = 720.0;  // units/s
inline constexpr double kSimDefaultGravityAccel = 3400.0;     // alias used by docs
inline constexpr double kSimDefaultPlayerSize = 30.0;         // units at scale 1
inline constexpr double kSimMiniScale = 0.6;                  // mini player scale
inline constexpr double kSimWaveSlope = 1.0;                  // |vy/vx| for wave
inline constexpr int kSimUfoAutoFlapTicks = 8;                // platformer UFO hold cadence
inline constexpr std::size_t kSimMaxRunTicks = 240 * 120;     // 2 minutes per run/predict
inline constexpr double kSimSurfaceEpsilon = 1e-6;            // separation after resolution
inline constexpr std::size_t kSimDefaultSnapshotMemoryBytes = 16 * 1024 * 1024;

// ---------------------------------------------------------------------------
// World geometry.
// ---------------------------------------------------------------------------

struct CollisionBox {
    double x = 0.0;  // left edge
    double y = 0.0;  // bottom edge
    double w = 0.0;  // width, must be > 0
    double h = 0.0;  // height, must be > 0

    double left() const { return x; }
    double right() const { return x + w; }
    double bottom() const { return y; }
    double top() const { return y + h; }
    double centerX() const { return x + w * 0.5; }
    double centerY() const { return y + h * 0.5; }

    // Strict overlap: boxes that only touch along an edge do not intersect.
    bool intersects(const CollisionBox& other) const;
    // Half-open test: [left, right) x [bottom, top).
    bool contains(double px, double py) const;
    bool valid() const;
};

struct Hazard {
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
    // radius > 0 selects a circular (saw) hazard centred on the box centre.
    // radius == 0 uses the AABB as a spike/generic hazard approximation.
    double radius = 0.0;

    bool isCircular() const { return radius > 0.0; }
    double centerX() const { return x + w * 0.5; }
    double centerY() const { return y + h * 0.5; }

    static Hazard box(double x, double y, double w, double h);
    static Hazard spike(double x, double y, double w = 24.0, double h = 24.0);
    // cx/cy is the saw centre; the stored box is the bounding square.
    static Hazard saw(double cx, double cy, double radius = 24.0);
    bool valid() const;
};

enum class OrbKind : std::uint8_t { Yellow = 0, Pink, Red, Blue, Green, Black, Count };

struct OrbDef {
    double x = 0.0;
    double y = 0.0;
    double radius = 20.0;
    OrbKind kind = OrbKind::Yellow;
};

enum class PadKind : std::uint8_t { Yellow = 0, Pink, Blue, Red, Count };

struct PadDef {
    double x = 0.0;
    double y = 0.0;
    double w = 30.0;
    double h = 12.0;
    PadKind kind = PadKind::Yellow;
};

enum class PortalKind : std::uint8_t { Mode = 0, Gravity, Speed, Mini, Count };

struct PortalDef {
    double x = 0.0;
    double y = 0.0;
    double w = 30.0;
    double h = 90.0;
    PortalKind kind = PortalKind::Gravity;
    GameMode targetMode = GameMode::Cube;  // used by PortalKind::Mode
    double speedMultiplier = 1.0;          // used by PortalKind::Speed
    int gravityDir = 1;                    // used by PortalKind::Gravity (+1 / -1)
    bool mini = false;                     // used by PortalKind::Mini
};

struct SimulationWorld {
    std::vector<CollisionBox> solids;
    std::vector<Hazard> hazards;
    // Completion line. Values <= 0 disable completion.
    double endX = -1.0;
    // Optional interactive objects; all approximated.
    std::vector<OrbDef> orbs;
    std::vector<PadDef> pads;
    std::vector<PortalDef> portals;

    bool valid(std::string* error = nullptr) const;
};

// ---------------------------------------------------------------------------
// Configuration and state.
// ---------------------------------------------------------------------------

struct PhysicsConfig {
    GameMode mode = GameMode::Cube;
    double speedMultiplier = 1.0;  // 0.5x .. 4x style classes
    double sizeMultiplier = 1.0;   // base size, before mini scaling
    bool mini = false;
    int gravityDir = 1;            // +1 pulls down, -1 pulls up
    bool startGrounded = false;

    double playerSize = kSimDefaultPlayerSize;
    double baseSpeed = kSimDefaultBaseSpeed;
    double gravity = kSimDefaultGravity;
    double cubeJumpVelocity = kSimDefaultCubeJumpVelocity;
    double maxFallSpeed = 1500.0;

    double shipGravity = 2400.0;
    double shipThrust = 4300.0;
    double shipMaxSpeed = 780.0;

    double ufoGravity = 2600.0;
    double ufoFlapVelocity = 640.0;
    double ufoMaxSpeed = 780.0;

    double waveSlope = kSimWaveSlope;

    double robotJumpVelocity = 520.0;
    double robotHoldAccel = 3600.0;
    double robotMaxJumpVelocity = 780.0;
    int robotMaxHoldTicks = 24;

    double spiderTeleportRange = 480.0;

    double swingGravity = 2300.0;
    double swingMaxSpeed = 900.0;

    double platformerSpeedScale = 0.85;
    double platformerVerticalScale = 0.9;

    // Effective scale after applying mini.
    double effectiveSizeMultiplier() const { return mini ? sizeMultiplier * kSimMiniScale : sizeMultiplier; }
    bool valid(std::string* error = nullptr) const;
};

enum class DeathCause : std::uint8_t { None = 0, Hazard, Collision };

struct PhysicsState {
    std::uint64_t tick = 0;
    double x = 0.0;
    double y = 0.0;
    double vx = 0.0;
    double vy = 0.0;
    double rotation = 0.0;  // degrees, visual approximation
    int gravityDir = 1;     // +1 down, -1 up
    GameMode mode = GameMode::Cube;
    double speedMultiplier = 1.0;
    double sizeMultiplier = 1.0;  // current effective scale (mini included)
    bool mini = false;
    bool grounded = false;
    bool holding = false;
    bool collided = false;
    bool dead = false;
    bool completed = false;
    DeathCause deathCause = DeathCause::None;

    // Mode-specific state.
    bool jumping = false;     // robot hold boost active
    int jumpHoldTicks = 0;    // boost ticks spent in the current robot jump
    int airTicks = 0;         // ticks since last grounded
    int modeCounter = 0;      // e.g. platformer UFO auto-flap accumulator

    // Orb / portal / pad interaction state.
    int orbsTriggered = 0;
    int portalsEntered = 0;
    int padsTriggered = 0;
    double lastOrbX = 0.0;
    double lastOrbY = 0.0;
    double lastPortalX = 0.0;
    double lastPortalY = 0.0;
    double lastPadX = 0.0;
    double lastPadY = 0.0;
    int lastOrbKind = 0;
    int lastPortalKind = 0;
    int lastPadKind = 0;
    int lastOrbIndex = -1;
    int lastPortalIndex = -1;
    int lastPadIndex = -1;

    // Dual-relevant carrier fields. Dual player simulation is NOT performed;
    // these exist so replay/analytics can carry the second player alongside.
    bool dual = false;
    double dualX = 0.0;
    double dualY = 0.0;
    int dualGravityDir = 1;
    bool dualGrounded = false;
    bool dualDead = false;
    int dualOrbsTriggered = 0;
    int dualPortalsEntered = 0;

    bool valid() const;
    bool operator==(const PhysicsState&) const = default;
};

bool isValidGameMode(GameMode mode);

// ---------------------------------------------------------------------------
// Trajectory samples and alternative outcomes.
// ---------------------------------------------------------------------------

struct TrajectorySample {
    std::uint64_t tick = 0;
    double timeMs = 0.0;
    double x = 0.0;
    double y = 0.0;
    double vx = 0.0;
    double vy = 0.0;
    double rotation = 0.0;
    int gravityDir = 1;
    GameMode mode = GameMode::Cube;
    double speedMultiplier = 1.0;
    double sizeMultiplier = 1.0;
    bool grounded = false;
    bool holding = false;
    bool collided = false;
    bool dead = false;
    bool completed = false;
    bool jumping = false;

    bool operator==(const TrajectorySample&) const = default;
};

TrajectorySample sampleFromState(const PhysicsState& state);

struct AlternativeOutcome {
    std::size_t planIndex = 0;
    bool dead = false;
    bool completed = false;
    DeathCause deathCause = DeathCause::None;
    std::uint64_t ticksSimulated = 0;
    std::uint64_t deathTick = 0;
    std::uint64_t completionTick = 0;
    double finalX = 0.0;
    double finalY = 0.0;
    double maxX = 0.0;
    double minY = 0.0;
    double maxY = 0.0;
};

// ---------------------------------------------------------------------------
// Simulator.
// ---------------------------------------------------------------------------

class PhysicsSimulator {
public:
    PhysicsSimulator() = default;

    // Validates inputs, then installs a fresh state. Config is authoritative for
    // mode, speed, size, mini and gravityDir; transient flags are cleared and
    // x/y/vx/vy/rotation/tick/dual fields are taken from initial. On failure the
    // simulator is left unchanged.
    OperationResult reset(const PhysicsState& initial, const PhysicsConfig& config, const SimulationWorld& world);
    OperationResult reset(const PhysicsConfig& config, const SimulationWorld& world);

    // Advances one tick. Terminal states (dead/completed) freeze motion while
    // tick keeps incrementing. Returns a copy of the new state.
    PhysicsState step(bool input);

    // Runs up to ticks (clamped to kSimMaxRunTicks) and returns one sample per
    // executed tick. Missing inputs are treated as false. Extra inputs ignored.
    std::vector<TrajectorySample> run(const std::vector<bool>& inputs, std::size_t ticks);
    std::vector<TrajectorySample> run(std::size_t ticks, bool input = false);

    // Side-effect free: runs on a copy and returns samples (no initial sample).
    std::vector<TrajectorySample> predict(const std::vector<bool>& inputs, std::size_t maxTicks) const;
    // Runs each input plan from the current state on copies, stopping early on
    // death or completion. Does not mutate this simulator.
    std::vector<AlternativeOutcome> predictAlternatives(const std::vector<std::vector<bool>>& plans, std::size_t maxTicks) const;

    PhysicsState snapshot() const { return m_state; }
    bool restore(const PhysicsState& snapshot);

    const PhysicsState& state() const { return m_state; }
    const PhysicsConfig& config() const { return m_config; }
    const SimulationWorld& world() const { return m_world; }
    bool ready() const { return m_ready; }

private:
    void stepInPlace(bool input);

    PhysicsState m_state;
    PhysicsConfig m_config;
    SimulationWorld m_world;
    bool m_ready = false;
};

// ---------------------------------------------------------------------------
// Bounded snapshot ring with undo/redo style stepping.
// ---------------------------------------------------------------------------

class PhysicsSnapshotRing {
public:
    explicit PhysicsSnapshotRing(std::size_t capacity = 720,
                                 std::size_t memoryLimitBytes = kSimDefaultSnapshotMemoryBytes);

    static constexpr std::size_t bytesPerSnapshot() { return sizeof(PhysicsState); }

    // Returns false when effective capacity is zero (capacity 0 or memory limit
    // smaller than one snapshot). Pushing while stepped back drops redo states.
    bool push(const PhysicsState& state);
    void clear();

    std::size_t size() const { return m_states.size(); }
    // Effective capacity after memory limit: min(capacity, memoryLimit / sizeof(PhysicsState)).
    std::size_t capacity() const { return m_capacity; }
    std::size_t requestedCapacity() const { return m_requestedCapacity; }
    std::size_t memoryLimitBytes() const { return m_memoryLimitBytes; }
    std::size_t memoryBytes() const { return m_states.size() * sizeof(PhysicsState); }
    std::size_t cursor() const { return m_cursor; }

    std::optional<PhysicsState> latest() const;     // newest pushed, cursor unchanged
    std::optional<PhysicsState> restoreLatest();    // newest pushed, moves cursor there
    std::optional<PhysicsState> current() const;    // state at cursor
    std::optional<PhysicsState> at(std::size_t index) const;  // index 0 = oldest

    bool canStepBack() const { return !m_states.empty() && m_cursor > 0; }
    bool canStepForward() const { return !m_states.empty() && m_cursor + 1 < m_states.size(); }
    std::optional<PhysicsState> stepBack();
    std::optional<PhysicsState> stepForward();

private:
    std::deque<PhysicsState> m_states;
    std::size_t m_cursor = 0;
    std::size_t m_requestedCapacity = 0;
    std::size_t m_memoryLimitBytes = 0;
    std::size_t m_capacity = 0;
};

// ---------------------------------------------------------------------------
// Trajectory / graph rendering utilities.
// ---------------------------------------------------------------------------

struct PolylinePoint {
    double x = 0.0;
    double y = 0.0;
};

using Polyline = std::vector<PolylinePoint>;

struct TrajectoryCurve {
    std::string label;
    std::vector<TrajectorySample> samples;  // includes the initial sample
    Polyline polyline;                      // same length as samples
    bool empty() const { return samples.empty(); }
};

Polyline toPolyline(const std::vector<TrajectorySample>& samples);

TrajectoryCurve trajectoryCurve(std::string label, const PhysicsState& initial, const PhysicsConfig& config,
                                const SimulationWorld& world, const std::vector<bool>& inputs, std::size_t ticks);

// Inputs are applied from tick 0 of the simulated run.
std::vector<TrajectoryCurve> jumpHoldReleaseCurves(const PhysicsState& initial, const PhysicsConfig& config,
                                                   const SimulationWorld& world, std::size_t ticks = 240);
TrajectoryCurve wavePathCurve(const PhysicsState& initial, const PhysicsConfig& config, const SimulationWorld& world,
                              std::size_t ticks = 240, std::size_t segmentTicks = 24);
TrajectoryCurve shipMomentumCurve(const PhysicsState& initial, const PhysicsConfig& config, const SimulationWorld& world,
                                  std::size_t ticks = 240, std::size_t holdTicks = 36, std::size_t releaseTicks = 36);
// Holds input from holdStartTick onward so orb interactions along the route fire.
TrajectoryCurve orbPathCurve(const PhysicsState& initial, const PhysicsConfig& config, const SimulationWorld& world,
                             std::size_t ticks = 240, std::size_t holdStartTick = 0);

struct GraphSeries {
    std::string label;
    std::string unit;
    std::vector<double> timeMs;
    std::vector<double> values;
    std::size_t size() const { return values.size(); }
};

// Sampled series for rendering. stride < 1 is treated as 1. maxPoints caps the
// number of samples: 0 returns an empty series and 1 returns only the first
// sample. The final sample is included whenever samples is non-empty and the
// cap allows (i.e. maxPoints >= 2, or the trajectory has a single sample).
class VelocityGraph {
public:
    static GraphSeries sampleX(const std::vector<TrajectorySample>& samples, std::size_t stride = 1,
                               std::size_t maxPoints = 4096);
    static GraphSeries sampleY(const std::vector<TrajectorySample>& samples, std::size_t stride = 1,
                               std::size_t maxPoints = 4096);
    static GraphSeries sampleSpeed(const std::vector<TrajectorySample>& samples, std::size_t stride = 1,
                                   std::size_t maxPoints = 4096);
    static std::vector<GraphSeries> sampleAll(const std::vector<TrajectorySample>& samples, std::size_t stride = 1,
                                              std::size_t maxPoints = 4096);
};

class PositionGraph {
public:
    static GraphSeries sampleX(const std::vector<TrajectorySample>& samples, std::size_t stride = 1,
                               std::size_t maxPoints = 4096);
    static GraphSeries sampleY(const std::vector<TrajectorySample>& samples, std::size_t stride = 1,
                               std::size_t maxPoints = 4096);
    static GraphSeries sampleDistance(const std::vector<TrajectorySample>& samples, std::size_t stride = 1,
                                      std::size_t maxPoints = 4096);
    static std::vector<GraphSeries> sampleAll(const std::vector<TrajectorySample>& samples, std::size_t stride = 1,
                                              std::size_t maxPoints = 4096);
};

} // namespace pulse
