#include "physics/Physics.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace pulse {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegPerRad = 180.0 / kPi;
// Padding for the portal-exit latch. A mini portal shrinks the player (at
// sizeMultiplier 4 the half-extent drops 60 -> 36, 24 units), which can pull
// the box off the portal edge on the next tick. Keep the latch until the
// player is clearly outside so the same portal does not fire twice.
constexpr double kPortalLatchPadding = 32.0;

bool setError(std::string* error, std::string text) {
    if (error) *error = std::move(text);
    return false;
}

bool finitePositive(double value) {
    return std::isfinite(value) && value > 0.0;
}

bool finiteInRange(double value, double low, double high) {
    return std::isfinite(value) && value >= low && value <= high;
}

CollisionBox playerBox(const PhysicsState& s, double half) {
    return CollisionBox{s.x - half, s.y - half, 2.0 * half, 2.0 * half};
}

bool hazardHitsPlayer(const PhysicsState& s, double half, const Hazard& hz) {
    const CollisionBox p = playerBox(s, half);
    if (!hz.isCircular()) {
        return p.intersects(CollisionBox{hz.x, hz.y, hz.w, hz.h});
    }
    const double cx = hz.centerX();
    const double cy = hz.centerY();
    const double nx = std::clamp(cx, p.left(), p.right());
    const double ny = std::clamp(cy, p.bottom(), p.top());
    const double dx = cx - nx;
    const double dy = cy - ny;
    return dx * dx + dy * dy <= hz.radius * hz.radius;
}

// dir = +1: nearest floor surface at or below the player; dir = -1: nearest
// ceiling surface at or above the player. Writes the snapped centre y.
bool findSurfaceY(double x, double y, double half, int dir, double range,
                  const SimulationWorld& world, double& outY) {
    bool found = false;
    double best = 0.0;
    for (const auto& b : world.solids) {
        if (x < b.left() || x > b.right()) continue;
        if (dir > 0) {
            const double candidate = b.top() + half + kSimSurfaceEpsilon;
            if (candidate > y + 1.0) continue;            // surface above the feet
            if (!found || candidate > best) { best = candidate; found = true; }
        } else {
            const double candidate = b.bottom() - half - kSimSurfaceEpsilon;
            if (candidate < y - 1.0) continue;            // surface below the head
            if (!found || candidate < best) { best = candidate; found = true; }
        }
    }
    if (!found) return false;
    if (std::abs(best - y) > range + 1.0 + kSimSurfaceEpsilon) return false;
    outY = best;
    return true;
}

void resolveAxisX(PhysicsState& s, double half, const SimulationWorld& world, double dx) {
    if (dx == 0.0) return;
    for (const auto& b : world.solids) {
        const CollisionBox p = playerBox(s, half);
        if (!p.intersects(b)) continue;
        s.x = (dx > 0.0) ? b.left() - half - kSimSurfaceEpsilon
                         : b.right() + half + kSimSurfaceEpsilon;
        s.vx = 0.0;
        s.collided = true;
    }
}

void resolveAxisY(PhysicsState& s, double half, const SimulationWorld& world, double dy) {
    if (dy == 0.0) return;
    for (const auto& b : world.solids) {
        const CollisionBox p = playerBox(s, half);
        if (!p.intersects(b)) continue;
        if (dy < 0.0) {
            s.y = b.top() + half + kSimSurfaceEpsilon;
            if (s.gravityDir > 0) s.grounded = true;
        } else {
            s.y = b.bottom() - half - kSimSurfaceEpsilon;
            if (s.gravityDir < 0) s.grounded = true;
        }
        s.vy = 0.0;
        s.collided = true;
        s.jumping = false;
    }
}

void applyOrb(PhysicsState& s, const OrbDef& orb, const PhysicsConfig& cfg) {
    const double jump = cfg.cubeJumpVelocity;
    // gravityDir is +1 when gravity pulls down (impulse away from gravity is +y)
    // and -1 when gravity pulls up (impulse is -y).
    const double away = static_cast<double>(s.gravityDir);
    s.grounded = false;
    s.jumping = false;
    switch (orb.kind) {
        case OrbKind::Yellow: s.vy = jump * away; break;
        case OrbKind::Pink: s.vy = 0.75 * jump * away; break;
        case OrbKind::Red: s.vy = 1.35 * jump * away; break;
        case OrbKind::Black: s.vy = 1.15 * jump * away; break;
        case OrbKind::Blue:
            s.gravityDir = -s.gravityDir;
            s.vy = 0.8 * jump * static_cast<double>(s.gravityDir);
            break;
        case OrbKind::Green:
            s.gravityDir = -s.gravityDir;
            s.vy = 0.0;
            break;
        case OrbKind::Count:
        default: break;
    }
    ++s.orbsTriggered;
    s.lastOrbX = orb.x;
    s.lastOrbY = orb.y;
    s.lastOrbKind = static_cast<int>(orb.kind);
}

void applyPad(PhysicsState& s, const PadDef& pad, const PhysicsConfig& cfg) {
    const double jump = cfg.cubeJumpVelocity;
    const double away = static_cast<double>(s.gravityDir);
    s.grounded = false;
    s.jumping = false;
    switch (pad.kind) {
        case PadKind::Yellow: s.vy = 1.1 * jump * away; break;
        case PadKind::Pink: s.vy = 0.75 * jump * away; break;
        case PadKind::Red: s.vy = 1.45 * jump * away; break;
        case PadKind::Blue:
            s.gravityDir = -s.gravityDir;
            s.vy = 0.8 * jump * static_cast<double>(s.gravityDir);
            break;
        case PadKind::Count:
        default: break;
    }
    ++s.padsTriggered;
    s.lastPadX = pad.x + pad.w * 0.5;
    s.lastPadY = pad.y + pad.h * 0.5;
    s.lastPadKind = static_cast<int>(pad.kind);
}

void applyPortal(PhysicsState& s, const PortalDef& portal, const PhysicsConfig& cfg) {
    switch (portal.kind) {
        case PortalKind::Mode:
            s.mode = portal.targetMode;
            s.jumping = false;
            break;
        case PortalKind::Gravity:
            s.gravityDir = portal.gravityDir;
            break;
        case PortalKind::Speed:
            s.speedMultiplier = portal.speedMultiplier;
            break;
        case PortalKind::Mini:
            s.mini = portal.mini;
            s.sizeMultiplier = (portal.mini ? kSimMiniScale : 1.0) * cfg.sizeMultiplier;
            break;
        case PortalKind::Count:
        default: break;
    }
    ++s.portalsEntered;
    s.lastPortalX = portal.x + portal.w * 0.5;
    s.lastPortalY = portal.y + portal.h * 0.5;
    s.lastPortalKind = static_cast<int>(portal.kind);
}

template <typename Fn>
GraphSeries sampleSeries(std::string label, std::string unit, const std::vector<TrajectorySample>& samples,
                         std::size_t stride, std::size_t maxPoints, Fn&& valueAt) {
    GraphSeries series;
    series.label = std::move(label);
    series.unit = std::move(unit);
    if (samples.empty() || maxPoints == 0) return series;

    const std::size_t n = samples.size();
    const std::size_t baseStep = (stride == 0) ? 1 : stride;
    if (n == 1 || maxPoints == 1) {
        series.timeMs.push_back(samples.front().timeMs);
        series.values.push_back(valueAt(0));
        return series;
    }
    const std::size_t resourceStep = (n - 1 + (maxPoints - 1) - 1) / (maxPoints - 1);
    const std::size_t step = std::max(baseStep, std::max<std::size_t>(1, resourceStep));

    std::size_t last = std::numeric_limits<std::size_t>::max();
    for (std::size_t i = 0; i < n; i += step) {
        series.timeMs.push_back(samples[i].timeMs);
        series.values.push_back(valueAt(i));
        last = i;
    }
    if (last != n - 1) {
        series.timeMs.push_back(samples.back().timeMs);
        series.values.push_back(valueAt(n - 1));
    }
    return series;
}

} // namespace

// ---------------------------------------------------------------------------
// Geometry.
// ---------------------------------------------------------------------------

bool CollisionBox::intersects(const CollisionBox& other) const {
    return left() < other.right() && right() > other.left() &&
           bottom() < other.top() && top() > other.bottom();
}

bool CollisionBox::contains(double px, double py) const {
    return px >= left() && px < right() && py >= bottom() && py < top();
}

bool CollisionBox::valid() const {
    return std::isfinite(x) && std::isfinite(y) && finitePositive(w) && finitePositive(h);
}

Hazard Hazard::box(double x, double y, double w, double h) {
    Hazard hz;
    hz.x = x; hz.y = y; hz.w = w; hz.h = h;
    return hz;
}

Hazard Hazard::spike(double x, double y, double w, double h) {
    return box(x, y, w, h);
}

Hazard Hazard::saw(double cx, double cy, double radius) {
    Hazard hz;
    hz.x = cx - radius;
    hz.y = cy - radius;
    hz.w = 2.0 * radius;
    hz.h = 2.0 * radius;
    hz.radius = radius;
    return hz;
}

bool Hazard::valid() const {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h) ||
        !std::isfinite(radius) || radius < 0.0) {
        return false;
    }
    if (radius > 0.0) return w >= 0.0 && h >= 0.0;
    return w > 0.0 && h > 0.0;
}

bool isValidGameMode(GameMode mode) {
    return static_cast<unsigned>(mode) < static_cast<unsigned>(GameMode::Count);
}

// ---------------------------------------------------------------------------
// Validation.
// ---------------------------------------------------------------------------

bool SimulationWorld::valid(std::string* error) const {
    if (!std::isfinite(endX)) return setError(error, "endX is not finite");
    for (std::size_t i = 0; i < solids.size(); ++i) {
        if (!solids[i].valid()) return setError(error, "solid " + std::to_string(i) + " is invalid");
    }
    for (std::size_t i = 0; i < hazards.size(); ++i) {
        if (!hazards[i].valid()) return setError(error, "hazard " + std::to_string(i) + " is invalid");
    }
    for (std::size_t i = 0; i < orbs.size(); ++i) {
        const OrbDef& orb = orbs[i];
        if (!std::isfinite(orb.x) || !std::isfinite(orb.y) || !finitePositive(orb.radius) ||
            static_cast<unsigned>(orb.kind) >= static_cast<unsigned>(OrbKind::Count)) {
            return setError(error, "orb " + std::to_string(i) + " is invalid");
        }
    }
    for (std::size_t i = 0; i < pads.size(); ++i) {
        const PadDef& pad = pads[i];
        if (!CollisionBox{pad.x, pad.y, pad.w, pad.h}.valid() ||
            static_cast<unsigned>(pad.kind) >= static_cast<unsigned>(PadKind::Count)) {
            return setError(error, "pad " + std::to_string(i) + " is invalid");
        }
    }
    for (std::size_t i = 0; i < portals.size(); ++i) {
        const PortalDef& p = portals[i];
        if (!CollisionBox{p.x, p.y, p.w, p.h}.valid() ||
            static_cast<unsigned>(p.kind) >= static_cast<unsigned>(PortalKind::Count)) {
            return setError(error, "portal " + std::to_string(i) + " is invalid");
        }
        switch (p.kind) {
            case PortalKind::Mode:
                if (!isValidGameMode(p.targetMode)) return setError(error, "portal " + std::to_string(i) + " has invalid target mode");
                break;
            case PortalKind::Gravity:
                if (p.gravityDir != 1 && p.gravityDir != -1) return setError(error, "portal " + std::to_string(i) + " has invalid gravityDir");
                break;
            case PortalKind::Speed:
                if (!finiteInRange(p.speedMultiplier, 0.01, 10.0)) return setError(error, "portal " + std::to_string(i) + " has invalid speed");
                break;
            case PortalKind::Mini:
            case PortalKind::Count:
                break;
        }
    }
    return true;
}

bool PhysicsConfig::valid(std::string* error) const {
    if (!isValidGameMode(mode)) return setError(error, "mode is out of range");
    if (gravityDir != 1 && gravityDir != -1) return setError(error, "gravityDir must be +1 or -1");
    if (!finiteInRange(speedMultiplier, 0.01, 10.0)) return setError(error, "speedMultiplier must be finite and within [0.01, 10]");
    if (!finiteInRange(sizeMultiplier, 0.01, 4.0)) return setError(error, "sizeMultiplier must be finite and within [0.01, 4]");
    if (!finiteInRange(playerSize, 4.0, 128.0)) return setError(error, "playerSize must be finite and within [4, 128]");
    if (!finiteInRange(baseSpeed, 1.0, 100000.0)) return setError(error, "baseSpeed must be finite and positive");
    if (!finiteInRange(gravity, 0.0, 1.0e7)) return setError(error, "gravity must be finite and non-negative");
    if (!finiteInRange(cubeJumpVelocity, 0.0, 1.0e6)) return setError(error, "cubeJumpVelocity must be finite and non-negative");
    if (!finiteInRange(maxFallSpeed, 1.0, 1.0e6)) return setError(error, "maxFallSpeed must be finite and positive");
    if (!finiteInRange(shipGravity, 0.0, 1.0e7) || !finiteInRange(shipThrust, 0.0, 1.0e7) || !finiteInRange(shipMaxSpeed, 1.0, 1.0e6))
        return setError(error, "ship constants are invalid");
    if (!finiteInRange(ufoGravity, 0.0, 1.0e7) || !finiteInRange(ufoFlapVelocity, 0.0, 1.0e6) || !finiteInRange(ufoMaxSpeed, 1.0, 1.0e6))
        return setError(error, "ufo constants are invalid");
    if (!finiteInRange(waveSlope, 0.0, 100.0)) return setError(error, "waveSlope must be finite and non-negative");
    if (!finiteInRange(robotJumpVelocity, 0.0, 1.0e6) || !finiteInRange(robotHoldAccel, 0.0, 1.0e7) ||
        !finiteInRange(robotMaxJumpVelocity, 0.0, 1.0e6) || robotMaxHoldTicks < 0 || robotMaxHoldTicks > 240)
        return setError(error, "robot constants are invalid");
    if (!finiteInRange(spiderTeleportRange, 0.0, 1.0e6)) return setError(error, "spiderTeleportRange must be finite and non-negative");
    if (!finiteInRange(swingGravity, 0.0, 1.0e7) || !finiteInRange(swingMaxSpeed, 1.0, 1.0e6))
        return setError(error, "swing constants are invalid");
    if (!finiteInRange(platformerSpeedScale, 0.01, 4.0) || !finiteInRange(platformerVerticalScale, 0.01, 4.0))
        return setError(error, "platformer scales must be finite and positive");
    return true;
}

bool PhysicsState::valid() const {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(vx) || !std::isfinite(vy) ||
        !std::isfinite(rotation) || !std::isfinite(speedMultiplier) || !std::isfinite(sizeMultiplier) ||
        !std::isfinite(lastOrbX) || !std::isfinite(lastOrbY) || !std::isfinite(lastPortalX) ||
        !std::isfinite(lastPortalY) || !std::isfinite(lastPadX) || !std::isfinite(lastPadY) ||
        !std::isfinite(dualX) || !std::isfinite(dualY)) {
        return false;
    }
    if (!isValidGameMode(mode)) return false;
    if (gravityDir != 1 && gravityDir != -1) return false;
    if (dualGravityDir != 1 && dualGravityDir != -1) return false;
    if (!finiteInRange(speedMultiplier, 0.01, 10.0)) return false;
    if (!finiteInRange(sizeMultiplier, 0.01, 4.0)) return false;
    return true;
}

TrajectorySample sampleFromState(const PhysicsState& state) {
    TrajectorySample sample;
    sample.tick = state.tick;
    sample.timeMs = ticksToMs(static_cast<std::int64_t>(state.tick));
    sample.x = state.x;
    sample.y = state.y;
    sample.vx = state.vx;
    sample.vy = state.vy;
    sample.rotation = state.rotation;
    sample.gravityDir = state.gravityDir;
    sample.mode = state.mode;
    sample.speedMultiplier = state.speedMultiplier;
    sample.sizeMultiplier = state.sizeMultiplier;
    sample.grounded = state.grounded;
    sample.holding = state.holding;
    sample.collided = state.collided;
    sample.dead = state.dead;
    sample.completed = state.completed;
    sample.jumping = state.jumping;
    return sample;
}

// ---------------------------------------------------------------------------
// Simulator.
// ---------------------------------------------------------------------------

OperationResult PhysicsSimulator::reset(const PhysicsState& initial, const PhysicsConfig& config, const SimulationWorld& world) {
    std::string error;
    if (!config.valid(&error)) return OperationResult::failure("invalid physics config: " + error);
    if (!world.valid(&error)) return OperationResult::failure("invalid simulation world: " + error);
    if (!std::isfinite(initial.x) || !std::isfinite(initial.y) || !std::isfinite(initial.vx) ||
        !std::isfinite(initial.vy) || !std::isfinite(initial.rotation) || !std::isfinite(initial.dualX) ||
        !std::isfinite(initial.dualY)) {
        return OperationResult::failure("invalid initial state: non-finite position, velocity or rotation");
    }

    PhysicsState fresh = initial;
    fresh.mode = config.mode;
    fresh.speedMultiplier = config.speedMultiplier;
    fresh.mini = config.mini;
    fresh.sizeMultiplier = config.effectiveSizeMultiplier();
    fresh.gravityDir = config.gravityDir;
    fresh.holding = false;
    fresh.grounded = config.startGrounded || initial.grounded;
    fresh.collided = false;
    fresh.dead = false;
    fresh.completed = false;
    fresh.deathCause = DeathCause::None;
    fresh.jumping = false;
    fresh.jumpHoldTicks = 0;
    fresh.airTicks = 0;
    fresh.modeCounter = 0;
    fresh.orbsTriggered = 0;
    fresh.portalsEntered = 0;
    fresh.padsTriggered = 0;
    fresh.lastOrbX = 0.0; fresh.lastOrbY = 0.0;
    fresh.lastPortalX = 0.0; fresh.lastPortalY = 0.0;
    fresh.lastPadX = 0.0; fresh.lastPadY = 0.0;
    fresh.lastOrbKind = 0; fresh.lastPortalKind = 0; fresh.lastPadKind = 0;
    fresh.lastOrbIndex = -1; fresh.lastPortalIndex = -1; fresh.lastPadIndex = -1;
    fresh.dualGravityDir = (initial.dualGravityDir == -1) ? -1 : 1;
    fresh.dualGrounded = initial.dualGrounded;
    fresh.dualDead = initial.dualDead;
    fresh.dualOrbsTriggered = 0;
    fresh.dualPortalsEntered = 0;
    if (!fresh.valid()) return OperationResult::failure("invalid initial state after reset normalization");

    m_state = fresh;
    m_config = config;
    m_world = world;
    m_ready = true;
    return OperationResult::success();
}

OperationResult PhysicsSimulator::reset(const PhysicsConfig& config, const SimulationWorld& world) {
    return reset(PhysicsState{}, config, world);
}

PhysicsState PhysicsSimulator::step(bool input) {
    if (!m_ready) return m_state;
    stepInPlace(input);
    return m_state;
}

std::vector<TrajectorySample> PhysicsSimulator::run(const std::vector<bool>& inputs, std::size_t ticks) {
    std::vector<TrajectorySample> samples;
    if (!m_ready) return samples;
    const std::size_t limit = std::min(ticks, kSimMaxRunTicks);
    samples.reserve(limit);
    for (std::size_t i = 0; i < limit; ++i) {
        const bool input = (i < inputs.size()) ? inputs[i] : false;
        stepInPlace(input);
        samples.push_back(sampleFromState(m_state));
    }
    return samples;
}

std::vector<TrajectorySample> PhysicsSimulator::run(std::size_t ticks, bool input) {
    std::vector<TrajectorySample> samples;
    if (!m_ready) return samples;
    const std::size_t limit = std::min(ticks, kSimMaxRunTicks);
    samples.reserve(limit);
    for (std::size_t i = 0; i < limit; ++i) {
        stepInPlace(input);
        samples.push_back(sampleFromState(m_state));
    }
    return samples;
}

std::vector<TrajectorySample> PhysicsSimulator::predict(const std::vector<bool>& inputs, std::size_t maxTicks) const {
    if (!m_ready) return {};
    PhysicsSimulator copy = *this;
    return copy.run(inputs, maxTicks);
}

std::vector<AlternativeOutcome> PhysicsSimulator::predictAlternatives(const std::vector<std::vector<bool>>& plans,
                                                                     std::size_t maxTicks) const {
    std::vector<AlternativeOutcome> outcomes;
    if (!m_ready) return outcomes;
    const std::size_t limit = std::min(maxTicks, kSimMaxRunTicks);
    outcomes.reserve(plans.size());
    for (std::size_t planIndex = 0; planIndex < plans.size(); ++planIndex) {
        const std::vector<bool>& plan = plans[planIndex];
        PhysicsSimulator sim = *this;
        AlternativeOutcome outcome;
        outcome.planIndex = planIndex;
        outcome.finalX = sim.m_state.x;
        outcome.finalY = sim.m_state.y;
        outcome.maxX = sim.m_state.x;
        outcome.minY = sim.m_state.y;
        outcome.maxY = sim.m_state.y;
        if (sim.m_state.dead) {
            outcome.dead = true;
            outcome.deathCause = sim.m_state.deathCause;
            outcome.deathTick = sim.m_state.tick;
            outcomes.push_back(outcome);
            continue;
        }
        if (sim.m_state.completed) {
            outcome.completed = true;
            outcome.completionTick = sim.m_state.tick;
            outcomes.push_back(outcome);
            continue;
        }
        for (std::size_t i = 0; i < limit; ++i) {
            const bool input = (i < plan.size()) ? plan[i] : false;
            const PhysicsState next = sim.step(input);
            ++outcome.ticksSimulated;
            outcome.finalX = next.x;
            outcome.finalY = next.y;
            outcome.maxX = std::max(outcome.maxX, next.x);
            outcome.minY = std::min(outcome.minY, next.y);
            outcome.maxY = std::max(outcome.maxY, next.y);
            if (next.dead) {
                outcome.dead = true;
                outcome.deathCause = next.deathCause;
                outcome.deathTick = next.tick;
                break;
            }
            if (next.completed) {
                outcome.completed = true;
                outcome.completionTick = next.tick;
                break;
            }
        }
        outcomes.push_back(outcome);
    }
    return outcomes;
}

bool PhysicsSimulator::restore(const PhysicsState& snapshot) {
    if (!m_ready || !snapshot.valid()) return false;
    m_state = snapshot;
    return true;
}

void PhysicsSimulator::stepInPlace(bool input) {
    PhysicsState& s = m_state;
    const PhysicsConfig& cfg = m_config;
    const SimulationWorld& world = m_world;
    const double dt = kSimTickSeconds;

    const bool prevHolding = s.holding;
    s.holding = input;
    if (s.dead || s.completed) {
        ++s.tick;
        return;
    }

    const double half = 0.5 * cfg.playerSize * s.sizeMultiplier;
    const bool pressEdge = input && !prevHolding;
    const bool platformer = isPlatformer(s.mode);
    const double speedScale = platformer ? cfg.platformerSpeedScale : 1.0;
    const double vertScale = platformer ? cfg.platformerVerticalScale : 1.0;
    const double baseVx = cfg.baseSpeed * s.speedMultiplier * speedScale;
    bool forceGrounded = false;

    s.collided = false;
    s.vx = baseVx;

    switch (s.mode) {
        case GameMode::Cube:
        case GameMode::PlatformerCube: {
            const bool canJump = (s.mode == GameMode::Cube) ? input : pressEdge;
            if (s.grounded && canJump) {
                s.vy = cfg.cubeJumpVelocity * static_cast<double>(s.gravityDir);
                s.grounded = false;
                s.jumping = false;
            }
            s.vy -= static_cast<double>(s.gravityDir) * cfg.gravity * vertScale * dt;
            if (s.gravityDir > 0) {
                if (s.vy < -cfg.maxFallSpeed) s.vy = -cfg.maxFallSpeed;
            } else if (s.vy > cfg.maxFallSpeed) {
                s.vy = cfg.maxFallSpeed;
            }
            if (s.mode == GameMode::Cube) {
                if (s.grounded) s.rotation = std::round(s.rotation / 90.0) * 90.0;
                else s.rotation += 720.0 * dt * static_cast<double>(s.gravityDir);
            } else {
                s.rotation = 0.0;
            }
            break;
        }
        case GameMode::Ship:
        case GameMode::PlatformerShip: {
            s.vy -= static_cast<double>(s.gravityDir) * cfg.shipGravity * vertScale * dt;
            if (input) s.vy += static_cast<double>(s.gravityDir) * cfg.shipThrust * vertScale * dt;
            s.vy = std::clamp(s.vy, -cfg.shipMaxSpeed, cfg.shipMaxSpeed);
            s.rotation = std::clamp(std::atan2(s.vy, std::max(1.0, std::abs(s.vx))) * kDegPerRad, -50.0, 50.0);
            break;
        }
        case GameMode::Ball: {
            if (pressEdge) {
                s.gravityDir = -s.gravityDir;
                s.vy = 0.0;
                s.grounded = false;
            }
            s.vy -= static_cast<double>(s.gravityDir) * cfg.gravity * dt;
            if (s.gravityDir > 0) {
                if (s.vy < -cfg.maxFallSpeed) s.vy = -cfg.maxFallSpeed;
            } else if (s.vy > cfg.maxFallSpeed) {
                s.vy = cfg.maxFallSpeed;
            }
            s.rotation -= (s.vx * dt / std::max(1.0, half)) * kDegPerRad;
            s.rotation = std::fmod(s.rotation, 360.0);
            break;
        }
        case GameMode::Ufo:
        case GameMode::PlatformerUfo: {
            s.vy -= static_cast<double>(s.gravityDir) * cfg.ufoGravity * vertScale * dt;
            bool flap = false;
            if (s.mode == GameMode::Ufo) {
                flap = pressEdge;
                s.modeCounter = 0;
            } else if (pressEdge) {
                flap = true;
                s.modeCounter = 0;
            } else if (input) {
                ++s.modeCounter;
                if (s.modeCounter >= kSimUfoAutoFlapTicks) {
                    s.modeCounter = 0;
                    flap = true;
                }
            } else {
                s.modeCounter = 0;
            }
            if (flap) {
                s.vy = cfg.ufoFlapVelocity * vertScale * static_cast<double>(s.gravityDir);
                s.grounded = false;
            }
            s.vy = std::clamp(s.vy, -cfg.ufoMaxSpeed, cfg.ufoMaxSpeed);
            s.rotation = 0.0;
            break;
        }
        case GameMode::Wave: {
            // Wave ignores gravity: holding climbs, releasing dives.
            const double dir = input ? 1.0 : -1.0;
            s.vy = dir * std::abs(s.vx) * cfg.waveSlope;
            s.rotation = std::atan2(s.vy, s.vx) * kDegPerRad;
            break;
        }
        case GameMode::Robot:
        case GameMode::PlatformerRobot: {
            const bool wantsJump = (s.mode == GameMode::Robot) ? (input && s.grounded) : (pressEdge && s.grounded);
            if (wantsJump) {
                s.vy = cfg.robotJumpVelocity * static_cast<double>(s.gravityDir);
                s.grounded = false;
                s.jumping = true;
                s.jumpHoldTicks = 0;
            }
            bool boostApplied = false;
            if (s.jumping) {
                if (input && s.jumpHoldTicks < cfg.robotMaxHoldTicks) {
                    const double cap = cfg.robotMaxJumpVelocity * vertScale;
                    s.vy += static_cast<double>(s.gravityDir) * cfg.robotHoldAccel * vertScale * dt;
                    s.vy = std::clamp(s.vy, -cap, cap);
                    ++s.jumpHoldTicks;
                    boostApplied = true;
                    if (s.jumpHoldTicks >= cfg.robotMaxHoldTicks) s.jumping = false;
                } else {
                    s.jumping = false;
                }
            }
            if (!boostApplied) {
                s.vy -= static_cast<double>(s.gravityDir) * cfg.gravity * vertScale * dt;
                if (s.gravityDir > 0) {
                    if (s.vy < -cfg.maxFallSpeed) s.vy = -cfg.maxFallSpeed;
                } else if (s.vy > cfg.maxFallSpeed) {
                    s.vy = cfg.maxFallSpeed;
                }
            }
            s.rotation = 0.0;
            break;
        }
        case GameMode::Spider:
        case GameMode::PlatformerSpider: {
            s.vy -= static_cast<double>(s.gravityDir) * cfg.gravity * dt;
            if (s.gravityDir > 0) {
                if (s.vy < -cfg.maxFallSpeed) s.vy = -cfg.maxFallSpeed;
            } else if (s.vy > cfg.maxFallSpeed) {
                s.vy = cfg.maxFallSpeed;
            }
            s.jumping = false;
            if (pressEdge) {
                double snapY = 0.0;
                if (s.mode == GameMode::Spider) {
                    const int newDir = -s.gravityDir;
                    if (findSurfaceY(s.x, s.y, half, newDir, cfg.spiderTeleportRange, world, snapY)) {
                        s.y = snapY;
                        s.gravityDir = newDir;
                        s.vy = 0.0;
                        s.vx = baseVx;
                        forceGrounded = true;
                        ++s.modeCounter;
                    } else {
                        s.gravityDir = newDir;
                        s.vy = 0.0;
                    }
                } else if (findSurfaceY(s.x, s.y, half, s.gravityDir, cfg.spiderTeleportRange, world, snapY)) {
                    s.y = snapY;
                    s.vy = 0.0;
                    s.vx = baseVx;
                    forceGrounded = true;
                    ++s.modeCounter;
                }
            }
            s.rotation = (s.gravityDir < 0) ? 180.0 : 0.0;
            break;
        }
        case GameMode::Swing:
        case GameMode::PlatformerSwing: {
            if (s.mode == GameMode::Swing) {
                s.gravityDir = input ? -1 : 1;
            } else if (pressEdge) {
                s.gravityDir = -s.gravityDir;
            }
            s.vy -= static_cast<double>(s.gravityDir) * cfg.swingGravity * vertScale * dt;
            s.vy = std::clamp(s.vy, -cfg.swingMaxSpeed, cfg.swingMaxSpeed);
            s.rotation = std::clamp(std::atan2(s.vy, std::max(1.0, std::abs(s.vx))) * kDegPerRad, -60.0, 60.0);
            break;
        }
        case GameMode::Count:
        default:
            break;
    }

    s.grounded = false;

    if (s.mode == GameMode::Wave) {
        s.x += s.vx * dt;
        s.y += s.vy * dt;
        const CollisionBox p = playerBox(s, half);
        for (const auto& b : world.solids) {
            if (p.intersects(b)) {
                s.collided = true;
                s.dead = true;
                s.deathCause = DeathCause::Collision;
                ++s.tick;
                return;
            }
        }
    } else {
        const double dx = s.vx * dt;
        s.x += dx;
        resolveAxisX(s, half, world, dx);
        const double dy = s.vy * dt;
        s.y += dy;
        resolveAxisY(s, half, world, dy);
    }

    if (forceGrounded) s.grounded = true;

    for (const auto& hz : world.hazards) {
        if (hazardHitsPlayer(s, half, hz)) {
            s.dead = true;
            s.deathCause = DeathCause::Hazard;
            s.grounded = false;
            ++s.tick;
            return;
        }
    }

    {
        int rawHit = -1;
        const CollisionBox p = playerBox(s, half);
        for (std::size_t i = 0; i < world.portals.size(); ++i) {
            const PortalDef& portal = world.portals[i];
            if (p.intersects(CollisionBox{portal.x, portal.y, portal.w, portal.h})) {
                rawHit = static_cast<int>(i);
                if (rawHit != s.lastPortalIndex) applyPortal(s, portal, cfg);
                break;
            }
        }
        if (rawHit >= 0) {
            s.lastPortalIndex = rawHit;
        } else if (s.lastPortalIndex >= 0 &&
                   static_cast<std::size_t>(s.lastPortalIndex) < world.portals.size()) {
            const PortalDef& prev = world.portals[static_cast<std::size_t>(s.lastPortalIndex)];
            const CollisionBox padded{prev.x - kPortalLatchPadding, prev.y - kPortalLatchPadding,
                                      prev.w + 2.0 * kPortalLatchPadding, prev.h + 2.0 * kPortalLatchPadding};
            if (!p.intersects(padded)) s.lastPortalIndex = -1;
        } else {
            s.lastPortalIndex = -1;
        }
    }

    {
        int hit = -1;
        const CollisionBox p = playerBox(s, half);
        for (std::size_t i = 0; i < world.pads.size(); ++i) {
            const PadDef& pad = world.pads[i];
            if (p.intersects(CollisionBox{pad.x, pad.y, pad.w, pad.h})) {
                hit = static_cast<int>(i);
                if (hit != s.lastPadIndex) applyPad(s, pad, cfg);
                break;
            }
        }
        s.lastPadIndex = hit;
    }

    {
        const double orbHalf = half * 0.6;
        int hit = -1;
        for (std::size_t i = 0; i < world.orbs.size(); ++i) {
            const OrbDef& orb = world.orbs[i];
            const double dx = s.x - orb.x;
            const double dy = s.y - orb.y;
            const double rr = orb.radius + orbHalf;
            if (dx * dx + dy * dy <= rr * rr) {
                hit = static_cast<int>(i);
                if (input && hit != s.lastOrbIndex) applyOrb(s, orb, cfg);
                break;
            }
        }
        if (hit >= 0 && input) s.lastOrbIndex = hit;
        else s.lastOrbIndex = -1;
    }

    if (world.endX > 0.0 && s.x >= world.endX) {
        s.completed = true;
    }

    if (s.grounded) {
        s.airTicks = 0;
    } else if (s.airTicks < 1000000) {
        ++s.airTicks;
    }

    ++s.tick;
}

// ---------------------------------------------------------------------------
// Snapshot ring.
// ---------------------------------------------------------------------------

PhysicsSnapshotRing::PhysicsSnapshotRing(std::size_t capacity, std::size_t memoryLimitBytes)
    : m_requestedCapacity(capacity),
      m_memoryLimitBytes(memoryLimitBytes),
      m_capacity(std::min(capacity, memoryLimitBytes / sizeof(PhysicsState))) {}

bool PhysicsSnapshotRing::push(const PhysicsState& state) {
    if (m_capacity == 0) return false;
    if (m_cursor + 1 < m_states.size()) {
        m_states.erase(m_states.begin() + static_cast<std::ptrdiff_t>(m_cursor + 1), m_states.end());
    }
    m_states.push_back(state);
    while (m_states.size() > m_capacity) m_states.pop_front();
    m_cursor = m_states.size() - 1;
    return true;
}

void PhysicsSnapshotRing::clear() {
    m_states.clear();
    m_cursor = 0;
}

std::optional<PhysicsState> PhysicsSnapshotRing::latest() const {
    if (m_states.empty()) return std::nullopt;
    return m_states.back();
}

std::optional<PhysicsState> PhysicsSnapshotRing::restoreLatest() {
    if (m_states.empty()) return std::nullopt;
    m_cursor = m_states.size() - 1;
    return m_states[m_cursor];
}

std::optional<PhysicsState> PhysicsSnapshotRing::current() const {
    if (m_states.empty()) return std::nullopt;
    return m_states[m_cursor];
}

std::optional<PhysicsState> PhysicsSnapshotRing::at(std::size_t index) const {
    if (index >= m_states.size()) return std::nullopt;
    return m_states[index];
}

std::optional<PhysicsState> PhysicsSnapshotRing::stepBack() {
    if (!canStepBack()) return std::nullopt;
    --m_cursor;
    return m_states[m_cursor];
}

std::optional<PhysicsState> PhysicsSnapshotRing::stepForward() {
    if (!canStepForward()) return std::nullopt;
    ++m_cursor;
    return m_states[m_cursor];
}

// ---------------------------------------------------------------------------
// Trajectory / graph utilities.
// ---------------------------------------------------------------------------

Polyline toPolyline(const std::vector<TrajectorySample>& samples) {
    Polyline line;
    line.reserve(samples.size());
    for (const auto& sample : samples) line.push_back(PolylinePoint{sample.x, sample.y});
    return line;
}

TrajectoryCurve trajectoryCurve(std::string label, const PhysicsState& initial, const PhysicsConfig& config,
                                const SimulationWorld& world, const std::vector<bool>& inputs, std::size_t ticks) {
    TrajectoryCurve curve;
    curve.label = std::move(label);
    PhysicsSimulator sim;
    if (!sim.reset(initial, config, world)) return curve;
    curve.samples.push_back(sampleFromState(sim.state()));
    auto tail = sim.run(inputs, ticks);
    curve.samples.insert(curve.samples.end(), tail.begin(), tail.end());
    curve.polyline = toPolyline(curve.samples);
    return curve;
}

std::vector<TrajectoryCurve> jumpHoldReleaseCurves(const PhysicsState& initial, const PhysicsConfig& config,
                                                   const SimulationWorld& world, std::size_t ticks) {
    const std::size_t n = std::min(ticks, kSimMaxRunTicks);
    std::vector<bool> tap(n, false);
    if (n > 0) tap[0] = true;
    std::vector<bool> holdThenRelease(n, false);
    for (std::size_t i = 0; i < n && i < 36; ++i) holdThenRelease[i] = true;
    std::vector<bool> held(n, true);

    std::vector<TrajectoryCurve> curves;
    curves.reserve(3);
    curves.push_back(trajectoryCurve("jump_release", initial, config, world, tap, ticks));
    curves.push_back(trajectoryCurve("jump_hold_release", initial, config, world, holdThenRelease, ticks));
    curves.push_back(trajectoryCurve("jump_hold_all", initial, config, world, held, ticks));
    return curves;
}

TrajectoryCurve wavePathCurve(const PhysicsState& initial, const PhysicsConfig& config, const SimulationWorld& world,
                              std::size_t ticks, std::size_t segmentTicks) {
    PhysicsConfig waveConfig = config;
    waveConfig.mode = GameMode::Wave;
    const std::size_t n = std::min(ticks, kSimMaxRunTicks);
    const std::size_t segment = std::max<std::size_t>(1, segmentTicks);
    std::vector<bool> inputs(n, false);
    for (std::size_t i = 0; i < n; ++i) inputs[i] = ((i / segment) % 2) == 0;
    return trajectoryCurve("wave_path", initial, waveConfig, world, inputs, ticks);
}

TrajectoryCurve shipMomentumCurve(const PhysicsState& initial, const PhysicsConfig& config, const SimulationWorld& world,
                                  std::size_t ticks, std::size_t holdTicks, std::size_t releaseTicks) {
    PhysicsConfig shipConfig = config;
    shipConfig.mode = GameMode::Ship;
    const std::size_t n = std::min(ticks, kSimMaxRunTicks);
    const std::size_t hold = std::clamp<std::size_t>(holdTicks, 1, kSimMaxRunTicks);
    const std::size_t release = std::clamp<std::size_t>(releaseTicks, 1, kSimMaxRunTicks);
    const std::size_t period = hold + release;
    std::vector<bool> inputs(n, false);
    for (std::size_t i = 0; i < n; ++i) inputs[i] = (i % period) < hold;
    return trajectoryCurve("ship_momentum", initial, shipConfig, world, inputs, ticks);
}

TrajectoryCurve orbPathCurve(const PhysicsState& initial, const PhysicsConfig& config, const SimulationWorld& world,
                             std::size_t ticks, std::size_t holdStartTick) {
    const std::size_t n = std::min(ticks, kSimMaxRunTicks);
    std::vector<bool> inputs(n, false);
    for (std::size_t i = holdStartTick; i < n; ++i) inputs[i] = true;
    return trajectoryCurve("orb_path", initial, config, world, inputs, ticks);
}

GraphSeries VelocityGraph::sampleX(const std::vector<TrajectorySample>& samples, std::size_t stride, std::size_t maxPoints) {
    return sampleSeries("velocity_x", "units/s", samples, stride, maxPoints,
                        [&samples](std::size_t i) { return samples[i].vx; });
}

GraphSeries VelocityGraph::sampleY(const std::vector<TrajectorySample>& samples, std::size_t stride, std::size_t maxPoints) {
    return sampleSeries("velocity_y", "units/s", samples, stride, maxPoints,
                        [&samples](std::size_t i) { return samples[i].vy; });
}

GraphSeries VelocityGraph::sampleSpeed(const std::vector<TrajectorySample>& samples, std::size_t stride, std::size_t maxPoints) {
    return sampleSeries("speed", "units/s", samples, stride, maxPoints,
                        [&samples](std::size_t i) { return std::hypot(samples[i].vx, samples[i].vy); });
}

std::vector<GraphSeries> VelocityGraph::sampleAll(const std::vector<TrajectorySample>& samples, std::size_t stride,
                                                  std::size_t maxPoints) {
    return {sampleX(samples, stride, maxPoints), sampleY(samples, stride, maxPoints),
            sampleSpeed(samples, stride, maxPoints)};
}

GraphSeries PositionGraph::sampleX(const std::vector<TrajectorySample>& samples, std::size_t stride, std::size_t maxPoints) {
    return sampleSeries("position_x", "units", samples, stride, maxPoints,
                        [&samples](std::size_t i) { return samples[i].x; });
}

GraphSeries PositionGraph::sampleY(const std::vector<TrajectorySample>& samples, std::size_t stride, std::size_t maxPoints) {
    return sampleSeries("position_y", "units", samples, stride, maxPoints,
                        [&samples](std::size_t i) { return samples[i].y; });
}

GraphSeries PositionGraph::sampleDistance(const std::vector<TrajectorySample>& samples, std::size_t stride,
                                          std::size_t maxPoints) {
    if (samples.empty()) {
        GraphSeries series;
        series.label = "path_distance";
        series.unit = "units";
        return series;
    }
    std::vector<double> cumulative(samples.size(), 0.0);
    for (std::size_t i = 1; i < samples.size(); ++i) {
        cumulative[i] = cumulative[i - 1] + std::hypot(samples[i].x - samples[i - 1].x, samples[i].y - samples[i - 1].y);
    }
    return sampleSeries("path_distance", "units", samples, stride, maxPoints,
                        [&cumulative](std::size_t i) { return cumulative[i]; });
}

std::vector<GraphSeries> PositionGraph::sampleAll(const std::vector<TrajectorySample>& samples, std::size_t stride,
                                                  std::size_t maxPoints) {
    return {sampleX(samples, stride, maxPoints), sampleY(samples, stride, maxPoints),
            sampleDistance(samples, stride, maxPoints)};
}

} // namespace pulse
