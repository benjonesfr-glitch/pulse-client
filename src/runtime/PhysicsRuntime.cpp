#include "runtime/RuntimeSupport.hpp"

#include "physics/FrameAnalyzer.hpp"
#include "physics/Physics.hpp"

#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace pulse::runtime::physicsdetail {

namespace {

constexpr std::uint32_t kAnalyzerCenter = 100000;
constexpr float kPi = 3.14159265358979323846f;

struct Color {
    float r = 1.f;
    float g = 1.f;
    float b = 1.f;
};

Color colorFromName(std::string const& name, Color fallback) {
    if (name == "White") return {1.f, 1.f, 1.f};
    if (name == "Red") return {1.f, 0.24f, 0.24f};
    if (name == "Orange") return {1.f, 0.59f, 0.16f};
    if (name == "Yellow") return {1.f, 0.90f, 0.24f};
    if (name == "Green") return {0.31f, 0.86f, 0.39f};
    if (name == "Mint") return {0.35f, 0.94f, 0.75f};
    if (name == "Cyan") return {0.24f, 0.86f, 1.f};
    if (name == "Blue") return {0.27f, 0.51f, 1.f};
    if (name == "Magenta") return {1.f, 0.35f, 0.85f};
    if (name == "Pink") return {1.f, 0.43f, 0.78f};
    if (name == "Purple") return {0.67f, 0.35f, 1.f};
    if (name == "Amber") return {1.f, 0.74f, 0.20f};
    if (name == "Default") return {1.f, 1.f, 1.f};
    return fallback;
}

Color moduleColor(char const* module, char const* key, char const* fallbackName) {
    Color fallback = colorFromName(fallbackName, {1.f, 1.f, 1.f});
    if (!enabled(module)) return fallback;
    return colorFromName(sSetting(module, key, fallbackName), fallback);
}

Color lerpColor(Color a, Color b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

cocos2d::ccColor4F cf(Color c, float alpha) {
    return {c.r, c.g, c.b, std::clamp(alpha, 0.f, 1.f)};
}

cocos2d::ccColor4F clearColor() { return {0.f, 0.f, 0.f, 0.f}; }

cocos2d::ccColor3B c3(Color c) {
    auto toByte = [](float v) -> unsigned char {
        return static_cast<unsigned char>(std::lround(std::clamp(v, 0.f, 1.f) * 255.f));
    };
    return {toByte(c.r), toByte(c.g), toByte(c.b)};
}

double nowSeconds() {
    using Clock = std::chrono::steady_clock;
    static Clock::time_point const start = Clock::now();
    return std::chrono::duration<double>(Clock::now() - start).count();
}

std::string formatFixed(double value, int decimals) {
    decimals = std::clamp(decimals, 0, 4);
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, value);
    return std::string(buffer);
}

std::string formatSigned(double value, int decimals) {
    const std::string body = formatFixed(std::abs(value), decimals);
    return (value < 0.0 ? "-" : "+") + body;
}

struct Rect {
    float x = 0.f;
    float y = 0.f;
    float w = 0.f;
    float h = 0.f;
};

Rect rectFromCC(cocos2d::CCRect const& r) {
    return {r.origin.x, r.origin.y, r.size.width, r.size.height};
}

bool rectValid(Rect const& r) {
    return std::isfinite(r.x) && std::isfinite(r.y) && std::isfinite(r.w) && std::isfinite(r.h) &&
           r.w > 0.5f && r.h > 0.5f;
}

bool sawId(int id) {
    static constexpr int kIds[] = {
        88, 89, 98, 99, 183, 184, 185, 186, 187, 188,
        285, 286, 287, 288, 389, 390, 391, 392, 393
    };
    for (int candidate : kIds) {
        if (candidate == id) return true;
    }
    return false;
}

enum class LineStyle { Solid, Dotted, Dashed };

LineStyle parseLineStyle(std::string const& value, LineStyle fallback) {
    if (value == "Dotted" || value == "Dot") return LineStyle::Dotted;
    if (value == "Dashed" || value == "Dash") return LineStyle::Dashed;
    if (value == "Solid" || value == "Line") return LineStyle::Solid;
    return fallback;
}

// ---------------------------------------------------------------------------
// Overlay nodes and label pool
// ---------------------------------------------------------------------------

struct LabelSlot {
    cocos2d::CCLabelBMFont* main = nullptr;
    cocos2d::CCLabelBMFont* shadow = nullptr;
    std::uint64_t lastFrame = 0;
};

struct LiveSample {
    std::uint64_t tick = 0;
    double x = 0.0;
    double y = 0.0;
    double vx = 0.0;
    double vy = 0.0;
    bool grounded = false;
    bool dead = false;
    bool jumped = false;
    bool landed = false;
    bool holding = false;
};

struct Captured {
    PhysicsState state;
    PhysicsConfig config;
    bool valid = false;
};

PlayLayer* gLayer = nullptr;
cocos2d::CCNode* gParent = nullptr;
cocos2d::CCDrawNode* gDraw = nullptr;
std::vector<LabelSlot> gLabels;
std::size_t gLabelCursor = 0;
std::uint64_t gFrameId = 0;

std::uint64_t gLiveTick = 0;
double gTickAccum = 0.0;
std::vector<LiveSample> gHistory;

SimulationWorld gWorld;
bool gWorldReady = false;
PlayLayer* gWorldLayer = nullptr;
std::uint64_t gWorldFrame = 0;
double gWorldAnchorX = 0.0;
double gWorldAnchorY = 0.0;
bool gWorldPlatformer = false;

std::string gMomentumText;
double gLastMomentumUpdate = -1.0;

struct AnalyzerCache {
    bool have = false;
    bool haveHold = false;
    bool haveHeat = false;
    double lastTime = -1.0;
    TimingWindowResult result;
    int holdMin = 0;
    int holdMax = 0;
    std::vector<double> heat;
    int heatBucketMs = 25;
};
AnalyzerCache gAnalyzer;

int gPrecisionHits = 0;
int gPrecisionSamples = 0;

std::unique_ptr<PhysicsSnapshotRing> gSnapRing;
std::size_t gSnapRingCap = 0;
std::size_t gSnapRingMem = 0;
std::uint64_t gSnapLastTick = 0;
bool gSnapInit = false;
bool gSnapLastGrounded = false;

float gPanelX = 0.f;
float gPanelY = 0.f;
int gPanelCursor = 0;
constexpr float kPanelScale = 0.55f;

void destroyNodes() {
    for (auto& slot : gLabels) {
        if (slot.main) slot.main->removeFromParentAndCleanup(true);
        if (slot.shadow) slot.shadow->removeFromParentAndCleanup(true);
    }
    gLabels.clear();
    if (gDraw) {
        gDraw->removeFromParentAndCleanup(true);
        gDraw = nullptr;
    }
    gParent = nullptr;
}

void resetRuntimeState() {
    gLiveTick = 0;
    gTickAccum = 0.0;
    gHistory.clear();
    gWorldReady = false;
    gWorldLayer = nullptr;
    gLastMomentumUpdate = -1.0;
    gMomentumText.clear();
    gAnalyzer = AnalyzerCache{};
    gPrecisionHits = 0;
    gPrecisionSamples = 0;
    gSnapRing.reset();
    gSnapRingCap = 0;
    gSnapRingMem = 0;
    gSnapInit = false;
    gSnapLastTick = 0;
    gSnapLastGrounded = false;
    gLabelCursor = 0;
    gPanelCursor = 0;
}

void ensureNodes(PlayLayer* layer) {
    if (gLayer != layer) {
        destroyNodes();
        resetRuntimeState();
        gLayer = layer;
    }
    if (!layer) return;
    cocos2d::CCNode* wantParent = layer->m_objectLayer
        ? static_cast<cocos2d::CCNode*>(layer->m_objectLayer)
        : static_cast<cocos2d::CCNode*>(layer);
    if (gParent != wantParent) {
        destroyNodes();
        gParent = wantParent;
    }
    if (!gDraw && gParent) {
        gDraw = cocos2d::CCDrawNode::create();
        if (gDraw) {
            gDraw->setID("pulse-physics-overlay");
            gParent->addChild(gDraw, 1004);
        }
    }
}

LabelSlot& ensureLabel(std::size_t index) {
    while (gLabels.size() <= index) {
        LabelSlot slot;
        if (gParent) {
            slot.shadow = cocos2d::CCLabelBMFont::create("", "chatFont.fnt");
            if (slot.shadow) {
                slot.shadow->setAnchorPoint(cocos2d::CCPoint{0.5f, 0.5f});
                slot.shadow->setColor(cocos2d::ccColor3B{0, 0, 0});
                slot.shadow->setVisible(false);
                gParent->addChild(slot.shadow, 1010);
            }
            slot.main = cocos2d::CCLabelBMFont::create("", "chatFont.fnt");
            if (slot.main) {
                slot.main->setAnchorPoint(cocos2d::CCPoint{0.5f, 0.5f});
                slot.main->setColor(cocos2d::ccColor3B{255, 255, 255});
                slot.main->setVisible(false);
                gParent->addChild(slot.main, 1011);
            }
        }
        gLabels.push_back(slot);
    }
    return gLabels[index];
}

void drawLabel(std::string const& text, cocos2d::CCPoint pos, float scale, Color color, float alpha,
               bool outline) {
    if (!gParent || text.empty()) return;
    LabelSlot& slot = ensureLabel(gLabelCursor++);
    slot.lastFrame = gFrameId;
    if (slot.main) {
        slot.main->setVisible(true);
        slot.main->setString(text.c_str());
        slot.main->setPosition(pos);
        slot.main->setScale(std::clamp(scale, 0.3f, 3.f));
        slot.main->setColor(c3(color));
        slot.main->setOpacity(static_cast<unsigned char>(std::lround(std::clamp(alpha, 0.f, 1.f) * 255.f)));
    }
    if (slot.shadow) {
        slot.shadow->setVisible(outline);
        if (outline) {
            slot.shadow->setString(text.c_str());
            slot.shadow->setPosition(cocos2d::CCPoint{pos.x + 1.2f, pos.y - 1.2f});
            slot.shadow->setScale(std::clamp(scale, 0.3f, 3.f));
            slot.shadow->setOpacity(
                static_cast<unsigned char>(std::lround(std::clamp(alpha * 0.85f, 0.f, 1.f) * 255.f)));
        }
    }
}

void hideUnusedLabels() {
    for (auto& slot : gLabels) {
        if (slot.lastFrame != gFrameId) {
            if (slot.main) slot.main->setVisible(false);
            if (slot.shadow) slot.shadow->setVisible(false);
        }
    }
}

// ---------------------------------------------------------------------------
// Geometry drawing (all coordinates are world/object-layer coordinates)
// ---------------------------------------------------------------------------

cocos2d::CCPoint localPoint(cocos2d::CCPoint objectPoint) {
    if (!gParent || !gLayer || !gLayer->m_objectLayer) return objectPoint;
    if (gParent == static_cast<cocos2d::CCNode*>(gLayer->m_objectLayer)) return objectPoint;
    cocos2d::CCPoint world = gLayer->m_objectLayer->convertToWorldSpace(objectPoint);
    return gParent->convertToNodeSpace(world);
}

void drawLineLocal(cocos2d::CCPoint a, cocos2d::CCPoint b, float width, cocos2d::ccColor4F color) {
    if (!gDraw) return;
    cocos2d::CCPoint pts[2] = {localPoint(a), localPoint(b)};
    gDraw->drawLines(pts, 2, width, color);
}

void drawDotLocal(cocos2d::CCPoint p, float radius, cocos2d::ccColor4F color) {
    if (!gDraw) return;
    gDraw->drawDot(localPoint(p), radius, color);
}

void drawCircleLocal(cocos2d::CCPoint center, float radius, cocos2d::ccColor4F fill, float borderWidth,
                     cocos2d::ccColor4F border, unsigned int segments) {
    if (!gDraw || radius <= 0.f) return;
    gDraw->drawCircle(localPoint(center), radius, fill, borderWidth, border,
                      std::clamp(segments, 8u, 96u));
}

void drawFilledRectLocal(float x, float y, float w, float h, cocos2d::ccColor4F fill) {
    if (!gDraw || w <= 0.f || h <= 0.f) return;
    cocos2d::CCPoint pts[4] = {
        localPoint({x, y}),
        localPoint({x + w, y}),
        localPoint({x + w, y + h}),
        localPoint({x, y + h})
    };
    gDraw->drawPolygon(pts, 4, fill, 0.f, clearColor(), cocos2d::BorderAlignment::Center);
}

void drawDashedLineLocal(cocos2d::CCPoint a, cocos2d::CCPoint b, float width, cocos2d::ccColor4F color,
                         float dashLength = 7.f, float gapLength = 5.f) {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float len = std::hypot(dx, dy);
    if (len < 0.5f) {
        drawLineLocal(a, b, width, color);
        return;
    }
    const float ux = dx / len;
    const float uy = dy / len;
    const float dash = std::max(2.f, dashLength);
    const float gap = std::max(2.f, gapLength);
    int guard = 0;
    for (float t = 0.f; t < len && guard < 800; t += dash + gap, ++guard) {
        const float end = std::min(len, t + dash);
        drawLineLocal({a.x + ux * t, a.y + uy * t}, {a.x + ux * end, a.y + uy * end}, width, color);
    }
}

void drawArrowHead(cocos2d::CCPoint tip, cocos2d::CCPoint from, float size, cocos2d::ccColor4F color) {
    const float dx = tip.x - from.x;
    const float dy = tip.y - from.y;
    const float len = std::hypot(dx, dy);
    if (len < 0.5f) return;
    const float ux = dx / len;
    const float uy = dy / len;
    const float px = -uy;
    const float py = ux;
    const float head = std::clamp(size, 3.f, 24.f);
    cocos2d::CCPoint left{tip.x - ux * head + px * head * 0.55f, tip.y - uy * head + py * head * 0.55f};
    cocos2d::CCPoint right{tip.x - ux * head - px * head * 0.55f, tip.y - uy * head - py * head * 0.55f};
    drawLineLocal(tip, left, 1.8f, color);
    drawLineLocal(tip, right, 1.8f, color);
}

void drawArrowLocal(cocos2d::CCPoint origin, cocos2d::CCPoint tip, float width, cocos2d::ccColor4F color,
                    float headSize = 9.f) {
    drawLineLocal(origin, tip, width, color);
    drawArrowHead(tip, origin, headSize, color);
}

void drawPolyline(Polyline const& poly, Color col, float alpha, float width, LineStyle style, int maxPoints,
                  bool arrowEnd = false) {
    if (!gDraw || poly.size() < 2) return;
    const std::size_t cap = static_cast<std::size_t>(std::clamp(maxPoints, 2, 2000));
    std::vector<cocos2d::CCPoint> pts;
    const std::size_t n = poly.size();
    if (n <= cap) {
        pts.reserve(n);
        for (auto const& p : poly) {
            if (!std::isfinite(p.x) || !std::isfinite(p.y)) return;
            pts.push_back(localPoint({static_cast<float>(p.x), static_cast<float>(p.y)}));
        }
    } else {
        pts.reserve(cap);
        const double step = static_cast<double>(n - 1) / static_cast<double>(cap - 1);
        for (std::size_t i = 0; i < cap; ++i) {
            std::size_t idx = static_cast<std::size_t>(std::llround(static_cast<double>(i) * step));
            idx = std::min(idx, n - 1);
            const auto& p = poly[idx];
            if (!std::isfinite(p.x) || !std::isfinite(p.y)) continue;
            pts.push_back(localPoint({static_cast<float>(p.x), static_cast<float>(p.y)}));
        }
    }
    if (pts.size() < 2) return;
    const cocos2d::ccColor4F color = cf(col, alpha);
    if (style == LineStyle::Solid) {
        gDraw->drawLines(pts.data(), static_cast<unsigned int>(pts.size()), width, color);
    } else if (style == LineStyle::Dotted) {
        const std::size_t stride = std::max<std::size_t>(1, pts.size() / 140);
        for (std::size_t i = 0; i < pts.size(); i += stride) {
            gDraw->drawDot(pts[i], std::max(1.2f, width * 0.9f), color);
        }
    } else {
        for (std::size_t i = 1; i < pts.size(); ++i) {
            drawDashedLineLocal(pts[i - 1], pts[i], width, color, 8.f, 5.f);
        }
    }
    if (arrowEnd && pts.size() >= 2) {
        // Arrow heads are drawn in local coordinates, so derive from the local points.
        const cocos2d::CCPoint tip = pts.back();
        const cocos2d::CCPoint from = pts[pts.size() - 2];
        const float dx = tip.x - from.x;
        const float dy = tip.y - from.y;
        const float len = std::hypot(dx, dy);
        if (len > 0.5f) {
            const float ux = dx / len;
            const float uy = dy / len;
            const float head = 9.f;
            const cocos2d::CCPoint left{tip.x - ux * head + (-uy) * head * 0.55f,
                                        tip.y - uy * head + ux * head * 0.55f};
            const cocos2d::CCPoint right{tip.x - ux * head - (-uy) * head * 0.55f,
                                         tip.y - uy * head - ux * head * 0.55f};
            cocos2d::CCPoint a[2] = {tip, left};
            cocos2d::CCPoint b[2] = {tip, right};
            gDraw->drawLines(a, 2, 1.8f, color);
            gDraw->drawLines(b, 2, 1.8f, color);
        }
    }
}

void drawMarker(cocos2d::CCPoint pos, Color col, float radius, float alpha, bool ring = true) {
    if (alpha <= 0.f) return;
    drawCircleLocal(pos, radius, cf(col, alpha * 0.25f), ring ? 1.8f : 0.f, cf(col, alpha), 20);
    drawDotLocal(pos, std::max(2.0f, radius * 0.45f), cf(col, alpha));
}

void drawCross(cocos2d::CCPoint pos, Color col, float size, float alpha, float width = 2.f) {
    const cocos2d::ccColor4F color = cf(col, alpha);
    drawLineLocal({pos.x - size, pos.y - size}, {pos.x + size, pos.y + size}, width, color);
    drawLineLocal({pos.x - size, pos.y + size}, {pos.x + size, pos.y - size}, width, color);
}

void drawPanelLine(std::string const& text, Color color, float alpha = 1.f, float scale = kPanelScale) {
    if (text.empty()) return;
    const float y = gPanelY - static_cast<float>(gPanelCursor) * (12.0f * scale);
    ++gPanelCursor;
    drawLabel(text, {gPanelX, y}, scale, color, alpha, true);
}

bool anyPhysicsModule() {
    static constexpr char const* kIds[] = {
        "physics.trajectory", "physics.hold-trajectory", "physics.release-trajectory",
        "physics.jump-trajectory", "physics.dual-trajectory", "physics.orb-trajectory",
        "physics.dash-orb-trajectory", "physics.gravity-trajectory", "physics.wave-trajectory",
        "physics.ship-trajectory", "physics.robot-trajectory", "physics.ball-trajectory",
        "physics.spider-destination", "physics.swing-trajectory", "physics.platformer-trajectory",
        "physics.alternative-outcome", "physics.collision-prediction", "physics.landing-position",
        "physics.jump-distance", "physics.max-jump-height", "physics.velocity-vector",
        "physics.momentum", "physics.tick-inspector", "physics.snapshot", "physics.comparison",
        "physics.timeline", "physics.frame-analyzer", "physics.earliest-input",
        "physics.latest-input", "physics.valid-input-window", "physics.valid-release-window",
        "physics.hold-duration-window", "physics.difficulty-heatmap", "physics.precision-counter"
    };
    for (char const* id : kIds) {
        if (enabled(id)) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Live player / level capture
// ---------------------------------------------------------------------------

cocos2d::CCPoint toObjectLayer(PlayLayer* layer, PlayerObject* player) {
    if (!layer || !player) return {0.f, 0.f};
    cocos2d::CCPoint world = player->getPosition();
    if (auto* parent = player->getParent()) world = parent->convertToWorldSpace(world);
    if (layer->m_objectLayer) return layer->m_objectLayer->convertToNodeSpace(world);
    return world;
}

bool isFlyingMode(GameMode mode) {
    switch (mode) {
        case GameMode::Ship:
        case GameMode::Ufo:
        case GameMode::Swing:
        case GameMode::PlatformerShip:
        case GameMode::PlatformerUfo:
        case GameMode::PlatformerSwing:
            return true;
        default:
            return false;
    }
}

bool isPlatformerMode(GameMode mode) {
    switch (mode) {
        case GameMode::PlatformerCube:
        case GameMode::PlatformerShip:
        case GameMode::PlatformerUfo:
        case GameMode::PlatformerRobot:
        case GameMode::PlatformerSpider:
        case GameMode::PlatformerSwing:
            return true;
        default:
            return false;
    }
}

GameMode detectMode(PlayerObject* player, bool platformer) {
    if (!player) return platformer ? GameMode::PlatformerCube : GameMode::Cube;
    if (player->m_isShip) return platformer ? GameMode::PlatformerShip : GameMode::Ship;
    if (player->m_isBird) return platformer ? GameMode::PlatformerUfo : GameMode::Ufo;
    if (player->m_isBall) return GameMode::Ball;
    if (player->m_isDart) return GameMode::Wave;
    if (player->m_isRobot) return platformer ? GameMode::PlatformerRobot : GameMode::Robot;
    if (player->m_isSpider) return platformer ? GameMode::PlatformerSpider : GameMode::Spider;
    if (player->m_isSwing) return platformer ? GameMode::PlatformerSwing : GameMode::Swing;
    return platformer ? GameMode::PlatformerCube : GameMode::Cube;
}

Captured capturePlayer(PlayLayer* layer, PlayerObject* player) {
    Captured out;
    if (!layer || !player) return out;
    const cocos2d::CCPoint pos = toObjectLayer(layer, player);
    PhysicsConfig cfg;
    cfg.mode = detectMode(player, layer->m_isPlatformer);
    double speed = static_cast<double>(player->m_playerSpeed);
    if (!std::isfinite(speed) || speed < 0.25 || speed > 4.0) speed = 1.0;
    cfg.speedMultiplier = speed;
    cfg.mini = player->m_vehicleSize > 0.2f && player->m_vehicleSize < 0.85f;
    cfg.sizeMultiplier = 1.0;
    cfg.gravityDir = player->m_isUpsideDown ? -1 : 1;
    cfg.startGrounded = player->m_isOnGround;

    PhysicsState st;
    st.tick = gLiveTick;
    st.x = static_cast<double>(pos.x);
    st.y = static_cast<double>(pos.y);
    double vx = player->getCurrentXVelocity();
    double vy = player->getYVelocity();
    if (!std::isfinite(vx)) vx = 0.0;
    if (!std::isfinite(vy)) vy = 0.0;
    st.vx = std::clamp(vx, -6000.0, 6000.0);
    st.vy = std::clamp(vy, -6000.0, 6000.0);
    st.rotation = static_cast<double>(player->getRotation());
    st.gravityDir = cfg.gravityDir;
    st.mode = cfg.mode;
    st.speedMultiplier = cfg.speedMultiplier;
    st.mini = cfg.mini;
    st.sizeMultiplier = cfg.effectiveSizeMultiplier();
    st.grounded = player->m_isOnGround;
    st.holding = isFlyingMode(cfg.mode) ? (st.vy > 10.0) : (st.vy > 20.0);

    if (!st.valid() || !cfg.valid()) return out;
    out.state = st;
    out.config = cfg;
    out.valid = true;
    return out;
}

bool orbKindForType(GameObjectType type, OrbKind& out) {
    switch (type) {
        case GameObjectType::YellowJumpRing: out = OrbKind::Yellow; return true;
        case GameObjectType::PinkJumpRing: out = OrbKind::Pink; return true;
        case GameObjectType::RedJumpRing: out = OrbKind::Red; return true;
        case GameObjectType::GreenRing: out = OrbKind::Green; return true;
        case GameObjectType::DropRing: out = OrbKind::Black; return true;
        case GameObjectType::DashRing:
        case GameObjectType::GravityDashRing:
        case GameObjectType::CustomRing: out = OrbKind::Blue; return true;
        default: return false;
    }
}

bool padKindForType(GameObjectType type, PadKind& out) {
    switch (type) {
        case GameObjectType::YellowJumpPad: out = PadKind::Yellow; return true;
        case GameObjectType::PinkJumpPad: out = PadKind::Pink; return true;
        case GameObjectType::RedJumpPad: out = PadKind::Red; return true;
        case GameObjectType::GravityPad: out = PadKind::Blue; return true;
        case GameObjectType::SpiderPad: out = PadKind::Red; return true;
        default: return false;
    }
}

bool portalForType(GameObjectType type, int currentGravity, PortalDef& out) {
    out = PortalDef{};
    switch (type) {
        case GameObjectType::CubePortal: out.kind = PortalKind::Mode; out.targetMode = GameMode::Cube; return true;
        case GameObjectType::ShipPortal: out.kind = PortalKind::Mode; out.targetMode = GameMode::Ship; return true;
        case GameObjectType::BallPortal: out.kind = PortalKind::Mode; out.targetMode = GameMode::Ball; return true;
        case GameObjectType::UfoPortal: out.kind = PortalKind::Mode; out.targetMode = GameMode::Ufo; return true;
        case GameObjectType::WavePortal: out.kind = PortalKind::Mode; out.targetMode = GameMode::Wave; return true;
        case GameObjectType::RobotPortal: out.kind = PortalKind::Mode; out.targetMode = GameMode::Robot; return true;
        case GameObjectType::SpiderPortal: out.kind = PortalKind::Mode; out.targetMode = GameMode::Spider; return true;
        case GameObjectType::SwingPortal: out.kind = PortalKind::Mode; out.targetMode = GameMode::Swing; return true;
        case GameObjectType::InverseGravityPortal: out.kind = PortalKind::Gravity; out.gravityDir = -1; return true;
        case GameObjectType::NormalGravityPortal: out.kind = PortalKind::Gravity; out.gravityDir = 1; return true;
        case GameObjectType::GravityTogglePortal:
            out.kind = PortalKind::Gravity;
            out.gravityDir = currentGravity == 1 ? -1 : 1;
            return true;
        case GameObjectType::MiniSizePortal: out.kind = PortalKind::Mini; out.mini = true; return true;
        case GameObjectType::RegularSizePortal: out.kind = PortalKind::Mini; out.mini = false; return true;
        default: return false;
    }
}

bool boxInRange(Rect const& r, double px, double py, double rangeX, double rangeY) {
    return static_cast<double>(r.x + r.w) >= px - rangeX && static_cast<double>(r.x) <= px + rangeX &&
           static_cast<double>(r.y + r.h) >= py - rangeY && static_cast<double>(r.y) <= py + rangeY;
}

SimulationWorld buildWorld(PlayLayer* layer, double px, double py) {
    SimulationWorld world;
    if (layer->m_endXPosition > 1.f) {
        world.endX = static_cast<double>(layer->m_endXPosition);
    } else if (layer->m_levelLength > 1.f) {
        world.endX = static_cast<double>(layer->m_levelLength);
    } else {
        world.endX = -1.0;
    }
    auto* objects = layer->m_objects;
    if (!objects) return world;
    const unsigned int total = objects->count();
    const unsigned int scanLimit = std::min(total, 30000u);
    constexpr double kRangeX = 3600.0;
    constexpr double kRangeY = 2400.0;
    const int currentGravity = layer->m_player1 && layer->m_player1->m_isUpsideDown ? -1 : 1;
    for (unsigned int i = 0; i < scanLimit; ++i) {
        auto* raw = objects->objectAtIndex(i);
        if (!raw) continue;
        auto* object = static_cast<GameObject*>(raw);
        if (!object || object->m_isStartPos) continue;
        const GameObjectType type = object->getType();
        if (type == GameObjectType::Decoration) continue;
        const Rect r = rectFromCC(object->getObjectRect());
        if (!rectValid(r)) continue;
        if (!boxInRange(r, px, py, kRangeX, kRangeY)) continue;

        if (type == GameObjectType::Solid || type == GameObjectType::Breakable ||
            type == GameObjectType::CollisionObject || type == GameObjectType::Slope) {
            if (world.solids.size() < 512) {
                CollisionBox box{r.x, r.y, r.w, r.h};
                if (box.valid()) world.solids.push_back(box);
            }
            continue;
        }
        if (type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard) {
            if (world.hazards.size() < 256) {
                Hazard h;
                if (type == GameObjectType::AnimatedHazard || sawId(object->m_objectID)) {
                    h = Hazard::saw(static_cast<double>(r.x) + r.w * 0.5,
                                    static_cast<double>(r.y) + r.h * 0.5,
                                    static_cast<double>(std::min(r.w, r.h)) * 0.5);
                } else {
                    h = Hazard::box(r.x, r.y, r.w, r.h);
                }
                if (h.valid()) world.hazards.push_back(h);
            }
            continue;
        }
        OrbKind orbKind;
        if (orbKindForType(type, orbKind)) {
            if (world.orbs.size() < 64) {
                OrbDef orb;
                orb.x = static_cast<double>(r.x) + r.w * 0.5;
                orb.y = static_cast<double>(r.y) + r.h * 0.5;
                orb.radius = std::max<double>(10.0, std::min(r.w, r.h) * 0.5);
                orb.kind = orbKind;
                world.orbs.push_back(orb);
            }
            continue;
        }
        PadKind padKind;
        if (padKindForType(type, padKind)) {
            if (world.pads.size() < 32) {
                PadDef pad;
                pad.x = r.x;
                pad.y = r.y;
                pad.w = r.w;
                pad.h = r.h;
                pad.kind = padKind;
                if (CollisionBox{pad.x, pad.y, pad.w, pad.h}.valid()) world.pads.push_back(pad);
            }
            continue;
        }
        PortalDef portal;
        if (portalForType(type, currentGravity, portal)) {
            if (world.portals.size() < 32) {
                portal.x = r.x;
                portal.y = r.y;
                portal.w = r.w;
                portal.h = r.h;
                if (CollisionBox{portal.x, portal.y, portal.w, portal.h}.valid()) world.portals.push_back(portal);
            }
            continue;
        }
    }
    return world;
}

void refreshWorld(PlayLayer* layer, Captured const& c) {
    const bool dirty = !gWorldReady || gWorldLayer != layer || gWorldPlatformer != layer->m_isPlatformer ||
                       (gFrameId > gWorldFrame && (gFrameId - gWorldFrame) > 30) ||
                       std::hypot(c.state.x - gWorldAnchorX, c.state.y - gWorldAnchorY) > 180.0;
    if (!dirty) return;
    gWorld = buildWorld(layer, c.state.x, c.state.y);
    gWorldReady = true;
    gWorldLayer = layer;
    gWorldFrame = gFrameId;
    gWorldAnchorX = c.state.x;
    gWorldAnchorY = c.state.y;
    gWorldPlatformer = layer->m_isPlatformer;
}

// ---------------------------------------------------------------------------
// Inputs and simulation helpers
// ---------------------------------------------------------------------------

std::vector<bool> makeInputs(std::size_t n, bool value) {
    return std::vector<bool>(n, value);
}

std::vector<bool> pulseInputs(std::size_t n, std::size_t start, std::size_t length) {
    std::vector<bool> in(n, false);
    for (std::size_t i = start; i < n && i < start + length; ++i) in[i] = true;
    return in;
}

std::vector<bool> genericInputs(std::size_t n, GameMode mode, bool heldNow, std::size_t holdTicks) {
    std::vector<bool> in(n, false);
    if (n == 0) return in;
    if (isFlyingMode(mode)) {
        std::fill(in.begin(), in.end(), heldNow);
        return in;
    }
    if (mode == GameMode::Wave) {
        for (std::size_t i = 0; i < n; ++i) in[i] = ((i / 24) % 2) == 0;
        return in;
    }
    const std::size_t hold = std::min(n, std::max<std::size_t>(1, holdTicks));
    for (std::size_t i = 0; i < hold; ++i) in[i] = true;
    return in;
}

bool simulateCurve(PhysicsState const& init, PhysicsConfig const& cfg, std::vector<bool> const& inputs,
                   std::size_t ticks, char const* label, TrajectoryCurve& out) {
    out = trajectoryCurve(label ? label : "curve", init, cfg, gWorld, inputs, ticks);
    return !out.samples.empty() && !out.polyline.empty();
}

std::vector<TrajectorySample> runWithGravityFlip(PhysicsState const& init, PhysicsConfig const& cfg,
                                                 std::vector<bool> const& inputs, std::size_t ticks,
                                                 std::size_t flipTick, int newGravity) {
    PhysicsSimulator sim;
    if (!sim.reset(init, cfg, gWorld)) return {};
    std::vector<TrajectorySample> samples;
    samples.reserve(ticks + 1);
    samples.push_back(sampleFromState(sim.state()));
    for (std::size_t i = 0; i < ticks; ++i) {
        if (i == flipTick) {
            PhysicsState snap = sim.snapshot();
            PhysicsConfig cfg2 = cfg;
            cfg2.gravityDir = newGravity;
            snap.gravityDir = newGravity;
            if (!sim.reset(snap, cfg2, gWorld)) break;
        }
        sim.step(i < inputs.size() ? inputs[i] : false);
        samples.push_back(sampleFromState(sim.state()));
    }
    return samples;
}

bool findLanding(std::vector<TrajectorySample> const& samples, std::size_t& outIndex,
                 bool requireAirborne = true) {
    bool wasAirborne = false;
    for (std::size_t i = 1; i < samples.size(); ++i) {
        if (!samples[i].grounded) wasAirborne = true;
        if (samples[i].grounded && (wasAirborne || !requireAirborne)) {
            outIndex = i;
            return true;
        }
        if (samples[i].dead) return false;
    }
    return false;
}

bool findHighestSample(std::vector<TrajectorySample> const& samples, std::size_t& outIndex, double& outY) {
    if (samples.empty()) return false;
    outIndex = 0;
    outY = samples[0].y;
    for (std::size_t i = 1; i < samples.size(); ++i) {
        if (samples[i].y > outY) {
            outY = samples[i].y;
            outIndex = i;
        }
    }
    return true;
}

bool pointInHazard(double x, double y, Hazard const& h) {
    if (h.isCircular()) {
        const double dx = x - h.centerX();
        const double dy = y - h.centerY();
        return dx * dx + dy * dy <= h.radius * h.radius;
    }
    return x >= h.x && x <= h.x + h.w && y >= h.y && y <= h.y + h.h;
}

bool pointInAnyHazard(double x, double y) {
    for (auto const& h : gWorld.hazards) {
        if (pointInHazard(x, y, h)) return true;
    }
    return false;
}

std::string unitDistance(double pixels, int unitsChoice, double blockSize) {
    const double blocks = pixels / std::max(1.0, blockSize);
    if (unitsChoice == 1) return formatFixed(pixels, 0) + "px";
    if (unitsChoice == 2) return formatFixed(blocks, 2) + "b / " + formatFixed(pixels, 0) + "px";
    return formatFixed(blocks, 2) + "b";
}

void drawCurveSamples(std::vector<TrajectorySample> const& samples, Color col, float alpha, float width,
                      LineStyle style, int maxPoints, bool arrowEnd = false) {
    if (samples.size() < 2) return;
    drawPolyline(toPolyline(samples), col, alpha, width, style, maxPoints, arrowEnd);
}

void drawCurveStart(TrajectoryCurve const& curve, Color col, float alpha) {
    if (curve.polyline.empty()) return;
    const auto& p = curve.polyline.front();
    const cocos2d::CCPoint pos{static_cast<float>(p.x), static_cast<float>(p.y)};
    drawMarker(pos, col, 6.f, alpha, true);
}

// ---------------------------------------------------------------------------
// Trajectory modules
// ---------------------------------------------------------------------------

std::size_t horizonFrom(char const* module, int fallback) {
    const int raw = iSetting(module, "horizon-ticks", fallback);
    return static_cast<std::size_t>(std::clamp(raw, 1, 1200));
}

void drawShowTrajectory(Captured const& c) {
    if (!enabled("physics.trajectory")) return;
    const std::size_t horizon = horizonFrom("physics.trajectory", 120);
    const int maxPoints = std::clamp(iSetting("physics.trajectory", "max-points", 240), 8, 2000);
    const LineStyle style = parseLineStyle(sSetting("physics.trajectory", "style", "Line"), LineStyle::Solid);
    const Color col = moduleColor("physics.trajectory", "color", "Cyan");
    auto inputs = genericInputs(horizon, c.config.mode, c.state.holding, 36);
    TrajectoryCurve curve;
    if (!simulateCurve(c.state, c.config, inputs, horizon, "trajectory", curve)) return;
    drawPolyline(curve.polyline, col, 0.9f, 1.8f, style, maxPoints, true);
    if (bSetting("physics.trajectory", "show-start", true)) drawCurveStart(curve, col, 0.95f);
}

void drawHoldTrajectory(Captured const& c) {
    if (!enabled("physics.hold-trajectory")) return;
    const std::size_t horizon = horizonFrom("physics.hold-trajectory", 120);
    const LineStyle style = parseLineStyle(sSetting("physics.hold-trajectory", "style", "Solid"), LineStyle::Solid);
    const Color col = moduleColor("physics.hold-trajectory", "color", "Cyan");
    auto inputs = makeInputs(horizon, true);
    TrajectoryCurve curve;
    if (!simulateCurve(c.state, c.config, inputs, horizon, "hold", curve)) return;
    drawPolyline(curve.polyline, col, 0.85f, 1.7f, style, 240);
    if (bSetting("physics.hold-trajectory", "show-release-tick", false) && !curve.samples.empty()) {
        const auto& s = curve.samples.back();
        const cocos2d::CCPoint pos{static_cast<float>(s.x), static_cast<float>(s.y)};
        drawMarker(pos, col, 5.f, 0.95f, true);
        drawLabel("HOLD END", {pos.x, pos.y + 12.f}, 0.45f, col, 0.9f, true);
    }
}

void drawReleaseTrajectory(Captured const& c) {
    if (!enabled("physics.release-trajectory")) return;
    const std::size_t horizon = horizonFrom("physics.release-trajectory", 120);
    const std::size_t delay = static_cast<std::size_t>(
        std::clamp(iSetting("physics.release-trajectory", "release-delay", 0), 0, 60));
    const LineStyle style = parseLineStyle(sSetting("physics.release-trajectory", "style", "Dashed"),
                                           LineStyle::Dashed);
    const Color col = moduleColor("physics.release-trajectory", "color", "Orange");
    auto inputs = pulseInputs(horizon, 0, delay);
    TrajectoryCurve curve;
    if (!simulateCurve(c.state, c.config, inputs, horizon, "release", curve)) return;
    drawPolyline(curve.polyline, col, 0.85f, 1.7f, style, 240);
}

void drawJumpTrajectory(Captured const& c) {
    if (!enabled("physics.jump-trajectory")) return;
    const std::size_t horizon = horizonFrom("physics.jump-trajectory", 120);
    const std::size_t holdTicks = static_cast<std::size_t>(
        std::clamp(iSetting("physics.jump-trajectory", "hold-ticks", 36), 1, 240));
    const Color col = moduleColor("physics.jump-trajectory", "color", "Green");
    auto inputs = pulseInputs(horizon, 0, std::min(holdTicks, horizon));
    TrajectoryCurve curve;
    if (!simulateCurve(c.state, c.config, inputs, horizon, "jump", curve)) return;
    drawPolyline(curve.polyline, col, 0.9f, 1.8f, LineStyle::Solid, 240, true);
    if (bSetting("physics.jump-trajectory", "show-apex", true)) {
        std::size_t idx = 0;
        double apexY = 0.0;
        if (findHighestSample(curve.samples, idx, apexY)) {
            const auto& s = curve.samples[idx];
            const cocos2d::CCPoint pos{static_cast<float>(s.x), static_cast<float>(s.y)};
            drawMarker(pos, col, 5.f, 0.95f, true);
            drawLabel("APEX " + formatSigned(apexY - c.state.y, 1) + "px", {pos.x, pos.y + 12.f}, 0.45f, col,
                      0.9f, true);
        }
    }
}

void drawDualTrajectory(PlayLayer* layer, Captured const& c) {
    if (!enabled("physics.dual-trajectory")) return;
    const std::size_t horizon = horizonFrom("physics.dual-trajectory", 90);
    const bool both = bSetting("physics.dual-trajectory", "both-players", true);
    const bool independent = bSetting("physics.dual-trajectory", "independent-inputs", true);
    const Color p1Col = colorFromName("Cyan", {0.24f, 0.86f, 1.f});
    const Color p2Col = moduleColor("physics.dual-trajectory", "player2-color", "Yellow");
    auto p1Inputs = genericInputs(horizon, c.config.mode, c.state.holding, 36);
    TrajectoryCurve p1Curve;
    if (simulateCurve(c.state, c.config, p1Inputs, horizon, "p1", p1Curve)) {
        drawPolyline(p1Curve.polyline, p1Col, 0.85f, 1.8f, LineStyle::Solid, 240, true);
        drawCurveStart(p1Curve, p1Col, 0.9f);
        if (both && !p1Curve.polyline.empty()) {
            const auto& end = p1Curve.polyline.back();
            drawLabel("P1", {static_cast<float>(end.x) + 10.f, static_cast<float>(end.y) + 8.f}, 0.45f,
                      p1Col, 0.9f, true);
        }
    }
    if (!both || !layer || !layer->m_player2 || layer->m_player2 == layer->m_player1) return;
    Captured c2 = capturePlayer(layer, layer->m_player2);
    if (!c2.valid) return;
    auto p2Inputs = independent ? genericInputs(horizon, c2.config.mode, c2.state.holding, 36) : p1Inputs;
    TrajectoryCurve p2Curve;
    if (!simulateCurve(c2.state, c2.config, p2Inputs, horizon, "p2", p2Curve)) return;
    drawPolyline(p2Curve.polyline, p2Col, 0.85f, 1.8f, LineStyle::Solid, 240, true);
    drawCurveStart(p2Curve, p2Col, 0.9f);
    if (!p2Curve.polyline.empty()) {
        const auto& end = p2Curve.polyline.back();
        drawLabel("P2", {static_cast<float>(end.x) + 10.f, static_cast<float>(end.y) + 8.f}, 0.45f, p2Col,
                  0.9f, true);
    }
}

bool parseOrbFilter(std::string const& filter, bool& any, OrbKind& kind) {
    any = (filter == "All" || filter.empty());
    if (any) return true;
    if (filter == "Yellow") { kind = OrbKind::Yellow; return true; }
    if (filter == "Pink") { kind = OrbKind::Pink; return true; }
    if (filter == "Red") { kind = OrbKind::Red; return true; }
    if (filter == "Blue") { kind = OrbKind::Blue; return true; }
    if (filter == "Green") { kind = OrbKind::Green; return true; }
    if (filter == "Black") { kind = OrbKind::Black; return true; }
    return false;
}

bool findNearestOrb(double px, double py, double radius, bool anyKind, OrbKind wanted, bool dashOnly,
                    OrbDef& out) {
    bool found = false;
    double best = radius * radius;
    for (auto const& orb : gWorld.orbs) {
        if (dashOnly) {
            if (orb.kind != OrbKind::Blue) continue;
        } else if (!anyKind && orb.kind != wanted) {
            continue;
        }
        const double dx = orb.x - px;
        const double dy = orb.y - py;
        const double d2 = dx * dx + dy * dy;
        if (d2 <= best) {
            best = d2;
            out = orb;
            found = true;
        }
    }
    return found;
}

std::string orbName(OrbKind kind) {
    switch (kind) {
        case OrbKind::Yellow: return "YELLOW";
        case OrbKind::Pink: return "PINK";
        case OrbKind::Red: return "RED";
        case OrbKind::Blue: return "DASH";
        case OrbKind::Green: return "GREEN";
        case OrbKind::Black: return "BLACK";
        default: return "ORB";
    }
}

void drawOrbTrajectory(Captured const& c) {
    if (!enabled("physics.orb-trajectory")) return;
    const int radius = std::clamp(iSetting("physics.orb-trajectory", "detection-radius", 120), 16, 600);
    bool anyKind = true;
    OrbKind wanted = OrbKind::Yellow;
    if (!parseOrbFilter(sSetting("physics.orb-trajectory", "orb-type", "All"), anyKind, wanted)) return;
    OrbDef orb;
    if (!findNearestOrb(c.state.x, c.state.y, radius, anyKind, wanted, false, orb)) return;
    const std::size_t horizon = horizonFrom("physics.orb-trajectory", 120);
    TrajectoryCurve curve = orbPathCurve(c.state, c.config, gWorld, horizon, 0);
    if (curve.samples.size() < 2) return;
    const Color col = colorFromName("Yellow", {1.f, 0.9f, 0.24f});
    drawPolyline(curve.polyline, col, 0.85f, 1.7f, LineStyle::Solid, 240);
    const cocos2d::CCPoint orbPos{static_cast<float>(orb.x), static_cast<float>(orb.y)};
    drawCircleLocal(orbPos, static_cast<float>(orb.radius) + 8.f, cf(col, 0.08f), 2.f, cf(col, 0.95f), 24);
    drawLabel(orbName(orb.kind), {orbPos.x, orbPos.y + 18.f}, 0.45f, col, 0.95f, true);
}

void drawDashOrbTrajectory(Captured const& c) {
    if (!enabled("physics.dash-orb-trajectory")) return;
    OrbDef orb;
    if (!findNearestOrb(c.state.x, c.state.y, 320.0, false, OrbKind::Blue, true, orb)) return;
    const std::size_t horizon = horizonFrom("physics.dash-orb-trajectory", 120);
    const std::size_t hold = static_cast<std::size_t>(
        std::clamp(iSetting("physics.dash-orb-trajectory", "hold-ticks", 18), 1, 240));
    const Color col = moduleColor("physics.dash-orb-trajectory", "color", "Magenta");
    auto inputs = pulseInputs(horizon, 0, std::min(hold, horizon));
    TrajectoryCurve curve;
    if (!simulateCurve(c.state, c.config, inputs, horizon, "dash", curve)) return;
    drawPolyline(curve.polyline, col, 0.9f, 1.9f, LineStyle::Solid, 240, true);
    const cocos2d::CCPoint orbPos{static_cast<float>(orb.x), static_cast<float>(orb.y)};
    drawCircleLocal(orbPos, static_cast<float>(orb.radius) + 8.f, cf(col, 0.08f), 2.f, cf(col, 0.95f), 24);
    drawLabel("DASH", {orbPos.x, orbPos.y + 18.f}, 0.45f, col, 0.95f, true);
    if (bSetting("physics.dash-orb-trajectory", "show-endpoint", true) && !curve.samples.empty()) {
        const auto& s = curve.samples.back();
        const cocos2d::CCPoint end{static_cast<float>(s.x), static_cast<float>(s.y)};
        drawMarker(end, col, 5.f, 0.95f, true);
    }
}

void drawGravityTrajectory(Captured const& c) {
    if (!enabled("physics.gravity-trajectory")) return;
    const std::size_t horizon = horizonFrom("physics.gravity-trajectory", 120);
    const std::size_t flipTick = static_cast<std::size_t>(
        std::clamp(iSetting("physics.gravity-trajectory", "flip-tick", 12), 1, 240));
    const Color altCol = moduleColor("physics.gravity-trajectory", "alternate-color", "Purple");
    const Color curCol = colorFromName("Cyan", {0.24f, 0.86f, 1.f});
    auto inputs = genericInputs(horizon, c.config.mode, c.state.holding, 36);
    if (bSetting("physics.gravity-trajectory", "compare-current", true)) {
        auto current = runWithGravityFlip(c.state, c.config, inputs, horizon, horizon + 1, c.config.gravityDir);
        drawCurveSamples(current, curCol, 0.45f, 1.4f, LineStyle::Dashed, 240);
    }
    const int flipped = c.config.gravityDir == 1 ? -1 : 1;
    auto alt = runWithGravityFlip(c.state, c.config, inputs, horizon, flipTick, flipped);
    if (alt.size() < 2) return;
    drawCurveSamples(alt, altCol, 0.9f, 1.9f, LineStyle::Solid, 240, true);
    const std::size_t markerIdx = std::min(flipTick, alt.size() - 1);
    const auto& s = alt[markerIdx];
    const cocos2d::CCPoint pos{static_cast<float>(s.x), static_cast<float>(s.y)};
    drawMarker(pos, altCol, 5.f, 0.95f, true);
    drawLabel("GRAV FLIP", {pos.x, pos.y + 14.f}, 0.45f, altCol, 0.95f, true);
}

void drawWaveTrajectory(Captured const& c) {
    if (!enabled("physics.wave-trajectory")) return;
    const std::size_t segmentTicks = static_cast<std::size_t>(
        std::clamp(iSetting("physics.wave-trajectory", "segment-ticks", 12), 1, 120));
    const bool showRelease = bSetting("physics.wave-trajectory", "show-release", true);
    const Color holdCol = moduleColor("physics.wave-trajectory", "hold-color", "Cyan");
    const Color releaseCol = moduleColor("physics.wave-trajectory", "release-color", "Pink");
    const std::size_t horizon = 240;
    TrajectoryCurve curve = wavePathCurve(c.state, c.config, gWorld, horizon, segmentTicks);
    if (curve.samples.size() < 2) return;
    const std::size_t n = std::min<std::size_t>(curve.samples.size(), 360);
    for (std::size_t i = 1; i < n; ++i) {
        const bool holdSeg = (((i - 1) / segmentTicks) % 2) == 0;
        const Color col = (showRelease && !holdSeg) ? releaseCol : holdCol;
        const auto& a = curve.samples[i - 1];
        const auto& b = curve.samples[i];
        drawLineLocal({static_cast<float>(a.x), static_cast<float>(a.y)},
                      {static_cast<float>(b.x), static_cast<float>(b.y)}, 2.f, cf(col, 0.9f));
    }
    drawCurveStart(curve, holdCol, 0.9f);
}

void drawShipTrajectory(Captured const& c) {
    if (!enabled("physics.ship-trajectory")) return;
    const std::size_t horizon = horizonFrom("physics.ship-trajectory", 120);
    const std::size_t thrust = static_cast<std::size_t>(
        std::clamp(iSetting("physics.ship-trajectory", "thrust-ticks", 24), 1, 240));
    const std::size_t coast = static_cast<std::size_t>(
        std::clamp(iSetting("physics.ship-trajectory", "coast-ticks", 24), 0, 240));
    const Color col = colorFromName("Amber", {1.f, 0.74f, 0.20f});
    TrajectoryCurve curve = shipMomentumCurve(c.state, c.config, gWorld, horizon, thrust, coast);
    if (curve.samples.size() < 2) return;
    drawPolyline(curve.polyline, col, 0.9f, 1.9f, LineStyle::Solid, 240, true);
    if (bSetting("physics.ship-trajectory", "show-momentum", true)) {
        const auto& last = curve.samples.back();
        const cocos2d::CCPoint end{static_cast<float>(last.x), static_cast<float>(last.y)};
        const cocos2d::CCPoint tip{end.x + static_cast<float>(last.vx * 0.12),
                                    end.y + static_cast<float>(last.vy * 0.12)};
        const float len = std::hypot(tip.x - end.x, tip.y - end.y);
        if (len > 3.f) {
            drawArrowLocal(end, tip, 2.f, cf(col, 0.95f), 8.f);
            drawLabel("|v| " + formatFixed(std::hypot(last.vx, last.vy), 0) + " u/s",
                      {tip.x + 30.f, tip.y + 8.f}, 0.45f, col, 0.9f, true);
        }
    }
}

void drawRobotTrajectory(Captured const& c) {
    if (!enabled("physics.robot-trajectory")) return;
    const std::size_t horizon = horizonFrom("physics.robot-trajectory", 120);
    const std::size_t hold = static_cast<std::size_t>(
        std::clamp(iSetting("physics.robot-trajectory", "hold-ticks", 24), 1, 240));
    const Color col = moduleColor("physics.robot-trajectory", "color", "Green");
    PhysicsConfig cfg = c.config;
    cfg.mode = isPlatformerMode(c.config.mode) ? GameMode::PlatformerRobot : GameMode::Robot;
    auto inputs = pulseInputs(horizon, 0, std::min(hold, horizon));
    TrajectoryCurve curve;
    if (!simulateCurve(c.state, cfg, inputs, horizon, "robot", curve)) return;
    drawPolyline(curve.polyline, col, 0.9f, 1.8f, LineStyle::Solid, 240, true);
    if (bSetting("physics.robot-trajectory", "show-apex", true)) {
        std::size_t idx = 0;
        double apexY = 0.0;
        if (findHighestSample(curve.samples, idx, apexY)) {
            const auto& s = curve.samples[idx];
            const cocos2d::CCPoint pos{static_cast<float>(s.x), static_cast<float>(s.y)};
            drawMarker(pos, col, 5.f, 0.95f, true);
            drawLabel("APEX", {pos.x, pos.y + 12.f}, 0.45f, col, 0.9f, true);
        }
    }
}

void drawBallTrajectory(Captured const& c) {
    if (!enabled("physics.ball-trajectory")) return;
    const std::size_t horizon = horizonFrom("physics.ball-trajectory", 120);
    const std::size_t flipTick = static_cast<std::size_t>(
        std::clamp(iSetting("physics.ball-trajectory", "flip-tick", 6), 1, 240));
    const Color col = moduleColor("physics.ball-trajectory", "color", "Orange");
    PhysicsConfig cfg = c.config;
    cfg.mode = GameMode::Ball;
    auto inputs = makeInputs(horizon, false);
    const int flipped = cfg.gravityDir == 1 ? -1 : 1;
    if (bSetting("physics.ball-trajectory", "show-both-gravities", false)) {
        auto plain = runWithGravityFlip(c.state, cfg, inputs, horizon, horizon + 1, cfg.gravityDir);
        drawCurveSamples(plain, col, 0.45f, 1.5f, LineStyle::Dashed, 240);
    }
    auto alt = runWithGravityFlip(c.state, cfg, inputs, horizon, flipTick, flipped);
    if (alt.size() < 2) return;
    drawCurveSamples(alt, col, 0.9f, 1.8f, LineStyle::Solid, 240, true);
    const std::size_t markerIdx = std::min(flipTick, alt.size() - 1);
    const auto& s = alt[markerIdx];
    const cocos2d::CCPoint pos{static_cast<float>(s.x), static_cast<float>(s.y)};
    drawMarker(pos, col, 5.f, 0.95f, true);
    drawLabel("FLIP", {pos.x, pos.y + 14.f}, 0.45f, col, 0.95f, true);
}

void drawSpiderDestination(Captured const& c) {
    if (!enabled("physics.spider-destination")) return;
    const double range = static_cast<double>(
        std::clamp(iSetting("physics.spider-destination", "teleport-range", 480), 32, 2400));
    const Color col = moduleColor("physics.spider-destination", "color", "Purple");
    bool found = false;
    double bestDist = range + 1.0;
    double snapX = 0.0;
    double snapY = 0.0;
    double surfaceX0 = 0.0;
    double surfaceX1 = 0.0;
    for (auto const& box : gWorld.solids) {
        const double sx = std::clamp(c.state.x, box.x, box.x + box.w);
        const double candidates[2] = {box.y + box.h, box.y};
        for (double sy : candidates) {
            const double d = std::hypot(sx - c.state.x, sy - c.state.y);
            if (d < 4.0 || d > range || d >= bestDist) continue;
            bestDist = d;
            snapX = sx;
            snapY = sy;
            surfaceX0 = box.x;
            surfaceX1 = box.x + box.w;
            found = true;
        }
    }
    if (!found) return;
    const cocos2d::CCPoint from{static_cast<float>(c.state.x), static_cast<float>(c.state.y)};
    const cocos2d::CCPoint to{static_cast<float>(snapX), static_cast<float>(snapY)};
    if (bSetting("physics.spider-destination", "show-line", true)) {
        drawDashedLineLocal(from, to, 1.8f, cf(col, 0.9f), 8.f, 5.f);
    }
    if (bSetting("physics.spider-destination", "show-surface", true)) {
        drawLineLocal({static_cast<float>(surfaceX0), to.y}, {static_cast<float>(surfaceX1), to.y}, 3.f,
                      cf(col, 0.85f));
    }
    drawMarker(to, col, 6.f, 0.95f, true);
    drawLabel("SNAP " + formatFixed(bestDist, 0) + "px", {to.x, to.y + 14.f}, 0.45f, col, 0.95f, true);
}

void drawSwingTrajectory(Captured const& c) {
    if (!enabled("physics.swing-trajectory")) return;
    const std::size_t horizon = horizonFrom("physics.swing-trajectory", 120);
    const std::size_t toggleTick = static_cast<std::size_t>(
        std::clamp(iSetting("physics.swing-trajectory", "toggle-tick", 24), 1, 240));
    const bool assumeHeld = bSetting("physics.swing-trajectory", "assume-held", true);
    PhysicsConfig cfg = c.config;
    cfg.mode = isPlatformerMode(c.config.mode) ? GameMode::PlatformerSwing : GameMode::Swing;
    std::vector<bool> inputs(horizon, false);
    for (std::size_t i = 0; i < horizon; ++i) {
        const bool before = i < toggleTick;
        inputs[i] = before ? assumeHeld : !assumeHeld;
    }
    const Color col = colorFromName("White", {1.f, 1.f, 1.f});
    TrajectoryCurve curve;
    if (!simulateCurve(c.state, cfg, inputs, horizon, "swing", curve)) return;
    drawPolyline(curve.polyline, col, 0.9f, 1.8f, LineStyle::Solid, 240, true);
    if (bSetting("physics.swing-trajectory", "show-toggle", true) && !curve.samples.empty()) {
        const std::size_t idx = std::min(toggleTick, curve.samples.size() - 1);
        const auto& s = curve.samples[idx];
        const cocos2d::CCPoint pos{static_cast<float>(s.x), static_cast<float>(s.y)};
        drawMarker(pos, col, 5.f, 0.95f, true);
        drawLabel("TOGGLE", {pos.x, pos.y + 14.f}, 0.45f, col, 0.95f, true);
    }
}

void drawPlatformerTrajectory(Captured const& c) {
    if (!enabled("physics.platformer-trajectory")) return;
    const std::size_t horizon = horizonFrom("physics.platformer-trajectory", 120);
    const std::size_t press = static_cast<std::size_t>(
        std::clamp(iSetting("physics.platformer-trajectory", "press-ticks", 8), 1, 120));
    const bool includeRun = bSetting("physics.platformer-trajectory", "include-run", true);
    const Color col = moduleColor("physics.platformer-trajectory", "color", "Green");
    PhysicsConfig cfg = c.config;
    cfg.mode = GameMode::PlatformerCube;
    const std::size_t runPrefix = includeRun ? 12 : 0;
    std::vector<bool> inputs(horizon, false);
    for (std::size_t i = runPrefix; i < horizon && i < runPrefix + press; ++i) inputs[i] = true;
    TrajectoryCurve curve;
    if (!simulateCurve(c.state, cfg, inputs, horizon, "platformer", curve)) return;
    drawPolyline(curve.polyline, col, 0.9f, 1.8f, LineStyle::Solid, 240, true);
    drawCurveStart(curve, col, 0.9f);
}

void drawAlternativeOutcome(Captured const& c) {
    if (!enabled("physics.alternative-outcome")) return;
    const std::size_t horizon = horizonFrom("physics.alternative-outcome", 120);
    const int branches = std::clamp(iSetting("physics.alternative-outcome", "branches", 4), 2, 8);
    const std::string strategy = sSetting("physics.alternative-outcome", "strategy", "Mixed");
    const bool highlightBest = bSetting("physics.alternative-outcome", "highlight-best", true);
    static const Color kPalette[] = {
        {0.24f, 0.86f, 1.f}, {1.f, 0.59f, 0.16f}, {1.f, 0.35f, 0.85f}, {0.31f, 0.86f, 0.39f},
        {1.f, 0.90f, 0.24f}, {0.67f, 0.35f, 1.f}, {0.27f, 0.51f, 1.f}, {1.f, 0.43f, 0.78f}
    };
    struct Branch {
        TrajectoryCurve curve;
        Color color;
        double finalX = 0.0;
        bool dead = false;
    };
    std::vector<Branch> results;
    results.reserve(static_cast<std::size_t>(branches));
    for (int i = 0; i < branches; ++i) {
        std::vector<bool> inputs(horizon, false);
        const std::size_t idx = static_cast<std::size_t>(i);
        if (strategy == "Hold Longer") {
            const std::size_t hold = std::min(horizon, 12 + idx * static_cast<std::size_t>(horizon / (branches + 1)));
            for (std::size_t t = 0; t < hold; ++t) inputs[t] = true;
        } else if (strategy == "Release Earlier") {
            const std::size_t hold = std::max<std::size_t>(4, static_cast<std::size_t>(branches - i) * 12);
            for (std::size_t t = 0; t < horizon && t < hold; ++t) inputs[t] = true;
        } else if (strategy == "Delay Press") {
            const std::size_t delay = std::min<std::size_t>(horizon, idx * 8);
            for (std::size_t t = delay; t < horizon && t < delay + 24; ++t) inputs[t] = true;
        } else {
            if (idx % 2 == 0) {
                const std::size_t hold = std::min(horizon, 16 + idx * 10);
                for (std::size_t t = 0; t < hold; ++t) inputs[t] = true;
            } else {
                const std::size_t delay = std::min<std::size_t>(horizon, idx * 4);
                const std::size_t hold = std::min<std::size_t>(horizon - delay, 24 + idx * 6);
                for (std::size_t t = delay; t < delay + hold; ++t) inputs[t] = true;
            }
        }
        TrajectoryCurve curve;
        if (!simulateCurve(c.state, c.config, inputs, horizon, "branch", curve)) continue;
        Branch b;
        b.color = kPalette[idx % 8];
        b.finalX = curve.polyline.empty() ? c.state.x : curve.polyline.back().x;
        b.dead = !curve.samples.empty() && curve.samples.back().dead;
        b.curve = std::move(curve);
        results.push_back(std::move(b));
    }
    if (results.empty()) return;
    std::size_t bestIdx = 0;
    for (std::size_t i = 1; i < results.size(); ++i) {
        if (results[i].finalX > results[bestIdx].finalX) bestIdx = i;
    }
    for (std::size_t i = 0; i < results.size(); ++i) {
        const bool isBest = highlightBest && i == bestIdx;
        const float alpha = isBest ? 0.95f : 0.5f;
        const float width = isBest ? 2.6f : 1.4f;
        drawPolyline(results[i].curve.polyline, results[i].color, alpha, width,
                     isBest ? LineStyle::Solid : LineStyle::Dashed, 200);
        if (isBest && !results[i].curve.polyline.empty()) {
            const auto& end = results[i].curve.polyline.back();
            const cocos2d::CCPoint pos{static_cast<float>(end.x), static_cast<float>(end.y)};
            drawMarker(pos, results[i].color, 6.f, 0.95f, true);
            drawLabel("BEST #" + std::to_string(i + 1) + " " +
                          formatSigned(results[i].finalX - c.state.x, 0) + "px",
                      {pos.x, pos.y + 14.f}, 0.45f, results[i].color, 0.95f, true);
        }
        if (results[i].dead && !results[i].curve.polyline.empty()) {
            const auto& end = results[i].curve.polyline.back();
            drawCross({static_cast<float>(end.x), static_cast<float>(end.y)}, results[i].color, 4.f, alpha,
                      1.6f);
        }
    }
}

// ---------------------------------------------------------------------------
// Prediction markers and live readouts
// ---------------------------------------------------------------------------

void drawCollisionPrediction(Captured const& c) {
    if (!enabled("physics.collision-prediction")) return;
    const std::size_t horizon = static_cast<std::size_t>(
        std::clamp(iSetting("physics.collision-prediction", "lookahead-ticks", 180), 1, 1200));
    const bool includeHazards = bSetting("physics.collision-prediction", "include-hazards", true);
    const bool includeSolids = bSetting("physics.collision-prediction", "include-solids", true);
    const float markerSize = static_cast<float>(
        std::clamp(fSetting("physics.collision-prediction", "marker-size", 5.0), 1.0, 24.0));
    auto inputs = genericInputs(horizon, c.config.mode, c.state.holding, 36);
    TrajectoryCurve curve;
    if (!simulateCurve(c.state, c.config, inputs, horizon, "collision", curve)) return;
    bool found = false;
    bool hazardHit = false;
    std::uint64_t hitTick = 0;
    double hitX = 0.0;
    double hitY = 0.0;
    for (std::size_t i = 1; i < curve.samples.size(); ++i) {
        const auto& s = curve.samples[i];
        bool isHazard = false;
        bool isSolid = false;
        if (includeHazards && (s.dead || pointInAnyHazard(s.x, s.y))) isHazard = true;
        if (!isHazard && includeSolids) {
            if (s.collided && !s.grounded) isSolid = true;
            if (s.grounded && !curve.samples[i - 1].grounded) isSolid = true;
        }
        if (isHazard || isSolid) {
            found = true;
            hazardHit = isHazard;
            hitTick = s.tick;
            hitX = s.x;
            hitY = s.y;
            break;
        }
    }
    if (!found) return;
    const Color hazardCol = colorFromName("Red", {1.f, 0.24f, 0.24f});
    const Color solidCol = colorFromName("Yellow", {1.f, 0.90f, 0.24f});
    const Color col = hazardHit ? hazardCol : solidCol;
    const cocos2d::CCPoint pos{static_cast<float>(hitX), static_cast<float>(hitY)};
    drawCircleLocal(pos, markerSize + 2.f, cf(col, 0.2f), 2.f, cf(col, 0.95f), 20);
    drawCross(pos, col, markerSize, 0.95f, 2.f);
    const std::uint64_t offset = hitTick >= c.state.tick ? hitTick - c.state.tick : 0;
    drawLabel(std::string(hazardHit ? "HAZARD" : "SOLID") + " +" + std::to_string(offset) + "t",
              {pos.x, pos.y + markerSize + 10.f}, 0.45f, col, 0.95f, true);
}

void drawLandingPosition(Captured const& c) {
    if (!enabled("physics.landing-position")) return;
    const std::size_t horizon = static_cast<std::size_t>(
        std::clamp(iSetting("physics.landing-position", "lookahead-ticks", 180), 1, 1200));
    auto inputs = makeInputs(horizon, false);
    if (c.state.grounded) {
        const std::size_t hop = std::min<std::size_t>(horizon, 18);
        for (std::size_t i = 0; i < hop; ++i) inputs[i] = true;
    }
    TrajectoryCurve curve;
    if (!simulateCurve(c.state, c.config, inputs, horizon, "landing", curve)) return;
    std::size_t landIdx = 0;
    if (!findLanding(curve.samples, landIdx, true)) return;
    const auto& land = curve.samples[landIdx];
    const cocos2d::CCPoint pos{static_cast<float>(land.x), static_cast<float>(land.y)};
    const Color col = colorFromName("Green", {0.31f, 0.86f, 0.39f});
    drawMarker(pos, col, 6.f, 0.95f, true);
    const double dx = land.x - c.state.x;
    const double dy = land.y - c.state.y;
    std::string text = "LAND";
    if (bSetting("physics.landing-position", "show-label", true)) {
        text += " " + formatSigned(dx, 0) + "px";
    }
    if (bSetting("physics.landing-position", "show-height", false)) {
        text += " h" + formatSigned(dy, 0);
    }
    if (text != "LAND") drawLabel(text, {pos.x, pos.y + 14.f}, 0.45f, col, 0.95f, true);
}

void drawJumpDistance(Captured const& c) {
    if (!enabled("physics.jump-distance")) return;
    const int units = [] (std::string const& s) {
        if (s == "Pixels") return 1;
        if (s == "Both") return 2;
        return 0;
    }(sSetting("physics.jump-distance", "units", "Blocks"));
    const double blockSize = std::clamp(fSetting("physics.jump-distance", "block-size", 30.0), 10.0, 100.0);
    const bool showArc = bSetting("physics.jump-distance", "show-arc", true);
    PhysicsConfig cfg = c.config;
    cfg.mode = GameMode::Cube;
    const std::size_t horizon = 240;
    auto inputs = pulseInputs(horizon, 0, 24);
    TrajectoryCurve curve;
    if (!simulateCurve(c.state, cfg, inputs, horizon, "jumpdist", curve)) return;
    if (showArc) drawPolyline(curve.polyline, colorFromName("Green", {0.31f, 0.86f, 0.39f}), 0.75f, 1.6f,
                              LineStyle::Dashed, 240);
    std::size_t landIdx = 0;
    if (!findLanding(curve.samples, landIdx, true)) return;
    const auto& land = curve.samples[landIdx];
    const double dist = land.x - c.state.x;
    const cocos2d::CCPoint pos{static_cast<float>(land.x), static_cast<float>(land.y)};
    const Color col = colorFromName("Green", {0.31f, 0.86f, 0.39f});
    drawMarker(pos, col, 5.f, 0.95f, true);
    drawLabel("JUMP " + unitDistance(dist, units, blockSize), {pos.x, pos.y + 14.f}, 0.5f, col, 0.95f,
              true);
}

void drawMaxJumpHeight(Captured const& c) {
    if (!enabled("physics.max-jump-height")) return;
    const int units = [] (std::string const& s) {
        if (s == "Pixels") return 1;
        if (s == "Both") return 2;
        return 0;
    }(sSetting("physics.max-jump-height", "units", "Blocks"));
    const double blockSize = std::clamp(fSetting("physics.max-jump-height", "block-size", 30.0), 10.0, 100.0);
    PhysicsConfig cfg = c.config;
    cfg.mode = GameMode::Cube;
    const std::size_t horizon = 180;
    auto inputs = makeInputs(horizon, true);
    TrajectoryCurve curve;
    if (!simulateCurve(c.state, cfg, inputs, horizon, "maxjump", curve)) return;
    std::size_t apexIdx = 0;
    double apexY = 0.0;
    if (!findHighestSample(curve.samples, apexIdx, apexY)) return;
    const auto& s = curve.samples[apexIdx];
    const double height = std::max(0.0, apexY - c.state.y);
    const Color col = colorFromName("Green", {0.31f, 0.86f, 0.39f});
    if (bSetting("physics.max-jump-height", "show-apex-marker", true)) {
        const cocos2d::CCPoint pos{static_cast<float>(s.x), static_cast<float>(s.y)};
        drawMarker(pos, col, 6.f, 0.95f, true);
        drawLineLocal({static_cast<float>(c.state.x), static_cast<float>(c.state.y)},
                      {static_cast<float>(s.x), static_cast<float>(s.y)}, 1.4f, cf(col, 0.8f));
        drawLabel("MAX " + unitDistance(height, units, blockSize), {pos.x, pos.y + 14.f}, 0.5f, col,
                  0.95f, true);
    }
}

void drawVelocityVector(Captured const& c) {
    if (!enabled("physics.velocity-vector")) return;
    const double scale = std::clamp(fSetting("physics.velocity-vector", "scale", 0.25), 0.01, 2.0);
    const bool showComponents = bSetting("physics.velocity-vector", "show-components", true);
    const bool showMagnitude = bSetting("physics.velocity-vector", "show-magnitude", true);
    const cocos2d::CCPoint origin{static_cast<float>(c.state.x), static_cast<float>(c.state.y)};
    const cocos2d::CCPoint tip{origin.x + static_cast<float>(c.state.vx * scale),
                               origin.y + static_cast<float>(c.state.vy * scale)};
    const Color col = colorFromName("Cyan", {0.24f, 0.86f, 1.f});
    const float speed = static_cast<float>(std::hypot(c.state.vx, c.state.vy));
    if (speed > 0.5f) {
        drawArrowLocal(origin, tip, 2.4f, cf(col, 0.95f), 10.f);
    }
    const Color compCol = colorFromName("Yellow", {1.f, 0.90f, 0.24f});
    if (showComponents) {
        const cocos2d::CCPoint xTip{tip.x, origin.y};
        const cocos2d::CCPoint yTip{origin.x, tip.y};
        drawDashedLineLocal(origin, xTip, 1.4f, cf(compCol, 0.75f), 5.f, 4.f);
        drawDashedLineLocal(xTip, tip, 1.4f, cf(compCol, 0.75f), 5.f, 4.f);
        drawDashedLineLocal(origin, yTip, 1.4f, cf(compCol, 0.55f), 5.f, 4.f);
        drawLabel("vx " + formatSigned(c.state.vx, 0), {xTip.x, xTip.y - 10.f}, 0.42f, compCol, 0.9f, true);
        drawLabel("vy " + formatSigned(c.state.vy, 0), {yTip.x + 28.f, yTip.y}, 0.42f, compCol, 0.9f, true);
    }
    if (showMagnitude && speed > 0.5f) {
        drawLabel("|v| " + formatFixed(speed, 0) + " px/s", {tip.x + 26.f, tip.y + 12.f}, 0.5f, col, 0.95f,
                  true);
    }
}

void updateMomentum(Captured const& c, double now) {
    if (!enabled("physics.momentum")) return;
    const int hz = std::clamp(iSetting("physics.momentum", "update-hz", 60), 1, 240);
    const double interval = 1.0 / static_cast<double>(hz);
    if (gLastMomentumUpdate >= 0.0 && now - gLastMomentumUpdate < interval && !gMomentumText.empty()) return;
    gLastMomentumUpdate = now;
    const std::string units = sSetting("physics.momentum", "units", "Pixels/Tick");
    const double speed = std::hypot(c.state.vx, c.state.vy);
    double value = speed;
    const char* suffix = "px/t";
    if (units == "Pixels/Second") {
        value = speed;
        suffix = "px/s";
    } else if (units == "Blocks/Second") {
        value = speed / 30.0;
        suffix = "b/s";
    } else {
        value = speed / static_cast<double>(kSimulationTickHz);
        suffix = "px/t";
    }
    std::string text = "MOMENTUM " + formatFixed(value, 2) + " " + suffix;
    if (bSetting("physics.momentum", "show-direction", true) && speed > 0.5) {
        const double deg = std::atan2(c.state.vy, c.state.vx) * 180.0 / 3.14159265358979323846;
        text += "  dir " + formatSigned(deg, 0) + "deg";
    }
    gMomentumText = std::move(text);
}

void drawTickInspector() {
    if (!enabled("physics.tick-inspector")) return;
    const int window = std::clamp(iSetting("physics.tick-inspector", "tick-window", 8), 1, 64);
    const bool showPos = bSetting("physics.tick-inspector", "show-position", true);
    const bool showVel = bSetting("physics.tick-inspector", "show-velocity", true);
    const bool showFlags = bSetting("physics.tick-inspector", "show-flags", true);
    const Color col = colorFromName("White", {1.f, 1.f, 1.f});
    if (gHistory.empty()) {
        drawPanelLine("TICK INSPECTOR: no samples", col, 0.8f);
        return;
    }
    const int available = static_cast<int>(gHistory.size());
    const int count = std::min(window, std::min(available, 8));
    for (int i = 0; i < count; ++i) {
        const LiveSample& s = gHistory[gHistory.size() - 1 - static_cast<std::size_t>(i)];
        std::string line = "t" + std::to_string(s.tick);
        if (showPos) {
            line += " x=" + formatFixed(s.x, 1) + " y=" + formatFixed(s.y, 1);
        }
        if (showVel) {
            line += " vx=" + formatFixed(s.vx, 1) + " vy=" + formatFixed(s.vy, 1);
        }
        if (showFlags) {
            line += " [";
            line += s.grounded ? "G" : "-";
            line += s.holding ? "H" : "-";
            line += s.dead ? "D" : "-";
            line += "]";
        }
        drawPanelLine(line, col, i == 0 ? 0.95f : 0.7f, 0.45f);
    }
    if (available > count) {
        drawPanelLine("showing last " + std::to_string(count) + " of " + std::to_string(available),
                      colorFromName("Yellow", {1.f, 0.9f, 0.24f}), 0.75f, 0.42f);
    }
}

void updateSnapshots(Captured const& c) {
    if (!enabled("physics.snapshot")) return;
    const int cap = std::clamp(iSetting("physics.snapshot", "capacity", 720), 30, 3600);
    const int memMb = std::clamp(iSetting("physics.snapshot", "memory-mb", 16), 1, 128);
    const std::size_t memBytes = static_cast<std::size_t>(memMb) * 1024u * 1024u;
    if (!gSnapRing || gSnapRingCap != static_cast<std::size_t>(cap) || gSnapRingMem != memBytes) {
        gSnapRing = std::make_unique<PhysicsSnapshotRing>(static_cast<std::size_t>(cap), memBytes);
        gSnapRingCap = static_cast<std::size_t>(cap);
        gSnapRingMem = memBytes;
        gSnapInit = false;
        gSnapLastTick = 0;
        gSnapLastGrounded = c.state.grounded;
    }
    const bool autoCapture = bSetting("physics.snapshot", "auto-capture", false);
    const int interval = std::clamp(iSetting("physics.snapshot", "interval", 1), 1, 240);
    bool shouldPush = false;
    if (!gSnapInit) {
        shouldPush = true;
    } else if (autoCapture) {
        shouldPush = gLiveTick >= gSnapLastTick &&
                     (gLiveTick - gSnapLastTick) >= static_cast<std::uint64_t>(interval);
    } else {
        shouldPush = gSnapLastGrounded != c.state.grounded;
    }
    if (shouldPush && gSnapRing) {
        PhysicsState s = c.state;
        s.tick = gLiveTick;
        gSnapRing->push(s);
        gSnapLastTick = gLiveTick;
    }
    gSnapLastGrounded = c.state.grounded;
    gSnapInit = true;
}

void drawSnapshotStatus(Captured const& c) {
    if (!enabled("physics.snapshot")) return;
    if (!gSnapRing) return;
    const std::uint64_t latestTick = gSnapRing->latest().has_value() ? gSnapRing->latest()->tick : c.state.tick;
    drawPanelLine("SNAPSHOT " + std::to_string(gSnapRing->size()) + "/" +
                      std::to_string(gSnapRing->capacity()) + " | latest t" +
                      std::to_string(latestTick),
                  colorFromName("Cyan", {0.24f, 0.86f, 1.f}), 0.85f, 0.5f);
}

void drawComparison(Captured const& c) {
    if (!enabled("physics.comparison")) return;
    const std::size_t horizon = static_cast<std::size_t>(
        std::clamp(iSetting("physics.comparison", "lookahead-ticks", 240), 1, 1200));
    const std::string metric = sSetting("physics.comparison", "metric", "All");
    const bool showOverlay = bSetting("physics.comparison", "show-overlay", true);
    auto inputsA = makeInputs(horizon, true);
    auto inputsB = makeInputs(horizon, false);
    TrajectoryCurve a;
    TrajectoryCurve b;
    const bool okA = simulateCurve(c.state, c.config, inputsA, horizon, "hold", a);
    const bool okB = simulateCurve(c.state, c.config, inputsB, horizon, "release", b);
    if (!okA && !okB) return;
    const Color colA = colorFromName("Cyan", {0.24f, 0.86f, 1.f});
    const Color colB = colorFromName("Orange", {1.f, 0.59f, 0.16f});
    if (showOverlay) {
        if (okA) drawPolyline(a.polyline, colA, 0.8f, 1.7f, LineStyle::Solid, 240);
        if (okB) drawPolyline(b.polyline, colB, 0.8f, 1.7f, LineStyle::Dashed, 240);
    }
    const std::size_t n = std::min(a.samples.size(), b.samples.size());
    double maxDiv = 0.0;
    double sumDiv = 0.0;
    std::size_t divCount = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double d = std::hypot(a.samples[i].x - b.samples[i].x, a.samples[i].y - b.samples[i].y);
        maxDiv = std::max(maxDiv, d);
        sumDiv += d;
        ++divCount;
    }
    const double avgDiv = divCount > 0 ? sumDiv / static_cast<double>(divCount) : 0.0;
    auto landingX = [&](TrajectoryCurve const& curve) -> double {
        std::size_t idx = 0;
        if (!curve.samples.empty() && findLanding(curve.samples, idx, false)) return curve.samples[idx].x;
        return curve.polyline.empty() ? c.state.x : curve.polyline.back().x;
    };
    auto survivalTicks = [&](TrajectoryCurve const& curve) -> std::size_t {
        for (std::size_t i = 0; i < curve.samples.size(); ++i) {
            if (curve.samples[i].dead) return i;
        }
        return curve.samples.size();
    };
    const Color white = colorFromName("White", {1.f, 1.f, 1.f});
    if (metric == "Path Divergence" || metric == "All") {
        drawPanelLine("DIVERGENCE avg " + formatFixed(avgDiv, 1) + "px max " + formatFixed(maxDiv, 1) + "px",
                      white, 0.85f, 0.5f);
    }
    if (metric == "Landing Delta" || metric == "All") {
        drawPanelLine("LANDING delta " + formatSigned(landingX(a) - landingX(b), 1) + "px", white, 0.85f,
                      0.5f);
    }
    if (metric == "Survival Time" || metric == "All") {
        drawPanelLine("SURVIVE A " + std::to_string(survivalTicks(a)) + "t vs B " +
                          std::to_string(survivalTicks(b)) + "t",
                      white, 0.85f, 0.5f);
    }
}

void drawTimeline(Captured const& c) {
    if (!enabled("physics.timeline")) return;
    const int window = std::clamp(iSetting("physics.timeline", "window-ticks", 240), 30, 2400);
    const bool showEvents = bSetting("physics.timeline", "show-events", true);
    const std::string markers = sSetting("physics.timeline", "markers", "All");
    const bool showInputs = markers == "Inputs Only" || markers == "All";
    const bool showCollisions = markers == "Collisions & Hazards" || markers == "All";
    const float width = 240.f;
    const float baseX = static_cast<float>(c.state.x) - width * 0.5f;
    const float baseY = static_cast<float>(c.state.y) - 150.f;
    const Color lineCol = colorFromName("White", {1.f, 1.f, 1.f});
    drawLineLocal({baseX, baseY}, {baseX + width, baseY}, 1.4f, cf(lineCol, 0.55f));
    drawLineLocal({baseX + width, baseY - 5.f}, {baseX + width, baseY + 5.f}, 1.8f, cf(lineCol, 0.9f));
    if (showEvents && !gHistory.empty()) {
        const Color inputCol = colorFromName("Yellow", {1.f, 0.90f, 0.24f});
        const Color collCol = colorFromName("Cyan", {0.24f, 0.86f, 1.f});
        const Color deathCol = colorFromName("Red", {1.f, 0.24f, 0.24f});
        for (auto const& s : gHistory) {
            if (gLiveTick < s.tick) continue;
            const std::uint64_t age = gLiveTick - s.tick;
            if (age > static_cast<std::uint64_t>(window)) continue;
            const float u = 1.f - static_cast<float>(static_cast<double>(age) / static_cast<double>(window));
            const float x = baseX + std::clamp(u, 0.f, 1.f) * width;
            if (showInputs && s.jumped) {
                drawLineLocal({x, baseY}, {x, baseY + 9.f}, 2.f, cf(inputCol, 0.95f));
                drawDotLocal({x, baseY + 9.f}, 2.4f, cf(inputCol, 0.95f));
            }
            if (showCollisions && s.landed) {
                drawLineLocal({x, baseY}, {x, baseY - 7.f}, 1.8f, cf(collCol, 0.9f));
            }
            if (showCollisions && s.dead) {
                drawCross({x, baseY}, deathCol, 3.5f, 0.95f, 1.8f);
            }
        }
    }
    drawLabel("TIMELINE " + std::to_string(window) + "t | now " + std::to_string(gLiveTick),
              {baseX + width * 0.5f, baseY - 12.f}, 0.44f, lineCol, 0.8f, true);
}

// ---------------------------------------------------------------------------
// Analyzer-backed modules (sampled timing probes)
// ---------------------------------------------------------------------------

bool analyzerNeeded() {
    return enabled("physics.frame-analyzer") || enabled("physics.earliest-input") ||
           enabled("physics.latest-input") || enabled("physics.valid-input-window") ||
           enabled("physics.valid-release-window") || enabled("physics.hold-duration-window") ||
           enabled("physics.difficulty-heatmap") || enabled("physics.precision-counter");
}

constexpr std::size_t kProbeHorizon = 48;
// Live simulation runs on the render thread; keep sampled probes bounded even
// when the user leaves sample-cap at "no cap".
constexpr std::size_t kLiveSampleCeiling = 96;

bool probePulse(Captured const& c, int offset, int pulseTicks, bool holdTillEnd) {
    PhysicsSimulator sim;
    if (!sim.reset(c.state, c.config, gWorld)) return false;
    const bool flying = isFlyingMode(c.config.mode);
    const std::size_t start = static_cast<std::size_t>(std::max(0, offset));
    const std::size_t pulse = pulseTicks > 0 ? static_cast<std::size_t>(pulseTicks) : 0;
    for (std::size_t t = 0; t < kProbeHorizon; ++t) {
        bool input = flying;
        if (holdTillEnd) {
            if (t >= start) input = true;
        } else if (t >= start && (pulse == 0 || t < start + pulse)) {
            input = true;
        }
        sim.step(input);
        const PhysicsState& s = sim.state();
        if (s.dead) return false;
        if (s.completed) return true;
    }
    return true;
}

bool probeHold(Captured const& c, int holdTicks) {
    PhysicsSimulator sim;
    if (!sim.reset(c.state, c.config, gWorld)) return false;
    const bool flying = isFlyingMode(c.config.mode);
    const std::size_t hold = static_cast<std::size_t>(std::max(0, holdTicks));
    for (std::size_t t = 0; t < kProbeHorizon; ++t) {
        const bool input = flying || t < hold;
        sim.step(input);
        const PhysicsState& s = sim.state();
        if (s.dead) return false;
        if (s.completed) return true;
    }
    return true;
}

void refreshAnalyzer(Captured const& c, double now) {
    if (!analyzerNeeded()) return;
    if (gAnalyzer.have && gAnalyzer.lastTime >= 0.0 && now - gAnalyzer.lastTime < 0.5) return;
    gAnalyzer.lastTime = now;

    const std::string basis = sSetting("physics.frame-analyzer", "conditions", "Current Inputs");
    int pulseTicks = 12;
    bool holdTillEnd = false;
    std::string conditions;
    if (basis == "Hold Window") {
        holdTillEnd = true;
        conditions = "Simulated survival probe (continuous hold)";
    } else if (basis == "Custom Evaluator") {
        pulseTicks = 24;
        conditions = "Built-in survival probe (custom evaluator unavailable)";
    } else {
        pulseTicks = 12;
        conditions = "Simulated survival probe (single input pulse)";
    }

    const int radius = std::clamp(iSetting("physics.frame-analyzer", "max-radius-ticks", 240), 1, 600);
    const int capInt = std::clamp(iSetting("physics.frame-analyzer", "sample-cap", 0), 0, 100000);
    std::size_t cap = capInt > 0 ? static_cast<std::size_t>(capInt) : kLiveSampleCeiling;
    if (cap > kLiveSampleCeiling * 2) cap = kLiveSampleCeiling * 2;
    if (capInt == 0) {
        conditions += " (live cap " + std::to_string(kLiveSampleCeiling) + ")";
    }
    FrameAnalyzer analyzer;
    const FrameAnalyzer::Evaluator evaluator = [&](std::uint32_t tick) {
        const int offset = static_cast<int>(tick) - static_cast<int>(kAnalyzerCenter);
        return probePulse(c, offset, pulseTicks, holdTillEnd);
    };
    gAnalyzer.result = analyzer.analyzeWindow(kAnalyzerCenter, radius, evaluator, conditions, cap);
    gAnalyzer.have = true;

    if (enabled("physics.hold-duration-window")) {
        int minHold = std::clamp(iSetting("physics.hold-duration-window", "min-hold", 6), 1, 240);
        int maxHold = std::clamp(iSetting("physics.hold-duration-window", "max-hold", 120), 1, 240);
        if (minHold > maxHold) std::swap(minHold, maxHold);
        gAnalyzer.haveHold = false;
        gAnalyzer.holdMin = 0;
        gAnalyzer.holdMax = 0;
        for (int h = minHold; h <= maxHold; ++h) {
            if (!probeHold(c, h)) continue;
            if (!gAnalyzer.haveHold) {
                gAnalyzer.holdMin = h;
                gAnalyzer.haveHold = true;
            }
            gAnalyzer.holdMax = h;
        }
    }

    if (enabled("physics.difficulty-heatmap")) {
        const int bucketMs = std::clamp(iSetting("physics.difficulty-heatmap", "bucket-ms", 25), 5, 250);
        const int bucketTicks = std::max(
            1, static_cast<int>(std::lround(static_cast<double>(bucketMs) * kSimulationTickHz / 1000.0)));
        const int sweepRadius = std::min(radius, 360);
        const int bucketCount = std::clamp((2 * sweepRadius) / bucketTicks + 1, 1, 64);
        gAnalyzer.heat.clear();
        gAnalyzer.heatBucketMs = bucketMs;
        for (int b = 0; b < bucketCount; ++b) {
            const int startOffset = -sweepRadius + b * bucketTicks;
            int valid = 0;
            int tested = 0;
            for (int k = 0; k < 3; ++k) {
                int offset = startOffset + (bucketTicks * k) / 3;
                offset = std::clamp(offset, -sweepRadius, sweepRadius);
                if (probePulse(c, offset, pulseTicks, holdTillEnd)) ++valid;
                ++tested;
            }
            gAnalyzer.heat.push_back(tested > 0 ? static_cast<double>(valid) / static_cast<double>(tested) : 0.0);
        }
        gAnalyzer.haveHeat = !gAnalyzer.heat.empty();
    }

    if (enabled("physics.precision-counter") && gAnalyzer.result.valid()) {
        const int threshold = std::clamp(iSetting("physics.precision-counter", "threshold-ms", 8), 1, 250);
        ++gPrecisionSamples;
        if (gAnalyzer.result.windowMs <= static_cast<double>(threshold)) ++gPrecisionHits;
    }
}

double ticksMs(int ticks) { return static_cast<double>(ticks) * 1000.0 / kSimulationTickHz; }

void drawFrameAnalyzer() {
    if (!enabled("physics.frame-analyzer")) return;
    const Color col = colorFromName("White", {1.f, 1.f, 1.f});
    const Color warn = colorFromName("Yellow", {1.f, 0.9f, 0.24f});
    if (!gAnalyzer.have || !gAnalyzer.result.valid()) {
        drawPanelLine("FRAME ANALYZER no valid window", warn, 0.85f, 0.5f);
        return;
    }
    const TimingWindowResult& r = gAnalyzer.result;
    const int e = static_cast<int>(r.earliestTick) - static_cast<int>(kAnalyzerCenter);
    const int l = static_cast<int>(r.latestTick) - static_cast<int>(kAnalyzerCenter);
    drawPanelLine("WINDOW t" + formatSigned(static_cast<double>(e), 0) + ".." +
                      formatSigned(static_cast<double>(l), 0) + " (" + std::to_string(r.windowTicks) + "t / " +
                      formatFixed(r.windowMs, 2) + "ms)",
                  col, 0.9f, 0.5f);
    if (bSetting("physics.frame-analyzer", "show-confidence", true)) {
        drawPanelLine("confidence " + formatFixed(r.confidence * 100.0, 1) + "% sampled | " +
                          std::to_string(r.samplesTested) + " probes",
                      col, 0.75f, 0.45f);
    }
}

void drawInputTimingMarker(Captured const& c, bool earliest) {
    const char* module = earliest ? "physics.earliest-input" : "physics.latest-input";
    if (!enabled(module)) return;
    if (!gAnalyzer.have || !gAnalyzer.result.valid()) return;
    const TimingWindowResult& r = gAnalyzer.result;
    const int offset = static_cast<int>(earliest ? r.earliestTick : r.latestTick) -
                       static_cast<int>(kAnalyzerCenter);
    const std::string style = sSetting(module, "style", "Label");
    const bool includeMs = bSetting(module, "include-ms", true);
    const int precision = std::clamp(iSetting(module, "precision", 1), 0, 4);
    const Color col = colorFromName(earliest ? "Yellow" : "Orange",
                                    earliest ? Color{1.f, 0.9f, 0.24f} : Color{1.f, 0.59f, 0.16f});
    const float x = static_cast<float>(c.state.x + static_cast<double>(offset) * 1.2);
    const float topY = static_cast<float>(c.state.y) + 62.f;
    const float bottomY = static_cast<float>(c.state.y) - 20.f;
    if (style == "Timeline Band") {
        drawFilledRectLocal(x - 5.f, bottomY, 10.f, topY - bottomY, cf(col, 0.18f));
        drawLineLocal({x - 5.f, bottomY}, {x - 5.f, topY}, 1.2f, cf(col, 0.8f));
        drawLineLocal({x + 5.f, bottomY}, {x + 5.f, topY}, 1.2f, cf(col, 0.8f));
    } else {
        drawMarker({x, (topY + bottomY) * 0.5f}, col, style == "Marker" ? 6.f : 4.5f, 0.95f, true);
    }
    std::string text = std::string(earliest ? "EARLIEST " : "LATEST ") + formatSigned(offset, 0) + "t";
    if (includeMs) text += " (" + formatSigned(ticksMs(offset), precision) + "ms)";
    drawLabel(text, {x, topY + 12.f}, 0.48f, col, 0.95f, true);
}

void drawValidInputWindow(Captured const& c) {
    if (!enabled("physics.valid-input-window")) return;
    if (!gAnalyzer.have || !gAnalyzer.result.valid()) return;
    const TimingWindowResult& r = gAnalyzer.result;
    const double minConfidence = std::clamp(fSetting("physics.valid-input-window", "min-confidence", 0.5), 0.0, 1.0);
    if (r.confidence < minConfidence) return;
    const bool showMs = bSetting("physics.valid-input-window", "show-ms", true);
    const bool showTicks = bSetting("physics.valid-input-window", "show-ticks", true);
    const int e = static_cast<int>(r.earliestTick) - static_cast<int>(kAnalyzerCenter);
    const int l = static_cast<int>(r.latestTick) - static_cast<int>(kAnalyzerCenter);
    const float x = static_cast<float>(c.state.x + static_cast<double>(e + l) * 0.5 * 1.2);
    const float width = std::clamp(static_cast<float>((l - e + 1)) * 1.2f, 24.f, 260.f);
    const float topY = static_cast<float>(c.state.y) + 58.f;
    const float bottomY = static_cast<float>(c.state.y) - 22.f;
    const Color col = colorFromName("Green", {0.31f, 0.86f, 0.39f});
    drawFilledRectLocal(x - width * 0.5f, bottomY, width, topY - bottomY, cf(col, 0.16f));
    drawLineLocal({x - width * 0.5f, topY}, {x + width * 0.5f, topY}, 1.6f, cf(col, 0.9f));
    drawLineLocal({x - width * 0.5f, bottomY}, {x + width * 0.5f, bottomY}, 1.6f, cf(col, 0.9f));
    std::string text = "INPUT WINDOW ";
    if (showTicks) text += "t" + formatSigned(e, 0) + ".." + formatSigned(l, 0) + " ";
    if (showMs) text += formatFixed(r.windowMs, 1) + "ms ";
    text += "conf " + formatFixed(r.confidence * 100.0, 0) + "%";
    drawLabel(text, {x, topY + 13.f}, 0.48f, col, 0.95f, true);
}

void drawValidReleaseWindow(Captured const& c) {
    if (!enabled("physics.valid-release-window")) return;
    if (!gAnalyzer.have || !gAnalyzer.result.valid()) return;
    const TimingWindowResult& r = gAnalyzer.result;
    const bool showMs = bSetting("physics.valid-release-window", "show-ms", true);
    const bool showTicks = bSetting("physics.valid-release-window", "show-ticks", true);
    const std::string display = sSetting("physics.valid-release-window", "display", "Band");
    const bool drawBand = display == "Band" || display == "Both";
    const bool drawBracket = display == "Bracket" || display == "Both";
    const int e = static_cast<int>(r.earliestTick) - static_cast<int>(kAnalyzerCenter);
    const int l = static_cast<int>(r.latestTick) - static_cast<int>(kAnalyzerCenter);
    const float x = static_cast<float>(c.state.x + static_cast<double>(e + l) * 0.5 * 1.2);
    const float width = std::clamp(static_cast<float>((l - e + 1)) * 1.2f, 24.f, 260.f);
    const float topY = static_cast<float>(c.state.y) - 40.f;
    const float bottomY = static_cast<float>(c.state.y) - 75.f;
    const Color col = colorFromName("Orange", {1.f, 0.59f, 0.16f});
    if (drawBand) {
        drawFilledRectLocal(x - width * 0.5f, bottomY, width, topY - bottomY, cf(col, 0.16f));
    }
    if (drawBracket) {
        const float left = x - width * 0.5f;
        const float right = x + width * 0.5f;
        drawLineLocal({left, topY}, {right, topY}, 2.f, cf(col, 0.9f));
        drawLineLocal({left, topY}, {left, bottomY}, 2.f, cf(col, 0.9f));
        drawLineLocal({right, topY}, {right, bottomY}, 2.f, cf(col, 0.9f));
        drawLineLocal({left, bottomY}, {right, bottomY}, 2.f, cf(col, 0.9f));
    }
    std::string text = "RELEASE WINDOW ";
    if (showTicks) text += "t" + formatSigned(e, 0) + ".." + formatSigned(l, 0) + " ";
    if (showMs) text += formatFixed(r.windowMs, 1) + "ms";
    drawLabel(text, {x, bottomY - 12.f}, 0.48f, col, 0.95f, true);
}

void drawHoldDurationWindow(Captured const& c) {
    if (!enabled("physics.hold-duration-window")) return;
    if (!gAnalyzer.have || !gAnalyzer.haveHold) return;
    const int minH = gAnalyzer.holdMin;
    const int maxH = gAnalyzer.holdMax;
    const float y = static_cast<float>(c.state.y) + 44.f;
    const float width = std::clamp(static_cast<float>(maxH - minH + 1) * 1.6f, 22.f, 260.f);
    const float left = static_cast<float>(c.state.x) - width * 0.5f;
    const float right = left + width;
    const Color col = colorFromName("Cyan", {0.24f, 0.86f, 1.f});
    drawLineLocal({left, y}, {right, y}, 2.f, cf(col, 0.9f));
    drawLineLocal({left, y - 6.f}, {left, y + 6.f}, 2.f, cf(col, 0.9f));
    drawLineLocal({right, y - 6.f}, {right, y + 6.f}, 2.f, cf(col, 0.9f));
    if (bSetting("physics.hold-duration-window", "show-end-ticks", true)) {
        drawMarker({left, y}, col, 4.5f, 0.95f, true);
        drawMarker({right, y}, col, 4.5f, 0.95f, true);
        drawLabel(std::to_string(minH) + "t", {left, y - 13.f}, 0.42f, col, 0.9f, true);
        drawLabel(std::to_string(maxH) + "t", {right, y - 13.f}, 0.42f, col, 0.9f, true);
    }
    drawLabel("HOLD WINDOW " + std::to_string(minH) + ".." + std::to_string(maxH) + "t (" +
                  formatFixed(ticksMs(minH), 1) + ".." + formatFixed(ticksMs(maxH), 1) + "ms)",
              {static_cast<float>(c.state.x), y + 14.f}, 0.48f, col, 0.95f, true);
}

Color heatPalette(std::string const& palette, float t) {
    t = std::clamp(t, 0.f, 1.f);
    if (palette == "Viridis") {
        if (t < 0.5f) return lerpColor({0.27f, 0.0f, 0.33f}, {0.10f, 0.70f, 0.60f}, t * 2.f);
        return lerpColor({0.10f, 0.70f, 0.60f}, {0.99f, 0.90f, 0.15f}, (t - 0.5f) * 2.f);
    }
    if (palette == "Monochrome") {
        const float g = 0.2f + 0.75f * t;
        return {g, g, g};
    }
    if (t < 0.5f) return lerpColor({0.20f, 0.85f, 0.30f}, {1.f, 0.85f, 0.20f}, t * 2.f);
    return lerpColor({1.f, 0.85f, 0.20f}, {1.f, 0.20f, 0.16f}, (t - 0.5f) * 2.f);
}

void drawDifficultyHeatmap(Captured const& c) {
    if (!enabled("physics.difficulty-heatmap")) return;
    if (!gAnalyzer.have || !gAnalyzer.haveHeat || gAnalyzer.heat.empty()) return;
    const std::string palette = sSetting("physics.difficulty-heatmap", "palette", "Heat");
    const bool showLegend = bSetting("physics.difficulty-heatmap", "show-legend", true);
    const float width = 240.f;
    const float x = static_cast<float>(c.state.x) - width * 0.5f;
    const float y = static_cast<float>(c.state.y) - 118.f;
    const float h = 12.f;
    const std::size_t count = gAnalyzer.heat.size();
    const float cellW = width / static_cast<float>(count);
    for (std::size_t i = 0; i < count; ++i) {
        const Color col = heatPalette(palette, static_cast<float>(gAnalyzer.heat[i]));
        drawFilledRectLocal(x + static_cast<float>(i) * cellW, y, std::max(1.f, cellW - 1.f), h, cf(col, 0.88f));
    }
    drawLineLocal({x, y}, {x + width, y}, 1.f, cf({1.f, 1.f, 1.f}, 0.5f));
    drawLineLocal({x, y + h}, {x + width, y + h}, 1.f, cf({1.f, 1.f, 1.f}, 0.5f));
    if (showLegend) {
        const Color white = colorFromName("White", {1.f, 1.f, 1.f});
        drawLabel("LOW", {x + 10.f, y - 8.f}, 0.4f, white, 0.8f, true);
        drawLabel("HIGH", {x + width - 12.f, y - 8.f}, 0.4f, white, 0.8f, true);
        drawLabel("HEATMAP " + sSetting("physics.difficulty-heatmap", "source", "Frame Analyzer") + " / " +
                      std::to_string(gAnalyzer.heatBucketMs) + "ms",
                  {x + width * 0.5f, y + h + 9.f}, 0.42f, white, 0.8f, true);
    }
}

void drawPrecisionCounter() {
    if (!enabled("physics.precision-counter")) return;
    const int threshold = std::clamp(iSetting("physics.precision-counter", "threshold-ms", 8), 1, 250);
    const std::string display = sSetting("physics.precision-counter", "display", "Both");
    const double ratio = gPrecisionSamples > 0
        ? static_cast<double>(gPrecisionHits) / static_cast<double>(gPrecisionSamples)
        : 0.0;
    std::string text = "PRECISION ";
    if (display == "Count" || display == "Both") {
        text += std::to_string(gPrecisionHits) + "/" + std::to_string(gPrecisionSamples) + " <=" +
                std::to_string(threshold) + "ms";
    }
    if (display == "Percentage" || display == "Both") {
        if (display == "Both") text += " (";
        text += formatFixed(ratio * 100.0, 1) + "%";
        if (display == "Both") text += ")";
    }
    const Color col = ratio >= 0.5 ? colorFromName("Green", {0.31f, 0.86f, 0.39f})
                                   : colorFromName("Yellow", {1.f, 0.9f, 0.24f});
    drawPanelLine(text, col, 0.85f, 0.5f);
}

// ---------------------------------------------------------------------------
// Main per-frame driver
// ---------------------------------------------------------------------------

void pushHistory(Captured const& c) {
    if (!gHistory.empty() && gHistory.back().tick == gLiveTick) {
        LiveSample& back = gHistory.back();
        back.x = c.state.x;
        back.y = c.state.y;
        back.vx = c.state.vx;
        back.vy = c.state.vy;
        back.grounded = c.state.grounded;
        back.holding = c.state.holding;
        return;
    }
    LiveSample s;
    s.tick = gLiveTick;
    s.x = c.state.x;
    s.y = c.state.y;
    s.vx = c.state.vx;
    s.vy = c.state.vy;
    s.grounded = c.state.grounded;
    s.holding = c.state.holding;
    if (!gHistory.empty()) {
        const LiveSample& prev = gHistory.back();
        s.jumped = prev.grounded && !c.state.grounded;
        s.landed = !prev.grounded && c.state.grounded;
    }
    gHistory.push_back(s);
    while (gHistory.size() > 512) gHistory.erase(gHistory.begin());
}

void runOverlay(PlayLayer* layer, float dt) {
    if (!layer) return;
    if (!anyPhysicsModule()) {
        if (gDraw) gDraw->clear();
        ++gFrameId;
        hideUnusedLabels();
        return;
    }
    if (layer->m_isPaused) return;
    ++gFrameId;
    gLabelCursor = 0;
    ensureNodes(layer);
    if (!gDraw) return;
    gDraw->clear();

    PlayerObject* p1 = layer->m_player1;
    if (!p1 || p1->m_isDead) {
        hideUnusedLabels();
        return;
    }

    const double step = std::clamp(static_cast<double>(dt), 0.0, 0.1) * kSimulationTickHz;
    gTickAccum += step;
    int guard = 0;
    while (gTickAccum >= 1.0 && guard < 8) {
        gTickAccum -= 1.0;
        ++gLiveTick;
        ++guard;
    }
    if (gTickAccum > 16.0) gTickAccum = 0.0;

    Captured c = capturePlayer(layer, p1);
    if (!c.valid) {
        hideUnusedLabels();
        return;
    }
    refreshWorld(layer, c);
    pushHistory(c);

    gPanelX = static_cast<float>(c.state.x);
    gPanelY = static_cast<float>(c.state.y) + 160.f;
    gPanelCursor = 0;

    drawShowTrajectory(c);
    drawHoldTrajectory(c);
    drawReleaseTrajectory(c);
    drawJumpTrajectory(c);
    drawDualTrajectory(layer, c);
    drawOrbTrajectory(c);
    drawDashOrbTrajectory(c);
    drawGravityTrajectory(c);
    drawWaveTrajectory(c);
    drawShipTrajectory(c);
    drawRobotTrajectory(c);
    drawBallTrajectory(c);
    drawSpiderDestination(c);
    drawSwingTrajectory(c);
    drawPlatformerTrajectory(c);
    drawAlternativeOutcome(c);

    drawCollisionPrediction(c);
    drawLandingPosition(c);
    drawJumpDistance(c);
    drawMaxJumpHeight(c);
    drawVelocityVector(c);

    updateMomentum(c, nowSeconds());
    if (enabled("physics.momentum") && !gMomentumText.empty()) {
        drawPanelLine(gMomentumText, colorFromName("Cyan", {0.24f, 0.86f, 1.f}), 0.9f, 0.52f);
    }
    updateSnapshots(c);
    drawSnapshotStatus(c);
    drawTickInspector();
    drawComparison(c);

    refreshAnalyzer(c, nowSeconds());
    drawFrameAnalyzer();
    drawInputTimingMarker(c, true);
    drawInputTimingMarker(c, false);
    drawValidInputWindow(c);
    drawValidReleaseWindow(c);
    drawHoldDurationWindow(c);
    drawDifficultyHeatmap(c);
    drawPrecisionCounter();
    drawTimeline(c);

    hideUnusedLabels();
}

} // namespace

} // namespace pulse::runtime::physicsdetail

using namespace geode::prelude;
using namespace pulse::runtime;
using namespace pulse::runtime::physicsdetail;

class $modify(PulsePhysicsPlayLayer, PlayLayer) {
public:
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        runOverlay(this, dt);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        resetRuntimeState();
        runOverlay(this, 0.f);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (player && (!this->m_player1 || player == this->m_player1)) {
            if (enabled("physics.precision-counter") &&
                bSetting("physics.precision-counter", "reset-per-attempt", true)) {
                gPrecisionHits = 0;
                gPrecisionSamples = 0;
            }
            if (!gHistory.empty()) gHistory.back().dead = true;
            if (gDraw) gDraw->clear();
            ++gFrameId;
            hideUnusedLabels();
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void onExit() {
        destroyNodes();
        gLayer = nullptr;
        PlayLayer::onExit();
    }
};
