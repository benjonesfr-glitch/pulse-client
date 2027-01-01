#include "TestHarness.hpp"

#include "physics/FrameAnalyzer.hpp"
#include "physics/Physics.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace {

using namespace pulse;

PhysicsConfig configFor(GameMode mode) {
    PhysicsConfig config;
    config.mode = mode;
    return config;
}

PhysicsState startAt(double x, double y) {
    PhysicsState state;
    state.x = x;
    state.y = y;
    return state;
}

SimulationWorld floorWorld(double endX = -1.0) {
    SimulationWorld world;
    world.solids.push_back(CollisionBox{-200.0, 0.0, 2000.0, 30.0});
    world.endX = endX;
    return world;
}

SimulationWorld floorAndCeilingWorld() {
    SimulationWorld world = floorWorld();
    world.solids.push_back(CollisionBox{-200.0, 200.0, 2000.0, 30.0});
    return world;
}

std::vector<bool> holdPattern(std::size_t ticks, std::size_t hold, std::size_t release) {
    std::vector<bool> out(ticks, false);
    const std::size_t period = hold + release;
    for (std::size_t i = 0; i < ticks; ++i) out[i] = (i % period) < hold;
    return out;
}

bool sampleFinite(const TrajectorySample& s) {
    return std::isfinite(s.timeMs) && std::isfinite(s.x) && std::isfinite(s.y) && std::isfinite(s.vx) &&
           std::isfinite(s.vy) && std::isfinite(s.rotation) && std::isfinite(s.speedMultiplier) &&
           std::isfinite(s.sizeMultiplier);
}

bool allSamplesFinite(const std::vector<TrajectorySample>& samples) {
    for (const auto& s : samples) {
        if (!sampleFinite(s)) return false;
    }
    return !samples.empty();
}

int landingCount(const std::vector<TrajectorySample>& samples) {
    int count = 0;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        if (samples[i].grounded && (i == 0 || !samples[i - 1].grounded)) ++count;
    }
    return count;
}

double maxSampleY(const std::vector<TrajectorySample>& samples) {
    double best = -std::numeric_limits<double>::infinity();
    for (const auto& s : samples) best = std::max(best, s.y);
    return best;
}

double minSampleY(const std::vector<TrajectorySample>& samples) {
    double best = std::numeric_limits<double>::infinity();
    for (const auto& s : samples) best = std::min(best, s.y);
    return best;
}

} // namespace

PULSE_TEST(physics_constants_and_validation) {
    PULSE_NEAR(kSimulationTickHz, 240.0, 1e-12);
    PULSE_NEAR(kSimTickSeconds, 1.0 / 240.0, 1e-15);
    PULSE_NEAR(ticksToMs(240), 1000.0, 1e-12);
    PULSE_NEAR(ticksToMs(1), 4.166666666666667, 1e-12);

    PhysicsConfig config;
    PULSE_CHECK(config.valid());
    PULSE_CHECK(config.mode == GameMode::Cube);
    PULSE_CHECK(!config.mini);
    PULSE_NEAR(config.effectiveSizeMultiplier(), 1.0, 1e-15);
    config.mini = true;
    PULSE_NEAR(config.effectiveSizeMultiplier(), kSimMiniScale, 1e-15);

    SimulationWorld world;
    PULSE_CHECK(world.valid());
    PULSE_CHECK(world.endX <= 0.0);
    world.solids.push_back(CollisionBox{0.0, 0.0, 30.0, 30.0});
    world.hazards.push_back(Hazard::spike(60.0, 0.0, 30.0, 30.0));
    world.hazards.push_back(Hazard::saw(120.0, 40.0, 24.0));
    PULSE_CHECK(world.valid());
    PULSE_NEAR(world.hazards[1].radius, 24.0, 1e-15);
    PULSE_NEAR(world.hazards[1].centerX(), 120.0, 1e-12);

    PhysicsState state;
    PULSE_CHECK(state.valid());
    PULSE_EQ(state.tick, static_cast<std::uint64_t>(0));

    CollisionBox a{0.0, 0.0, 10.0, 10.0};
    CollisionBox touching{10.0, 0.0, 10.0, 10.0};
    CollisionBox overlapping{9.0, 0.0, 10.0, 10.0};
    PULSE_CHECK(!a.intersects(touching));
    PULSE_CHECK(a.intersects(overlapping));
    PULSE_CHECK(a.contains(5.0, 5.0));
    PULSE_CHECK(!a.contains(10.0, 5.0));

    // Invalid configs.
    PhysicsConfig bad;
    bad.mode = static_cast<GameMode>(200);
    PULSE_CHECK(!bad.valid());
    bad = PhysicsConfig{};
    bad.gravityDir = 0;
    PULSE_CHECK(!bad.valid());
    bad = PhysicsConfig{};
    bad.speedMultiplier = -1.0;
    PULSE_CHECK(!bad.valid());
    bad = PhysicsConfig{};
    bad.speedMultiplier = std::numeric_limits<double>::quiet_NaN();
    PULSE_CHECK(!bad.valid());
    bad = PhysicsConfig{};
    bad.sizeMultiplier = 0.0;
    PULSE_CHECK(!bad.valid());
    bad = PhysicsConfig{};
    bad.robotMaxHoldTicks = -1;
    PULSE_CHECK(!bad.valid());

    // Invalid worlds.
    SimulationWorld badWorld;
    badWorld.solids.push_back(CollisionBox{0.0, 0.0, 0.0, 10.0});
    PULSE_CHECK(!badWorld.valid());
    badWorld = SimulationWorld{};
    badWorld.hazards.push_back(Hazard{0.0, 0.0, 10.0, 10.0, -2.0});
    PULSE_CHECK(!badWorld.valid());
    badWorld = SimulationWorld{};
    badWorld.endX = std::numeric_limits<double>::infinity();
    PULSE_CHECK(!badWorld.valid());
    badWorld = SimulationWorld{};
    badWorld.orbs.push_back(OrbDef{0.0, 0.0, 10.0, static_cast<OrbKind>(99)});
    PULSE_CHECK(!badWorld.valid());
    badWorld = SimulationWorld{};
    PortalDef gravityPortal;
    gravityPortal.kind = PortalKind::Gravity;
    gravityPortal.gravityDir = 0;
    badWorld.portals.push_back(gravityPortal);
    PULSE_CHECK(!badWorld.valid());
}

PULSE_TEST(physics_determinism_and_snapshot_restore) {
    const SimulationWorld world = floorWorld(600.0);
    const PhysicsConfig config = configFor(GameMode::Cube);
    PhysicsState initial = startAt(0.0, 45.0);
    initial.grounded = true;
    const std::vector<bool> inputs = holdPattern(200, 24, 16);

    PhysicsSimulator a;
    PhysicsSimulator b;
    PULSE_CHECK(a.reset(initial, config, world).ok);
    PULSE_CHECK(b.reset(initial, config, world).ok);
    PULSE_CHECK(a.ready());
    const auto runA = a.run(inputs, 200);
    const auto runB = b.run(inputs, 200);
    PULSE_EQ(runA.size(), static_cast<std::size_t>(200));
    PULSE_EQ(runB.size(), static_cast<std::size_t>(200));
    for (std::size_t i = 0; i < runA.size(); ++i) {
        PULSE_CHECK(runA[i] == runB[i]);
        PULSE_CHECK(sampleFinite(runA[i]));
    }
    PULSE_CHECK(a.state() == b.state());
    const PhysicsState fullState = a.state();

    // Snapshot / restore mid-run reproduces the exact same suffix.
    PhysicsSimulator c;
    PULSE_CHECK(c.reset(initial, config, world).ok);
    std::vector<bool> prefix(inputs.begin(), inputs.begin() + 60);
    c.run(prefix, prefix.size());
    const PhysicsState snapshot = c.snapshot();
    std::vector<bool> suffix(inputs.begin() + 60, inputs.begin() + 140);
    c.run(suffix, suffix.size());
    const PhysicsState afterSuffix = c.state();
    PULSE_CHECK(c.restore(snapshot));
    PULSE_CHECK(c.state() == snapshot);
    c.run(suffix, suffix.size());
    PULSE_CHECK(c.state() == afterSuffix);
    PULSE_CHECK(!(c.state() == fullState));

    // Predict is side-effect free.
    const PhysicsState beforePredict = c.snapshot();
    const auto predicted = c.predict(suffix, suffix.size());
    PULSE_CHECK(c.state() == beforePredict);
    const auto predictedAgain = c.predict(suffix, suffix.size());
    PULSE_EQ(predicted.size(), predictedAgain.size());
    for (std::size_t i = 0; i < predicted.size(); ++i) PULSE_CHECK(predicted[i] == predictedAgain[i]);

    // Restore validation.
    PhysicsState badSnapshot = snapshot;
    badSnapshot.x = std::numeric_limits<double>::quiet_NaN();
    PULSE_CHECK(!c.restore(badSnapshot));
    PULSE_CHECK(c.state() == beforePredict);
    badSnapshot = snapshot;
    badSnapshot.gravityDir = 0;
    PULSE_CHECK(!c.restore(badSnapshot));
    PULSE_CHECK(c.state() == beforePredict);

    // predictAlternatives runs on copies and reports per-plan outcomes.
    const std::vector<std::vector<bool>> plans = {inputs, std::vector<bool>(200, false)};
    const auto outcomes = c.predictAlternatives(plans, 200);
    PULSE_EQ(outcomes.size(), static_cast<std::size_t>(2));
    PULSE_EQ(outcomes[0].planIndex, static_cast<std::size_t>(0));
    PULSE_EQ(outcomes[1].planIndex, static_cast<std::size_t>(1));
    PULSE_EQ(outcomes[0].ticksSimulated, static_cast<std::uint64_t>(200));
    PULSE_CHECK(c.state() == beforePredict);
    PULSE_CHECK(outcomes[0].maxX >= outcomes[0].finalX);
    PULSE_CHECK(outcomes[0].maxY >= outcomes[0].minY);
}

PULSE_TEST(physics_cube_landing_and_jumping) {
    const SimulationWorld world = floorWorld();
    const PhysicsConfig config = configFor(GameMode::Cube);

    // Falling onto the floor lands and stays landed.
    PhysicsSimulator sim;
    PULSE_CHECK(sim.reset(startAt(0.0, 100.0), config, world).ok);
    const auto fall = sim.run(180, false);
    PULSE_EQ(fall.size(), static_cast<std::size_t>(180));
    PULSE_CHECK(allSamplesFinite(fall));
    bool sawCollision = false;
    for (const auto& s : fall) sawCollision = sawCollision || s.collided;
    PULSE_CHECK(sawCollision);
    PULSE_CHECK(sim.state().grounded);
    PULSE_CHECK(!sim.state().dead);
    PULSE_CHECK(!sim.state().completed);
    PULSE_NEAR(sim.state().y, 30.0 + 15.0, 0.01);
    PULSE_CHECK(sim.state().x > 200.0);
    double minRestY = 1e9;
    double maxRestY = -1e9;
    for (std::size_t i = fall.size() - 30; i < fall.size(); ++i) {
        minRestY = std::min(minRestY, fall[i].y);
        maxRestY = std::max(maxRestY, fall[i].y);
    }
    PULSE_CHECK(maxRestY - minRestY < 0.001);

    // Tap jump reaches roughly two and a half blocks and lands once.
    PhysicsSimulator tapSim;
    PULSE_CHECK(tapSim.reset(startAt(0.0, 45.0), config, world).ok);
    tapSim.step(false); // settle onto the floor
    std::vector<bool> tap(200, false);
    tap[0] = true;
    const auto tapRun = tapSim.run(tap, tap.size());
    PULSE_CHECK(allSamplesFinite(tapRun));
    const double tapApex = maxSampleY(tapRun);
    PULSE_CHECK(tapApex > 45.0 + 60.0);
    PULSE_CHECK(tapApex < 45.0 + 90.0);
    PULSE_CHECK(tapSim.state().grounded);
    const int tapLandings = landingCount(tapRun);
    PULSE_EQ(tapLandings, 1);

    // Holding auto-jumps on every landing, producing more landings/jumps.
    PhysicsSimulator holdSim;
    PULSE_CHECK(holdSim.reset(startAt(0.0, 45.0), config, world).ok);
    holdSim.step(false);
    const auto holdRun = holdSim.run(240, true);
    PULSE_CHECK(allSamplesFinite(holdRun));
    PULSE_CHECK(maxSampleY(holdRun) > 45.0 + 60.0);
    const int holdLandings = landingCount(holdRun);
    PULSE_CHECK(holdLandings >= 2);
    PULSE_CHECK(holdLandings > tapLandings);

    // Jump / hold / release trajectory variants exist and are finite.
    PhysicsState grounded = startAt(0.0, 45.0);
    grounded.grounded = true;
    const auto curves = jumpHoldReleaseCurves(grounded, config, world, 260);
    PULSE_EQ(curves.size(), static_cast<std::size_t>(3));
    for (const auto& curve : curves) {
        PULSE_CHECK(!curve.label.empty());
        PULSE_EQ(curve.samples.size(), static_cast<std::size_t>(261));
        PULSE_EQ(curve.polyline.size(), curve.samples.size());
        PULSE_CHECK(allSamplesFinite(curve.samples));
        for (const auto& p : curve.polyline) PULSE_CHECK(std::isfinite(p.x) && std::isfinite(p.y));
    }
    PULSE_CHECK(curves[0].label != curves[2].label);
    const double releaseApex = maxSampleY(curves[0].samples);
    const double heldApex = maxSampleY(curves[2].samples);
    PULSE_CHECK(std::abs(releaseApex - heldApex) < 1.0); // same jump height, different landing behavior
    PULSE_CHECK(std::abs(curves[0].samples.back().y - curves[2].samples.back().y) > 5.0);
}

PULSE_TEST(physics_cube_gravity_flip) {
    SimulationWorld world;
    world.solids.push_back(CollisionBox{-200.0, 150.0, 2000.0, 30.0}); // ceiling, bottom at y=150
    PhysicsConfig config = configFor(GameMode::Cube);
    config.gravityDir = -1;
    PhysicsState initial = startAt(0.0, 135.0);
    initial.grounded = true;

    PhysicsSimulator sim;
    PULSE_CHECK(sim.reset(initial, config, world).ok);
    std::vector<bool> inputs(200, false);
    inputs[0] = true;
    const auto samples = sim.run(inputs, inputs.size());
    PULSE_CHECK(allSamplesFinite(samples));
    PULSE_CHECK(sim.state().gravityDir == -1);
    PULSE_CHECK(sim.state().grounded);
    PULSE_NEAR(sim.state().y, 150.0 - 15.0, 0.01);
    const double low = minSampleY(samples);
    PULSE_CHECK(low < 135.0 - 60.0);   // jumped downward, away from the ceiling
    PULSE_CHECK(low > 135.0 - 95.0);
    PULSE_CHECK(samples[0].vy < 0.0);  // first tick launches downward
    PULSE_CHECK(landingCount(samples) == 1);
}

PULSE_TEST(physics_ball_ship_ufo_wave) {
    // Ball flips gravity on press and travels between floor and ceiling.
    {
        const SimulationWorld world = floorAndCeilingWorld();
        PhysicsConfig config = configFor(GameMode::Ball);
        PhysicsSimulator sim;
        PULSE_CHECK(sim.reset(startAt(0.0, 45.0), config, world).ok);
        sim.step(false);
        std::vector<bool> inputs(240, false);
        inputs[0] = true;   // flip up to ceiling
        inputs[80] = true;  // release at 1..79, flip back at 80
        const auto samples = sim.run(inputs, inputs.size());
        PULSE_CHECK(allSamplesFinite(samples));
        PULSE_CHECK(samples[10].gravityDir == -1);
        PULSE_CHECK(samples[10].y > 45.0);
        PULSE_CHECK(samples[40].y > 45.0 + 30.0);
        PULSE_CHECK(samples[79].gravityDir == -1);
        PULSE_CHECK(std::abs(samples[79].y - (200.0 - 15.0)) < 0.01);
        PULSE_CHECK(sim.state().gravityDir == 1);
        PULSE_CHECK(sim.state().grounded);
        PULSE_NEAR(sim.state().y, 45.0, 0.01);
    }

    // Ship: holding climbs against gravity, releasing falls; momentum carries.
    {
        const SimulationWorld world;
        PhysicsConfig config = configFor(GameMode::Ship);
        PhysicsSimulator up;
        PhysicsSimulator down;
        PULSE_CHECK(up.reset(startAt(0.0, 100.0), config, world).ok);
        PULSE_CHECK(down.reset(startAt(0.0, 100.0), config, world).ok);
        const auto upSamples = up.run(120, true);
        const auto downSamples = down.run(120, false);
        PULSE_CHECK(allSamplesFinite(upSamples));
        PULSE_CHECK(allSamplesFinite(downSamples));
        PULSE_CHECK(up.state().y > 100.0 + 80.0);
        PULSE_CHECK(down.state().y < 100.0 - 80.0);

        PhysicsSimulator momentum;
        PULSE_CHECK(momentum.reset(startAt(0.0, 100.0), config, world).ok);
        std::vector<bool> inputs(60, false);
        for (std::size_t i = 0; i < 30; ++i) inputs[i] = true;
        const auto m = momentum.run(inputs, inputs.size());
        PULSE_CHECK(m[33].holding == false);
        PULSE_CHECK(m[33].vy > 0.0); // still rising right after release
        PULSE_CHECK(m[59].vy < m[33].vy);
    }

    // UFO: classic flaps only on press edges; platformer UFO auto-flaps while held.
    {
        const SimulationWorld world;
        PhysicsConfig classic = configFor(GameMode::Ufo);
        PhysicsConfig platformer = configFor(GameMode::PlatformerUfo);
        PhysicsSimulator c;
        PhysicsSimulator p;
        PULSE_CHECK(c.reset(startAt(0.0, 100.0), classic, world).ok);
        PULSE_CHECK(p.reset(startAt(0.0, 100.0), platformer, world).ok);
        const auto cSamples = c.run(80, true);
        const auto pSamples = p.run(80, true);
        PULSE_CHECK(allSamplesFinite(cSamples));
        PULSE_CHECK(allSamplesFinite(pSamples));
        PULSE_CHECK(cSamples[0].vy > 500.0);
        PULSE_CHECK(cSamples[40].vy > 0.0); // still rising on the initial flap
        PULSE_CHECK(cSamples[70].vy < 0.0); // only one flap, now falling
        PULSE_CHECK(pSamples[70].vy > 0.0); // re-flapped while held
        PULSE_CHECK(pSamples.back().y > cSamples.back().y + 20.0);
        PULSE_CHECK(c.state().x > p.state().x);
    }

    // Wave: diagonal 45 degree movement, hold climbs, release dives, solid = death.
    {
        const SimulationWorld world;
        PhysicsConfig config = configFor(GameMode::Wave);
        PhysicsSimulator hold;
        PhysicsSimulator release;
        PULSE_CHECK(hold.reset(startAt(0.0, 100.0), config, world).ok);
        PULSE_CHECK(release.reset(startAt(0.0, 100.0), config, world).ok);
        const auto h = hold.run(60, true);
        const auto r = release.run(60, false);
        PULSE_CHECK(allSamplesFinite(h));
        PULSE_CHECK(allSamplesFinite(r));
        PULSE_NEAR(h.back().y - 100.0, 60.0 * kSimTickSeconds * kSimDefaultBaseSpeed, 0.01);
        PULSE_NEAR(100.0 - r.back().y, 60.0 * kSimTickSeconds * kSimDefaultBaseSpeed, 0.01);
        PULSE_CHECK(h.back().vy > 0.0 && r.back().vy < 0.0);
        PULSE_NEAR(std::abs(h.back().vy / h.back().vx), 1.0, 1e-9);

        const SimulationWorld floor = floorWorld();
        PhysicsSimulator crash;
        PULSE_CHECK(crash.reset(startAt(0.0, 46.0), config, floor).ok);
        const auto c = crash.run(20, false);
        PULSE_CHECK(crash.state().dead);
        PULSE_CHECK(crash.state().deathCause == DeathCause::Collision);
        const double deadX = crash.state().x;
        crash.step(false);
        PULSE_NEAR(crash.state().x, deadX, 1e-12);
        PULSE_CHECK(!c.empty());
    }
}

PULSE_TEST(physics_robot_spider_swing) {
    // Robot: holding the jump boosts higher than a tap.
    {
        const SimulationWorld world = floorWorld();
        const PhysicsConfig config = configFor(GameMode::Robot);
        PhysicsSimulator tap;
        PhysicsSimulator hold;
        PULSE_CHECK(tap.reset(startAt(0.0, 45.0), config, world).ok);
        PULSE_CHECK(hold.reset(startAt(0.0, 45.0), config, world).ok);
        tap.step(false);
        hold.step(false);
        std::vector<bool> tapInputs(150, false);
        tapInputs[0] = true;
        const auto tapRun = tap.run(tapInputs, tapInputs.size());
        const auto holdRun = hold.run(100, true);
        PULSE_CHECK(allSamplesFinite(tapRun));
        PULSE_CHECK(allSamplesFinite(holdRun));
        const double tapApex = maxSampleY(tapRun);
        const double holdApex = maxSampleY(holdRun);
        PULSE_CHECK(tapApex > 45.0 + 25.0);
        PULSE_CHECK(holdApex > tapApex + 40.0);
        PULSE_CHECK(tap.state().grounded);
        PULSE_CHECK(maxSampleY(holdRun) > 45.0 + 100.0);
        PULSE_CHECK(tapRun[0].jumping);
    }

    // Spider (classic): press flips gravity and snaps to the opposite surface.
    {
        const SimulationWorld world = floorAndCeilingWorld();
        const PhysicsConfig config = configFor(GameMode::Spider);
        PhysicsSimulator sim;
        PULSE_CHECK(sim.reset(startAt(0.0, 45.0), config, world).ok);
        sim.step(false);
        std::vector<bool> inputs(40, false);
        inputs[0] = true;
        inputs[20] = true;
        const auto samples = sim.run(inputs, inputs.size());
        PULSE_CHECK(allSamplesFinite(samples));
        PULSE_CHECK(samples[0].gravityDir == -1);
        PULSE_CHECK(samples[0].grounded);
        PULSE_NEAR(samples[0].y, 200.0 - 15.0, 0.01);
        PULSE_CHECK(samples[19].gravityDir == -1);
        PULSE_NEAR(samples[19].y, 200.0 - 15.0, 0.01);
        PULSE_CHECK(samples[20].gravityDir == 1);
        PULSE_CHECK(samples[20].grounded);
        PULSE_NEAR(samples[20].y, 30.0 + 15.0, 0.01);
        PULSE_CHECK(sim.state().gravityDir == 1);
    }

    // Platformer spider: snaps along current gravity without flipping it.
    {
        const SimulationWorld world = floorAndCeilingWorld();
        const PhysicsConfig config = configFor(GameMode::PlatformerSpider);
        PhysicsSimulator sim;
        PULSE_CHECK(sim.reset(startAt(0.0, 100.0), config, world).ok);
        std::vector<bool> inputs(10, false);
        inputs[0] = true;
        const auto samples = sim.run(inputs, inputs.size());
        PULSE_CHECK(allSamplesFinite(samples));
        PULSE_NEAR(samples[0].y, 30.0 + 15.0, 0.01);
        PULSE_CHECK(samples[0].grounded);
        PULSE_CHECK(samples[0].gravityDir == 1);
        PULSE_CHECK(sim.state().grounded);
        PULSE_CHECK(sim.state().gravityDir == 1);
        PULSE_NEAR(sim.state().y, 45.0, 0.01);
    }

    // Swing (classic): hold flips gravity up, release flips it down.
    {
        const SimulationWorld world;
        const PhysicsConfig config = configFor(GameMode::Swing);
        PhysicsSimulator hold;
        PhysicsSimulator mixed;
        PULSE_CHECK(hold.reset(startAt(0.0, 100.0), config, world).ok);
        PULSE_CHECK(mixed.reset(startAt(0.0, 100.0), config, world).ok);
        const auto h = hold.run(120, true);
        std::vector<bool> inputs(90, false);
        for (std::size_t i = 0; i < 30; ++i) inputs[i] = true;
        const auto m = mixed.run(inputs, inputs.size());
        PULSE_CHECK(allSamplesFinite(h));
        PULSE_CHECK(allSamplesFinite(m));
        PULSE_CHECK(h.back().y > 100.0 + 100.0);
        PULSE_CHECK(h.back().gravityDir == -1);
        PULSE_CHECK(m[29].gravityDir == -1);
        PULSE_CHECK(m[30].gravityDir == 1);
        PULSE_CHECK(m[30].holding == false);
        PULSE_CHECK(mixed.state().gravityDir == 1);
        PULSE_CHECK(mixed.state().y < hold.state().y);
    }

    // Swing (platformer): press toggles gravity, release does not undo it.
    {
        const SimulationWorld world;
        const PhysicsConfig config = configFor(GameMode::PlatformerSwing);
        PhysicsSimulator platformer;
        PhysicsSimulator classic;
        PULSE_CHECK(platformer.reset(startAt(0.0, 100.0), config, world).ok);
        PULSE_CHECK(classic.reset(startAt(0.0, 100.0), configFor(GameMode::Swing), world).ok);
        std::vector<bool> inputs(90, false);
        for (std::size_t i = 0; i < 30; ++i) inputs[i] = true;
        const auto p = platformer.run(inputs, inputs.size());
        const auto c = classic.run(inputs, inputs.size());
        PULSE_CHECK(p[30].holding == false);
        PULSE_CHECK(p[30].gravityDir == -1);
        PULSE_CHECK(c[30].gravityDir == 1);
        PULSE_CHECK(platformer.state().gravityDir == -1);
        PULSE_CHECK(platformer.state().y > classic.state().y + 20.0);
    }
}

PULSE_TEST(physics_modes_progress_and_are_distinct) {
    const SimulationWorld emptyWorld;
    const SimulationWorld floor = floorWorld();
    const std::size_t modeCount = static_cast<std::size_t>(GameMode::Count);
    PULSE_EQ(modeCount, static_cast<std::size_t>(14));
    const std::vector<bool> inputs = holdPattern(240, 24, 16);

    // Fingerprint each mode in two scenarios: open air (shows gravity/momentum
    // /flip behavior) and above a floor (shows jumping/landing/snap behavior).
    const auto features = [&](GameMode mode, const SimulationWorld& world) {
        PhysicsConfig config = configFor(mode);
        PhysicsSimulator sim;
        PULSE_CHECK(sim.reset(startAt(0.0, 100.0), config, world).ok);
        const auto samples = sim.run(inputs, inputs.size());
        PULSE_CHECK(allSamplesFinite(samples));
        PULSE_EQ(samples.size(), inputs.size());
        const double expectedStep = kSimDefaultBaseSpeed * kSimTickSeconds *
                                    (isPlatformer(mode) ? config.platformerSpeedScale : 1.0);
        PULSE_NEAR(samples[0].x, expectedStep, 1e-9);
        PULSE_NEAR(samples[0].vx, expectedStep / kSimTickSeconds, 1e-6);
        for (std::size_t i = 1; i < samples.size(); ++i) {
            PULSE_CHECK(samples[i].x > samples[i - 1].x); // forward progress every tick
        }
        PULSE_CHECK(sim.state().x > 100.0);
        PULSE_CHECK(!sim.state().dead);
        PULSE_CHECK(!sim.state().completed);
        PULSE_CHECK(std::isfinite(sim.state().rotation));
        std::vector<double> f;
        f.push_back(sim.state().x);
        f.push_back(sim.state().y);
        f.push_back(sim.state().rotation);
        f.push_back(static_cast<double>(sim.state().gravityDir));
        f.push_back(sim.state().grounded ? 1.0 : 0.0);
        f.push_back(maxSampleY(samples));
        f.push_back(minSampleY(samples));
        f.push_back(sim.state().vy);
        return f;
    };

    std::vector<std::vector<double>> signatures;
    signatures.reserve(modeCount);
    for (std::size_t i = 0; i < modeCount; ++i) {
        const GameMode mode = static_cast<GameMode>(i);
        PULSE_CHECK(isValidGameMode(mode));
        std::vector<double> signature = features(mode, emptyWorld);
        const std::vector<double> groundedSignature = features(mode, floor);
        signature.insert(signature.end(), groundedSignature.begin(), groundedSignature.end());
        signatures.push_back(std::move(signature));
    }

    // Every mode pair must produce a measurably different behavior fingerprint.
    for (std::size_t i = 0; i < signatures.size(); ++i) {
        for (std::size_t j = i + 1; j < signatures.size(); ++j) {
            PULSE_EQ(signatures[i].size(), signatures[j].size());
            bool same = true;
            for (std::size_t k = 0; k < signatures[i].size(); ++k) {
                if (std::abs(signatures[i][k] - signatures[j][k]) > 1e-9) { same = false; break; }
            }
            PULSE_CHECK(!same);
        }
    }

    // Platformer cube must not auto-jump while held; classic cube does.
    // Platformer robot (variable jump) must clear more height than platformer cube.
    PhysicsSimulator classicCube;
    PhysicsSimulator platformerCube;
    PhysicsSimulator platformerRobot;
    PULSE_CHECK(classicCube.reset(startAt(0.0, 45.0), configFor(GameMode::Cube), floor).ok);
    PULSE_CHECK(platformerCube.reset(startAt(0.0, 45.0), configFor(GameMode::PlatformerCube), floor).ok);
    PULSE_CHECK(platformerRobot.reset(startAt(0.0, 45.0), configFor(GameMode::PlatformerRobot), floor).ok);
    classicCube.step(false);
    platformerCube.step(false);
    platformerRobot.step(false);
    const auto classicRun = classicCube.run(240, true);
    const auto platformerRun = platformerCube.run(240, true);
    const auto robotRun = platformerRobot.run(240, true);
    PULSE_CHECK(allSamplesFinite(classicRun) && allSamplesFinite(platformerRun) && allSamplesFinite(robotRun));
    PULSE_CHECK(landingCount(classicRun) >= 2);
    PULSE_EQ(landingCount(platformerRun), 1); // one press-edge jump, then stays grounded while held
    // Platformer gravity is scaled to 0.9, so its single jump apex is higher.
    PULSE_CHECK(maxSampleY(platformerRun) > maxSampleY(classicRun) + 5.0);
    PULSE_CHECK(maxSampleY(robotRun) > maxSampleY(platformerRun) + 40.0);
    PULSE_EQ(landingCount(robotRun), 1); // no auto-jump on platformer robot while held
}

PULSE_TEST(physics_hazards_and_completion) {
    // Spike box kills on contact; terminal state freezes motion but ticks advance.
    {
        SimulationWorld world = floorWorld();
        world.hazards.push_back(Hazard::spike(60.0, 30.0, 20.0, 24.0));
        PhysicsSimulator sim;
        PULSE_CHECK(sim.reset(startAt(0.0, 45.0), configFor(GameMode::Cube), world).ok);
        sim.step(false);
        const auto samples = sim.run(120, false);
        PULSE_CHECK(allSamplesFinite(samples));
        PULSE_CHECK(sim.state().dead);
        PULSE_CHECK(sim.state().deathCause == DeathCause::Hazard);
        PULSE_CHECK(!sim.state().completed);
        const PhysicsState deadState = sim.state();
        PULSE_CHECK(deadState.x >= 60.0 - 20.0);
        sim.step(true);
        PULSE_CHECK(sim.state().dead);
        PULSE_NEAR(sim.state().x, deadState.x, 1e-12);
        PULSE_NEAR(sim.state().y, deadState.y, 1e-12);
        PULSE_EQ(sim.state().tick, deadState.tick + 1);
    }

    // Circular saw hazard kills via radius approximation.
    {
        SimulationWorld world = floorWorld();
        world.hazards.push_back(Hazard::saw(80.0, 45.0, 18.0));
        PhysicsSimulator sim;
        PULSE_CHECK(sim.reset(startAt(0.0, 45.0), configFor(GameMode::Cube), world).ok);
        sim.step(false);
        sim.run(120, false);
        PULSE_CHECK(sim.state().dead);
        PULSE_CHECK(sim.state().deathCause == DeathCause::Hazard);
    }

    // Completion at endX freezes motion and keeps completed=true.
    {
        SimulationWorld world = floorWorld(100.0);
        PhysicsSimulator sim;
        PULSE_CHECK(sim.reset(startAt(0.0, 45.0), configFor(GameMode::Cube), world).ok);
        sim.step(false);
        const auto samples = sim.run(120, false);
        PULSE_CHECK(allSamplesFinite(samples));
        PULSE_CHECK(sim.state().completed);
        PULSE_CHECK(!sim.state().dead);
        PULSE_CHECK(sim.state().x >= 100.0);
        const PhysicsState doneState = sim.state();
        sim.step(false);
        PULSE_NEAR(sim.state().x, doneState.x, 1e-12);
        PULSE_EQ(sim.state().tick, doneState.tick + 1);
        PULSE_CHECK(sim.state().completed);
    }

    // Completion is disabled when endX <= 0.
    {
        SimulationWorld world = floorWorld(0.0);
        PhysicsSimulator sim;
        PULSE_CHECK(sim.reset(startAt(0.0, 45.0), configFor(GameMode::Cube), world).ok);
        sim.run(300, false);
        PULSE_CHECK(!sim.state().completed);
        PULSE_CHECK(sim.state().x > 0.0);
    }
}

PULSE_TEST(physics_orbs_pads_and_portals) {
    // Yellow orb triggers once per press while overlapping and boosts upward.
    {
        SimulationWorld world;
        world.orbs.push_back(OrbDef{60.0, 120.0, 30.0, OrbKind::Yellow});
        PhysicsConfig config = configFor(GameMode::Ship);
        PhysicsSimulator sim;
        PULSE_CHECK(sim.reset(startAt(0.0, 100.0), config, world).ok);
        const auto samples = sim.run(30, true);
        PULSE_CHECK(allSamplesFinite(samples));
        PULSE_EQ(sim.state().orbsTriggered, 1);
        PULSE_NEAR(sim.state().lastOrbX, 60.0, 1e-12);
        PULSE_NEAR(sim.state().lastOrbY, 120.0, 1e-12);
        PULSE_EQ(sim.state().lastOrbKind, static_cast<int>(OrbKind::Yellow));
        double peakVy = 0.0;
        for (const auto& s : samples) peakVy = std::max(peakVy, s.vy);
        PULSE_CHECK(peakVy > 650.0);

        // Release and press again while still inside the orb re-triggers it.
        sim.run(1, false);
        sim.run(1, true);
        PULSE_EQ(sim.state().orbsTriggered, 2);
    }

    // Yellow pad triggers on overlap once per contact (latched until leaving).
    {
        SimulationWorld world;
        world.pads.push_back(PadDef{0.0, 80.0, 30.0, 40.0, PadKind::Yellow});
        PhysicsSimulator sim;
        PULSE_CHECK(sim.reset(startAt(0.0, 100.0), configFor(GameMode::Cube), world).ok);
        const auto samples = sim.run(3, false);
        PULSE_CHECK(allSamplesFinite(samples));
        PULSE_EQ(sim.state().padsTriggered, 1);
        PULSE_NEAR(sim.state().lastPadX, 15.0, 1e-12);
        PULSE_NEAR(sim.state().lastPadY, 100.0, 1e-12);
        PULSE_EQ(sim.state().lastPadKind, static_cast<int>(PadKind::Yellow));
        PULSE_CHECK(samples[2].vy > 700.0);
    }

    // Portals: gravity, speed, mini and mode fire once per entry.
    {
        SimulationWorld world = floorWorld();
        PortalDef gravityPortal;
        gravityPortal.kind = PortalKind::Gravity;
        gravityPortal.x = 20.0; gravityPortal.y = 0.0; gravityPortal.w = 10.0; gravityPortal.h = 400.0;
        gravityPortal.gravityDir = -1;
        PortalDef speedPortal;
        speedPortal.kind = PortalKind::Speed;
        speedPortal.x = 60.0; speedPortal.y = 0.0; speedPortal.w = 10.0; speedPortal.h = 400.0;
        speedPortal.speedMultiplier = 2.0;
        PortalDef miniPortal;
        miniPortal.kind = PortalKind::Mini;
        miniPortal.x = 110.0; miniPortal.y = 0.0; miniPortal.w = 10.0; miniPortal.h = 400.0;
        miniPortal.mini = true;
        PortalDef modePortal;
        modePortal.kind = PortalKind::Mode;
        modePortal.x = 170.0; modePortal.y = 0.0; modePortal.w = 10.0; modePortal.h = 400.0;
        modePortal.targetMode = GameMode::Ship;
        world.portals = {gravityPortal, speedPortal, miniPortal, modePortal};

        PhysicsSimulator sim;
        PULSE_CHECK(sim.reset(startAt(0.0, 45.0), configFor(GameMode::Cube), world).ok);
        sim.step(false);
        sim.run(400, false);
        const PhysicsState& st = sim.state();
        PULSE_EQ(st.portalsEntered, 4);
        PULSE_EQ(st.lastPortalIndex, -1); // latch cleared once clear of the last portal
        PULSE_EQ(st.lastPortalKind, static_cast<int>(PortalKind::Mode));
        PULSE_CHECK(st.gravityDir == -1);
        PULSE_NEAR(st.speedMultiplier, 2.0, 1e-12);
        PULSE_CHECK(st.mini);
        PULSE_NEAR(st.sizeMultiplier, kSimMiniScale, 1e-12);
        PULSE_CHECK(st.mode == GameMode::Ship);
        PULSE_CHECK(st.deathCause == DeathCause::None);
        PULSE_CHECK(st.x > 170.0);
    }
}

PULSE_TEST(physics_snapshot_ring_bounded_and_restore) {
    PhysicsSnapshotRing ring(5);
    PULSE_EQ(ring.capacity(), static_cast<std::size_t>(5));
    PULSE_EQ(ring.requestedCapacity(), static_cast<std::size_t>(5));
    PULSE_EQ(ring.size(), static_cast<std::size_t>(0));
    PULSE_CHECK(!ring.latest().has_value());
    PULSE_CHECK(!ring.stepBack().has_value());
    PULSE_CHECK(!ring.stepForward().has_value());

    for (std::uint64_t i = 0; i < 8; ++i) {
        PhysicsState s;
        s.tick = i;
        s.x = static_cast<double>(i) * 10.0;
        PULSE_CHECK(ring.push(s));
        PULSE_CHECK(ring.size() <= ring.capacity());
    }
    PULSE_EQ(ring.size(), static_cast<std::size_t>(5));
    PULSE_EQ(ring.latest()->tick, static_cast<std::uint64_t>(7));
    PULSE_EQ(ring.current()->tick, static_cast<std::uint64_t>(7));
    PULSE_EQ(ring.at(0)->tick, static_cast<std::uint64_t>(3));
    PULSE_EQ(ring.at(4)->tick, static_cast<std::uint64_t>(7));
    PULSE_CHECK(!ring.at(5).has_value());
    PULSE_CHECK(!ring.at(999).has_value());
    PULSE_CHECK(ring.memoryBytes() <= ring.memoryLimitBytes());
    PULSE_EQ(ring.memoryBytes(), ring.size() * PhysicsSnapshotRing::bytesPerSnapshot());

    PULSE_CHECK(!ring.canStepForward());
    PULSE_EQ(ring.stepBack()->tick, static_cast<std::uint64_t>(6));
    PULSE_EQ(ring.stepBack()->tick, static_cast<std::uint64_t>(5));
    PULSE_EQ(ring.current()->tick, static_cast<std::uint64_t>(5));
    PULSE_CHECK(ring.canStepForward());
    PULSE_EQ(ring.stepForward()->tick, static_cast<std::uint64_t>(6));
    PULSE_EQ(ring.restoreLatest()->tick, static_cast<std::uint64_t>(7));
    PULSE_EQ(ring.current()->tick, static_cast<std::uint64_t>(7));
    PULSE_CHECK(!ring.stepForward().has_value());

    PULSE_EQ(ring.stepBack()->tick, static_cast<std::uint64_t>(6));
    PULSE_EQ(ring.stepBack()->tick, static_cast<std::uint64_t>(5));
    PULSE_EQ(ring.stepBack()->tick, static_cast<std::uint64_t>(4));
    PULSE_EQ(ring.stepBack()->tick, static_cast<std::uint64_t>(3));
    PULSE_CHECK(!ring.canStepBack());
    PULSE_CHECK(!ring.stepBack().has_value());
    PULSE_EQ(ring.stepForward()->tick, static_cast<std::uint64_t>(4));
    PULSE_EQ(ring.stepForward()->tick, static_cast<std::uint64_t>(5));
    PULSE_EQ(ring.stepForward()->tick, static_cast<std::uint64_t>(6));
    PULSE_EQ(ring.stepForward()->tick, static_cast<std::uint64_t>(7));

    // Pushing while stepped back drops redo states.
    PULSE_EQ(ring.stepBack()->tick, static_cast<std::uint64_t>(6));
    PhysicsState redo;
    redo.tick = 99;
    redo.x = 990.0;
    PULSE_CHECK(ring.push(redo));
    PULSE_EQ(ring.size(), static_cast<std::size_t>(5));
    PULSE_EQ(ring.latest()->tick, static_cast<std::uint64_t>(99));
    PULSE_CHECK(!ring.canStepForward());
    PULSE_EQ(ring.stepBack()->tick, static_cast<std::uint64_t>(6));
    PULSE_CHECK(!ring.canStepForward() == false);
    PULSE_EQ(ring.stepForward()->tick, static_cast<std::uint64_t>(99));

    ring.clear();
    PULSE_EQ(ring.size(), static_cast<std::size_t>(0));
    PULSE_CHECK(!ring.latest().has_value());
    PULSE_CHECK(!ring.current().has_value());

    // Memory limit bounds effective capacity.
    const std::size_t per = PhysicsSnapshotRing::bytesPerSnapshot();
    PhysicsSnapshotRing limited(100, 3 * per);
    PULSE_EQ(limited.capacity(), static_cast<std::size_t>(3));
    PULSE_EQ(limited.requestedCapacity(), static_cast<std::size_t>(100));
    for (std::uint64_t i = 0; i < 6; ++i) {
        PhysicsState s;
        s.tick = i;
        PULSE_CHECK(limited.push(s));
    }
    PULSE_EQ(limited.size(), static_cast<std::size_t>(3));
    PULSE_CHECK(limited.memoryBytes() <= limited.memoryLimitBytes());
    PULSE_EQ(limited.at(0)->tick, static_cast<std::uint64_t>(3));
    PULSE_EQ(limited.latest()->tick, static_cast<std::uint64_t>(5));

    // Memory limit smaller than one snapshot -> zero effective capacity.
    PhysicsSnapshotRing tooSmall(10, per - 1);
    PULSE_EQ(tooSmall.capacity(), static_cast<std::size_t>(0));
    PULSE_CHECK(!tooSmall.push(PhysicsState{}));
    PULSE_EQ(tooSmall.size(), static_cast<std::size_t>(0));
    PULSE_CHECK(!tooSmall.latest().has_value());
    PhysicsSnapshotRing zeroCap(0);
    PULSE_EQ(zeroCap.capacity(), static_cast<std::size_t>(0));
    PULSE_CHECK(!zeroCap.push(PhysicsState{}));
}

PULSE_TEST(physics_invalid_arguments_handled) {
    // Uninitialised simulator is inert.
    PhysicsSimulator fresh;
    PULSE_CHECK(!fresh.ready());
    PULSE_EQ(fresh.step(true).tick, static_cast<std::uint64_t>(0));
    PULSE_CHECK(fresh.run(10, true).empty());
    PULSE_CHECK(fresh.predict(std::vector<bool>(5, true), 5).empty());
    PULSE_CHECK(fresh.predictAlternatives({{true, false}}, 5).empty());
    PULSE_CHECK(!fresh.restore(PhysicsState{}));

    const PhysicsConfig goodConfig = configFor(GameMode::Cube);
    const SimulationWorld goodWorld = floorWorld();
    PhysicsSimulator sim;

    auto expectRejected = [&](const PhysicsState& initial, const PhysicsConfig& config,
                              const SimulationWorld& world) {
        const OperationResult result = sim.reset(initial, config, world);
        PULSE_CHECK(!result.ok);
        PULSE_CHECK(!result.message.empty());
        PULSE_CHECK(!sim.ready());
    };

    {
        PhysicsConfig bad = goodConfig;
        bad.mode = static_cast<GameMode>(250);
        expectRejected(startAt(0.0, 100.0), bad, goodWorld);
    }
    {
        PhysicsConfig bad = goodConfig;
        bad.speedMultiplier = -0.5;
        expectRejected(startAt(0.0, 100.0), bad, goodWorld);
    }
    {
        PhysicsConfig bad = goodConfig;
        bad.sizeMultiplier = std::numeric_limits<double>::quiet_NaN();
        expectRejected(startAt(0.0, 100.0), bad, goodWorld);
    }
    {
        PhysicsConfig bad = goodConfig;
        bad.gravityDir = 0;
        expectRejected(startAt(0.0, 100.0), bad, goodWorld);
    }
    {
        PhysicsConfig bad = goodConfig;
        bad.robotMaxHoldTicks = -1;
        expectRejected(startAt(0.0, 100.0), bad, goodWorld);
    }
    {
        PhysicsConfig bad = goodConfig;
        bad.waveSlope = std::numeric_limits<double>::infinity();
        expectRejected(startAt(0.0, 100.0), bad, goodWorld);
    }
    {
        SimulationWorld bad;
        bad.solids.push_back(CollisionBox{0.0, 0.0, -1.0, 10.0});
        expectRejected(startAt(0.0, 100.0), goodConfig, bad);
    }
    {
        SimulationWorld bad;
        bad.hazards.push_back(Hazard{0.0, 0.0, 10.0, 10.0, std::numeric_limits<double>::quiet_NaN()});
        expectRejected(startAt(0.0, 100.0), goodConfig, bad);
    }
    {
        SimulationWorld bad;
        bad.endX = std::numeric_limits<double>::quiet_NaN();
        expectRejected(startAt(0.0, 100.0), goodConfig, bad);
    }
    expectRejected(startAt(std::numeric_limits<double>::quiet_NaN(), 100.0), goodConfig, goodWorld);
    expectRejected(startAt(0.0, std::numeric_limits<double>::infinity()), goodConfig, goodWorld);

    // Failed resets leave an already-valid simulator untouched.
    PULSE_CHECK(sim.reset(startAt(0.0, 45.0), goodConfig, goodWorld).ok);
    sim.step(false);
    const PhysicsState saved = sim.state();
    PhysicsConfig badConfig = goodConfig;
    badConfig.speedMultiplier = 0.0;
    PULSE_CHECK(!sim.reset(startAt(0.0, 0.0), badConfig, goodWorld));
    PULSE_CHECK(sim.ready());
    PULSE_CHECK(sim.state() == saved);
    PULSE_CHECK(sim.config().speedMultiplier == saved.speedMultiplier || sim.config().speedMultiplier == goodConfig.speedMultiplier);
}

PULSE_TEST(physics_trajectory_and_graph_utilities) {
    const SimulationWorld emptyWorld;
    const PhysicsState waveStart = startAt(0.0, 100.0);

    // wavePathCurve forces wave mode and alternates vertical direction by segment.
    const TrajectoryCurve wave = wavePathCurve(waveStart, configFor(GameMode::Cube), emptyWorld, 120, 24);
    PULSE_EQ(wave.label, std::string("wave_path"));
    PULSE_EQ(wave.samples.size(), static_cast<std::size_t>(121));
    PULSE_EQ(wave.polyline.size(), wave.samples.size());
    PULSE_CHECK(allSamplesFinite(wave.samples));
    for (const auto& p : wave.polyline) PULSE_CHECK(std::isfinite(p.x) && std::isfinite(p.y));
    PULSE_CHECK(wave.samples[12].vy > 0.0);
    PULSE_CHECK(wave.samples[36].vy < 0.0);
    PULSE_CHECK(wave.samples[60].vy > 0.0);
    PULSE_CHECK(wave.samples.back().x > 100.0);

    // shipMomentumCurve: still rising shortly after hold ends, then falling.
    const TrajectoryCurve ship = shipMomentumCurve(startAt(0.0, 100.0), configFor(GameMode::Cube), emptyWorld, 180, 30, 30);
    PULSE_EQ(ship.label, std::string("ship_momentum"));
    PULSE_EQ(ship.samples.size(), static_cast<std::size_t>(181));
    PULSE_CHECK(allSamplesFinite(ship.samples));
    PULSE_CHECK(ship.samples[33].holding == false);
    PULSE_CHECK(ship.samples[33].vy > 0.0);
    PULSE_CHECK(ship.samples[60].vy < ship.samples[33].vy);
    PULSE_CHECK(ship.samples[10].mode == GameMode::Ship);

    // orbPathCurve: holding through the orb produces a post-orb velocity spike.
    SimulationWorld orbWorld;
    orbWorld.orbs.push_back(OrbDef{60.0, 120.0, 30.0, OrbKind::Yellow});
    const TrajectoryCurve orb = orbPathCurve(startAt(0.0, 100.0), configFor(GameMode::Ship), orbWorld, 120, 0);
    PULSE_EQ(orb.label, std::string("orb_path"));
    PULSE_EQ(orb.samples.size(), static_cast<std::size_t>(121));
    PULSE_CHECK(allSamplesFinite(orb.samples));
    PULSE_CHECK(maxSampleY(orb.samples) > 100.0 + 60.0);
    double orbPeakVy = 0.0;
    for (const auto& s : orb.samples) orbPeakVy = std::max(orbPeakVy, s.vy);
    PULSE_CHECK(orbPeakVy > 650.0);

    // Generic trajectoryCurve: invalid config yields an empty curve.
    PhysicsConfig bad = configFor(GameMode::Cube);
    bad.gravityDir = 0;
    PULSE_CHECK(trajectoryCurve("bad", startAt(0.0, 0.0), bad, emptyWorld, {}, 10).empty());
    const TrajectoryCurve generic = trajectoryCurve("generic", startAt(0.0, 100.0), configFor(GameMode::Cube), emptyWorld,
                                                    std::vector<bool>(30, false), 30);
    PULSE_EQ(generic.samples.size(), static_cast<std::size_t>(31));
    PULSE_CHECK(allSamplesFinite(generic.samples));

    // Graph sampling.
    const auto traj = wave.samples;
    const GraphSeries vx = VelocityGraph::sampleX(traj);
    const GraphSeries vy = VelocityGraph::sampleY(traj);
    const GraphSeries speed = VelocityGraph::sampleSpeed(traj);
    const GraphSeries px = PositionGraph::sampleX(traj);
    const GraphSeries py = PositionGraph::sampleY(traj);
    const GraphSeries dist = PositionGraph::sampleDistance(traj);
    PULSE_EQ(vx.size(), traj.size());
    PULSE_EQ(vy.size(), traj.size());
    PULSE_EQ(speed.size(), traj.size());
    PULSE_EQ(px.size(), traj.size());
    PULSE_EQ(py.size(), traj.size());
    PULSE_EQ(dist.size(), traj.size());
    PULSE_CHECK(vx.label == "velocity_x" && speed.unit == "units/s" && dist.unit == "units");
    for (std::size_t i = 0; i < traj.size(); ++i) {
        PULSE_CHECK(std::isfinite(vx.values[i]) && std::isfinite(vy.values[i]) && std::isfinite(speed.values[i]));
        PULSE_CHECK(std::isfinite(px.values[i]) && std::isfinite(py.values[i]) && std::isfinite(dist.values[i]));
        PULSE_CHECK(std::isfinite(vx.timeMs[i]));
    }
    PULSE_NEAR(vx.values[12], traj[12].vx, 1e-12);
    PULSE_NEAR(py.values[12], traj[12].y, 1e-12);
    PULSE_NEAR(speed.values[12], std::hypot(traj[12].vx, traj[12].vy), 1e-9);
    PULSE_CHECK(dist.values.back() > 0.0);
    PULSE_CHECK(dist.values.back() >= dist.values.front());

    const auto allV = VelocityGraph::sampleAll(traj);
    const auto allP = PositionGraph::sampleAll(traj);
    PULSE_EQ(allV.size(), static_cast<std::size_t>(3));
    PULSE_EQ(allP.size(), static_cast<std::size_t>(3));

    // Stride and maxPoints caps.
    const GraphSeries strided = VelocityGraph::sampleX(traj, 10, 4096);
    PULSE_CHECK(strided.size() < traj.size());
    PULSE_CHECK(strided.size() <= 14);
    const GraphSeries zeroStride = VelocityGraph::sampleX(traj, 0, 4096);
    PULSE_EQ(zeroStride.size(), traj.size());
    const GraphSeries capped = PositionGraph::sampleX(traj, 1, 5);
    PULSE_CHECK(capped.size() <= 5);
    PULSE_EQ(capped.values.front(), traj.front().x);
    PULSE_EQ(capped.values.back(), traj.back().x);
    PULSE_CHECK(VelocityGraph::sampleX(traj, 1, 0).size() == 0);
    PULSE_CHECK(VelocityGraph::sampleX({}).size() == 0);
    PULSE_CHECK(PositionGraph::sampleDistance({}).size() == 0);
}

PULSE_TEST(frame_analyzer_exact_window) {
    const FrameAnalyzer analyzer;
    const FrameAnalyzer::Evaluator evaluator = [](std::uint32_t tick) {
        return tick >= 98 && tick <= 102;
    };
    const TimingWindowResult r = analyzer.analyzeWindow(100, 10, evaluator, "cube jump over spike");

    PULSE_EQ(r.earliestTick, static_cast<std::uint32_t>(98));
    PULSE_EQ(r.latestTick, static_cast<std::uint32_t>(102));
    PULSE_EQ(r.windowTicks, 5);
    PULSE_NEAR(r.windowMs, ticksToMs(5), 1e-12);
    PULSE_NEAR(r.windowMs, 20.833333333333332, 1e-9);
    PULSE_EQ(r.samplesTested, static_cast<std::size_t>(7));
    PULSE_EQ(r.conditions, std::string("cube jump over spike"));
    PULSE_CHECK(r.contiguousWindow);
    PULSE_CHECK(!r.exhaustive);
    PULSE_CHECK(r.centerValid);
    PULSE_CHECK(r.valid());
    PULSE_CHECK(r.leftValidTicks == 2 && r.rightValidTicks == 2);
    PULSE_CHECK(r.leftBoundedByFailure && r.rightBoundedByFailure);
    PULSE_CHECK(!r.leftBoundedByRadius && !r.rightBoundedByRadius);
    PULSE_CHECK(!r.clippedByCap);
    PULSE_CHECK(!r.invalidArguments);
    PULSE_CHECK(!r.radiusClamped);
    PULSE_CHECK(r.confidence > 0.0 && r.confidence <= 1.0);
    PULSE_NEAR(r.confidence, kAnalyzerMaxConfidence, 1e-12);

    // Centre invalid: no window, one sample tested, zero confidence.
    const FrameAnalyzer::Evaluator never = [](std::uint32_t) { return false; };
    const TimingWindowResult n = analyzer.analyzeWindow(100, 10, never, "never");
    PULSE_EQ(n.windowTicks, 0);
    PULSE_EQ(n.windowMs, 0.0);
    PULSE_EQ(n.samplesTested, static_cast<std::size_t>(1));
    PULSE_EQ(n.confidence, 0.0);
    PULSE_EQ(n.earliestTick, static_cast<std::uint32_t>(100));
    PULSE_EQ(n.latestTick, static_cast<std::uint32_t>(100));
    PULSE_CHECK(!n.centerValid);
    PULSE_CHECK(!n.contiguousWindow);
    PULSE_CHECK(!n.valid());
    PULSE_CHECK(!n.exhaustive);
    PULSE_CHECK(!n.clippedByCap);

    // All-valid to radius: full window found, but radius boundary lowers confidence.
    const FrameAnalyzer::Evaluator always = [](std::uint32_t) { return true; };
    const TimingWindowResult all = analyzer.analyzeWindow(100, 4, always, "open");
    PULSE_EQ(all.earliestTick, static_cast<std::uint32_t>(96));
    PULSE_EQ(all.latestTick, static_cast<std::uint32_t>(104));
    PULSE_EQ(all.windowTicks, 9);
    PULSE_NEAR(all.windowMs, ticksToMs(9), 1e-12);
    PULSE_EQ(all.samplesTested, static_cast<std::size_t>(9));
    PULSE_CHECK(all.contiguousWindow && !all.exhaustive);
    PULSE_CHECK(all.leftBoundedByRadius && all.rightBoundedByRadius);
    PULSE_CHECK(!all.leftBoundedByFailure && !all.rightBoundedByFailure);
    PULSE_CHECK(!all.clippedByCap);
    PULSE_CHECK(all.confidence < 1.0);
    PULSE_NEAR(all.confidence, 0.8, 1e-12);
}

PULSE_TEST(frame_analyzer_sample_cap_and_radius) {
    const FrameAnalyzer analyzer;
    const FrameAnalyzer::Evaluator evaluator = [](std::uint32_t tick) {
        return tick >= 98 && tick <= 102;
    };
    const TimingWindowResult full = analyzer.analyzeWindow(100, 10, evaluator, "cap test");

    // Cap 3: centre 100, left 99, right 101 -> clipped partial window.
    const TimingWindowResult clipped = analyzer.analyzeWindow(100, 10, evaluator, "cap test", 3);
    PULSE_EQ(clipped.samplesTested, static_cast<std::size_t>(3));
    PULSE_EQ(clipped.earliestTick, static_cast<std::uint32_t>(99));
    PULSE_EQ(clipped.latestTick, static_cast<std::uint32_t>(101));
    PULSE_EQ(clipped.windowTicks, 3);
    PULSE_NEAR(clipped.windowMs, ticksToMs(3), 1e-12);
    PULSE_CHECK(clipped.contiguousWindow);
    PULSE_CHECK(clipped.clippedByCap);
    PULSE_CHECK(clipped.confidence < 1.0);
    PULSE_CHECK(clipped.confidence < full.confidence);
    PULSE_CHECK(clipped.samplesTested <= 3);
    PULSE_CHECK(!clipped.exhaustive);

    // Cap 1: centre only, still valid but weak.
    const TimingWindowResult centreOnly = analyzer.analyzeWindow(100, 10, evaluator, "cap1", 1);
    PULSE_EQ(centreOnly.samplesTested, static_cast<std::size_t>(1));
    PULSE_EQ(centreOnly.windowTicks, 1);
    PULSE_EQ(centreOnly.earliestTick, static_cast<std::uint32_t>(100));
    PULSE_EQ(centreOnly.latestTick, static_cast<std::uint32_t>(100));
    PULSE_CHECK(centreOnly.clippedByCap);
    PULSE_CHECK(centreOnly.confidence < 1.0);
    PULSE_CHECK(centreOnly.confidence < clipped.confidence);

    // Cap 2 stops between the left and right probes.
    const TimingWindowResult two = analyzer.analyzeWindow(100, 10, evaluator, "cap2", 2);
    PULSE_EQ(two.samplesTested, static_cast<std::size_t>(2));
    PULSE_EQ(two.earliestTick, static_cast<std::uint32_t>(99));
    PULSE_EQ(two.latestTick, static_cast<std::uint32_t>(100));
    PULSE_CHECK(two.clippedByCap && two.confidence < 1.0);

    // radius 0: only centre sampled, low confidence, no clipping.
    const TimingWindowResult zeroRadius = analyzer.analyzeWindow(100, 0, evaluator, "r0");
    PULSE_EQ(zeroRadius.windowTicks, 1);
    PULSE_EQ(zeroRadius.samplesTested, static_cast<std::size_t>(1));
    PULSE_CHECK(!zeroRadius.clippedByCap);
    PULSE_CHECK(zeroRadius.confidence < 1.0);
    PULSE_NEAR(zeroRadius.confidence, 0.25, 1e-12);

    // Huge radius is clamped and capped without overflow.
    const FrameAnalyzer::Evaluator always = [](std::uint32_t) { return true; };
    const TimingWindowResult huge = analyzer.analyzeWindow(100, std::numeric_limits<int>::max(), always, "huge", 5);
    PULSE_EQ(huge.samplesTested, static_cast<std::size_t>(5));
    PULSE_CHECK(huge.clippedByCap);
    PULSE_CHECK(huge.radiusClamped);
    PULSE_CHECK(huge.confidence < 1.0);
    PULSE_EQ(huge.earliestTick, static_cast<std::uint32_t>(98));
    PULSE_EQ(huge.latestTick, static_cast<std::uint32_t>(102));

    // Domain boundaries: no uint32 underflow/overflow.
    const TimingWindowResult atZero = analyzer.analyzeWindow(0, 3, always, "zero");
    PULSE_EQ(atZero.earliestTick, static_cast<std::uint32_t>(0));
    PULSE_EQ(atZero.latestTick, static_cast<std::uint32_t>(3));
    PULSE_EQ(atZero.windowTicks, 4);
    PULSE_EQ(atZero.samplesTested, static_cast<std::size_t>(4));
    PULSE_CHECK(atZero.rightBoundedByRadius);
    PULSE_CHECK(!atZero.clippedByCap);
    PULSE_CHECK(atZero.confidence < 1.0);

    const std::uint32_t maxTick = std::numeric_limits<std::uint32_t>::max();
    const FrameAnalyzer::Evaluator topOnly = [maxTick](std::uint32_t tick) { return tick >= maxTick - 2; };
    const TimingWindowResult atMax = analyzer.analyzeWindow(maxTick, 5, topOnly, "max");
    PULSE_EQ(atMax.latestTick, maxTick);
    PULSE_EQ(atMax.earliestTick, maxTick - 2);
    PULSE_EQ(atMax.windowTicks, 3);
    PULSE_EQ(atMax.samplesTested, static_cast<std::size_t>(4));
    PULSE_CHECK(atMax.contiguousWindow);
    PULSE_CHECK(atMax.leftBoundedByFailure);
    PULSE_CHECK(!atMax.clippedByCap);
}

PULSE_TEST(frame_analyzer_hold_invalid_args_and_cap) {
    const FrameAnalyzer analyzer;

    // Empty evaluator / negative radius are invalid arguments.
    FrameAnalyzer::Evaluator empty;
    const TimingWindowResult noEval = analyzer.analyzeWindow(100, 10, empty, "empty");
    PULSE_CHECK(noEval.invalidArguments);
    PULSE_CHECK(!noEval.valid());
    PULSE_EQ(noEval.windowTicks, 0);
    PULSE_EQ(noEval.samplesTested, static_cast<std::size_t>(0));
    PULSE_EQ(noEval.confidence, 0.0);
    PULSE_CHECK(!noEval.contiguousWindow && !noEval.exhaustive);
    PULSE_EQ(noEval.earliestTick, static_cast<std::uint32_t>(100));
    PULSE_EQ(noEval.latestTick, static_cast<std::uint32_t>(100));

    const FrameAnalyzer::Evaluator always = [](std::uint32_t) { return true; };
    const TimingWindowResult negRadius = analyzer.analyzeWindow(100, -1, always, "neg");
    PULSE_CHECK(negRadius.invalidArguments);
    PULSE_EQ(negRadius.samplesTested, static_cast<std::size_t>(0));
    PULSE_EQ(negRadius.windowTicks, 0);

    FrameAnalyzer::HoldEvaluator emptyHold;
    const TimingWindowResult noHold = analyzer.analyzeHoldWindow(100, 12, 10, emptyHold, "h");
    PULSE_CHECK(noHold.invalidArguments);
    const FrameAnalyzer::HoldEvaluator holdEval = [](std::uint32_t, int) { return true; };
    const TimingWindowResult badHold = analyzer.analyzeHoldWindow(100, 0, 10, holdEval, "h");
    PULSE_CHECK(badHold.invalidArguments);
    const TimingWindowResult badHoldNeg = analyzer.analyzeHoldWindow(100, 12, -2, holdEval, "h");
    PULSE_CHECK(badHoldNeg.invalidArguments);

    // Hold window: valid starts are 50..60 for a 20-tick hold.
    const FrameAnalyzer::HoldEvaluator holdWindow = [](std::uint32_t start, int holdTicks) {
        return holdTicks == 20 && start >= 50 && start <= 60;
    };
    const TimingWindowResult hold = analyzer.analyzeHoldWindow(55, 20, 20, holdWindow, "jump");
    PULSE_EQ(hold.earliestTick, static_cast<std::uint32_t>(50));
    PULSE_EQ(hold.latestTick, static_cast<std::uint32_t>(60));
    PULSE_EQ(hold.windowTicks, 11);
    PULSE_NEAR(hold.windowMs, ticksToMs(11), 1e-12);
    PULSE_EQ(hold.samplesTested, static_cast<std::size_t>(13));
    PULSE_CHECK(hold.contiguousWindow && !hold.exhaustive);
    PULSE_CHECK(hold.leftBoundedByFailure && hold.rightBoundedByFailure);
    PULSE_CHECK(hold.conditions.find("jump") != std::string::npos);
    PULSE_CHECK(hold.conditions.find("hold=20") != std::string::npos);
    PULSE_CHECK(hold.confidence > 0.0 && hold.confidence <= 1.0);

    // Hold window respects sample caps too.
    const TimingWindowResult holdCapped = analyzer.analyzeHoldWindow(55, 20, 20, holdWindow, "jump", 4);
    PULSE_EQ(holdCapped.samplesTested, static_cast<std::size_t>(4));
    PULSE_CHECK(holdCapped.clippedByCap);
    PULSE_CHECK(holdCapped.confidence < 1.0);
    PULSE_CHECK(holdCapped.windowTicks < hold.windowTicks);
}

PULSE_TEST(frame_analyzer_histogram_and_balancing) {
    const FrameAnalyzer analyzer;

    // Timing sample helper.
    const FrameAnalyzer::Evaluator validRange = [](std::uint32_t tick) {
        return tick >= 100 && tick <= 119;
    };
    const auto samples = sampleTiming(validRange, 90, 40);
    PULSE_EQ(samples.size(), static_cast<std::size_t>(40));
    PULSE_EQ(samples.front().tick, static_cast<std::uint32_t>(90));
    PULSE_EQ(samples.back().tick, static_cast<std::uint32_t>(129));
    std::size_t validCount = 0;
    for (const auto& s : samples) validCount += s.valid ? 1 : 0;
    PULSE_EQ(validCount, static_cast<std::size_t>(20));
    PULSE_EQ(sampleTiming(validRange, 90, 40, 5).size(), static_cast<std::size_t>(5));
    PULSE_CHECK(sampleTiming(validRange, 90, 0).empty());
    PULSE_CHECK(sampleTiming(validRange, 90, -3).empty());
    FrameAnalyzer::Evaluator empty;
    PULSE_CHECK(sampleTiming(empty, 90, 40).empty());

    // Histogram bins cover the sample range contiguously.
    const auto bins = timingHistogram(samples, 4);
    PULSE_EQ(bins.size(), static_cast<std::size_t>(4));
    std::size_t binSamples = 0;
    std::size_t binValid = 0;
    for (std::size_t i = 0; i < bins.size(); ++i) {
        binSamples += bins[i].samples;
        binValid += bins[i].validSamples;
        PULSE_CHECK(bins[i].startTick <= bins[i].endTick);
        PULSE_CHECK(bins[i].validRatio >= 0.0 && bins[i].validRatio <= 1.0);
        if (i > 0) PULSE_EQ(bins[i - 1].endTick + 1, bins[i].startTick);
    }
    PULSE_EQ(binSamples, samples.size());
    PULSE_EQ(binValid, validCount);
    PULSE_EQ(bins.front().startTick, static_cast<std::uint32_t>(90));
    PULSE_EQ(bins.back().endTick, static_cast<std::uint32_t>(129));
    PULSE_CHECK(timingHistogram({}, 4).empty());
    PULSE_CHECK(timingHistogram(samples, 0).empty());
    PULSE_CHECK(timingHistogram(samples, 100000).size() <= samples.size());

    // Balancing report: tightest section first, invalid windows rejected.
    const auto tight = analyzer.analyzeWindow(100, 10, [](std::uint32_t t) { return t == 100 || t == 101; }, "spike_a");
    const auto moderate = analyzer.analyzeWindow(200, 10, [](std::uint32_t t) { return t >= 196 && t <= 204; }, "saw_b");
    const auto forgiving = analyzer.analyzeWindow(300, 12, [](std::uint32_t t) { return t >= 291 && t <= 310; }, "orb_c");
    PULSE_EQ(tight.windowTicks, 2);
    PULSE_EQ(moderate.windowTicks, 9);
    PULSE_EQ(forgiving.windowTicks, 20);
    TimingWindowResult invalid;
    invalid.conditions = "invalid_section";
    invalid.windowTicks = 0;

    const std::vector<TimingWindowResult> results = {forgiving, invalid, tight, moderate};
    const BalancingReport report = recommendBalancing(results);
    PULSE_EQ(report.consideredSections, static_cast<std::size_t>(4));
    PULSE_EQ(report.rejectedSections, static_cast<std::size_t>(1));
    PULSE_EQ(report.suggestions.size(), static_cast<std::size_t>(3));
    PULSE_EQ(report.tightestWindowTicks, 2);
    PULSE_NEAR(report.tightestWindowMs, ticksToMs(2), 1e-12);
    PULSE_CHECK(!report.summary.empty());
    PULSE_EQ(report.suggestions[0].conditions, std::string("spike_a"));
    PULSE_EQ(report.suggestions[1].conditions, std::string("saw_b"));
    PULSE_EQ(report.suggestions[2].conditions, std::string("orb_c"));
    PULSE_EQ(report.suggestions[0].rank, 0);
    PULSE_EQ(report.suggestions[1].rank, 1);
    PULSE_EQ(report.suggestions[2].rank, 2);
    PULSE_CHECK(report.suggestions[0].difficulty == TimingDifficulty::Tight);
    PULSE_CHECK(report.suggestions[1].difficulty == TimingDifficulty::Moderate);
    PULSE_CHECK(report.suggestions[2].difficulty == TimingDifficulty::Forgiving);
    PULSE_NEAR(report.suggestions[0].windowMs, ticksToMs(2), 1e-12);
    for (const auto& s : report.suggestions) {
        PULSE_CHECK(!s.suggestion.empty());
        PULSE_CHECK(s.windowTicks > 0);
        PULSE_CHECK(s.confidence >= 0.0 && s.confidence <= 1.0);
    }
    // Deterministic.
    const BalancingReport again = recommendBalancing(results);
    PULSE_EQ(again.suggestions.size(), report.suggestions.size());
    for (std::size_t i = 0; i < again.suggestions.size(); ++i) {
        PULSE_EQ(again.suggestions[i].conditions, report.suggestions[i].conditions);
        PULSE_EQ(again.suggestions[i].suggestion, report.suggestions[i].suggestion);
        PULSE_CHECK(again.suggestions[i].difficulty == report.suggestions[i].difficulty);
    }
    // All-invalid input yields an empty ranked list.
    const BalancingReport none = recommendBalancing({invalid});
    PULSE_CHECK(none.suggestions.empty());
    PULSE_EQ(none.rejectedSections, static_cast<std::size_t>(1));
    PULSE_EQ(none.tightestWindowTicks, 0);
    PULSE_CHECK(!none.summary.empty());
}
