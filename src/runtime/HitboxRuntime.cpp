#include "runtime/RuntimeSupport.hpp"

#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace pulse::runtime::hitboxdetail {

namespace {

constexpr float kPi = 3.14159265358979323846f;

struct Color {
    float r = 1.f;
    float g = 1.f;
    float b = 1.f;
};

struct Rect {
    float x = 0.f;
    float y = 0.f;
    float w = 0.f;
    float h = 0.f;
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

Color editorColor(char const* key, char const* fallbackName) {
    Color fallback = colorFromName(fallbackName, {1.f, 1.f, 1.f});
    if (!enabled("hitbox.color-editor")) return fallback;
    std::string chosen = sSetting("hitbox.color-editor", key, fallbackName);
    return colorFromName(chosen, fallback);
}

Color moduleColor(char const* module, char const* key, Color fallback) {
    if (!enabled(module)) return fallback;
    return colorFromName(sSetting(module, key, ""), fallback);
}

cocos2d::ccColor4F cf(Color c, float alpha) {
    return {c.r, c.g, c.b, std::clamp(alpha, 0.f, 1.f)};
}

cocos2d::ccColor4F clearColor() {
    return {0.f, 0.f, 0.f, 0.f};
}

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

float rectDistanceToRect(Rect const& a, Rect const& b, cocos2d::CCPoint* outPoint = nullptr,
                         cocos2d::CCPoint* outNormal = nullptr) {
    const float acx = a.x + a.w * 0.5f;
    const float acy = a.y + a.h * 0.5f;
    const float bLeft = b.x;
    const float bRight = b.x + b.w;
    const float bBottom = b.y;
    const float bTop = b.y + b.h;
    const float ax0 = a.x;
    const float ax1 = a.x + a.w;
    const float ay0 = a.y;
    const float ay1 = a.y + a.h;
    const float dx = std::max({bLeft - ax1, ax0 - bRight, 0.f});
    const float dy = std::max({bBottom - ay1, ay0 - bTop, 0.f});
    const float dist = std::hypot(dx, dy);
    if (outPoint) {
        cocos2d::CCPoint closest{
            std::clamp(acx, bLeft, bRight),
            std::clamp(acy, bBottom, bTop)
        };
        if (dx == 0.f && dy == 0.f) {
            const float leftPen = std::abs(ax0 - bLeft);
            const float rightPen = std::abs(bRight - ax1);
            const float bottomPen = std::abs(ay0 - bBottom);
            const float topPen = std::abs(bTop - ay1);
            const float minimum = std::min({leftPen, rightPen, bottomPen, topPen});
            if (minimum == leftPen) closest.setPoint(ax0, acy);
            else if (minimum == rightPen) closest.setPoint(ax1, acy);
            else if (minimum == bottomPen) closest.setPoint(acx, ay0);
            else closest.setPoint(acx, ay1);
        }
        *outPoint = closest;
        if (outNormal) {
            float nx = acx - closest.x;
            float ny = acy - closest.y;
            const float len = std::hypot(nx, ny);
            if (len > 0.0001f) {
                *outNormal = cocos2d::CCPoint(nx / len, ny / len);
            } else {
                *outNormal = cocos2d::CCPoint(0.f, 1.f);
            }
        }
    }
    return dist;
}

CCPoint toObjectLayer(PlayLayer* layer, PlayerObject* player) {
    if (!layer || !player) return {0.f, 0.f};
    cocos2d::CCPoint world = player->getPosition();
    if (auto* parent = player->getParent()) world = parent->convertToWorldSpace(world);
    if (layer->m_objectLayer) return layer->m_objectLayer->convertToNodeSpace(world);
    return world;
}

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

bool isOrbType(GameObjectType type) {
    switch (type) {
        case GameObjectType::YellowJumpRing:
        case GameObjectType::PinkJumpRing:
        case GameObjectType::GravityRing:
        case GameObjectType::GreenRing:
        case GameObjectType::RedJumpRing:
        case GameObjectType::DropRing:
        case GameObjectType::CustomRing:
        case GameObjectType::DashRing:
        case GameObjectType::GravityDashRing:
        case GameObjectType::SpiderOrb:
        case GameObjectType::TeleportOrb:
            return true;
        default:
            return false;
    }
}

bool isPortalType(GameObjectType type) {
    switch (type) {
        case GameObjectType::InverseGravityPortal:
        case GameObjectType::NormalGravityPortal:
        case GameObjectType::ShipPortal:
        case GameObjectType::CubePortal:
        case GameObjectType::BallPortal:
        case GameObjectType::RegularSizePortal:
        case GameObjectType::MiniSizePortal:
        case GameObjectType::UfoPortal:
        case GameObjectType::DualPortal:
        case GameObjectType::SoloPortal:
        case GameObjectType::WavePortal:
        case GameObjectType::RobotPortal:
        case GameObjectType::TeleportPortal:
        case GameObjectType::SpiderPortal:
        case GameObjectType::SwingPortal:
        case GameObjectType::GravityTogglePortal:
        case GameObjectType::InverseMirrorPortal:
        case GameObjectType::NormalMirrorPortal:
            return true;
        default:
            return false;
    }
}

bool isPadType(GameObjectType type) {
    switch (type) {
        case GameObjectType::YellowJumpPad:
        case GameObjectType::PinkJumpPad:
        case GameObjectType::GravityPad:
        case GameObjectType::RedJumpPad:
        case GameObjectType::SpiderPad:
            return true;
        default:
            return false;
    }
}

struct LabelSlot {
    cocos2d::CCLabelBMFont* main = nullptr;
    cocos2d::CCLabelBMFont* shadow = nullptr;
    std::uint64_t lastFrame = 0;
};

struct PlayerSnapshot {
    bool valid = false;
    float x = 0.f;
    float y = 0.f;
    float rotation = 0.f;
    float halfW = 15.f;
    float halfH = 15.f;
};

struct TrailSample {
    float x = 0.f;
    float y = 0.f;
    float rotation = 0.f;
    float halfW = 15.f;
    float halfH = 15.f;
};

struct ContactMarker {
    float x = 0.f;
    float y = 0.f;
    float nx = 0.f;
    float ny = 1.f;
    double time = 0.0;
};

struct NearMissMarker {
    float x = 0.f;
    float y = 0.f;
    double time = 0.0;
};

struct Style {
    Color playerColor{};
    Color solidColor{};
    Color hazardColor{};
    Color interactiveColor{};
    Color triggerColor{};
    Color invisibleColor{};
    Color centerColor{};
    Color collisionColor{};
    Color prevColor{};

    float opacity = 0.85f;
    bool dimInactive = false;
    float outlineWidth = 1.5f;
    float fillOpacity = 0.f;
    bool fillEnabled = false;
    bool fillPattern = false;
    bool fillHazardsOnly = false;

    bool allowPlayer = true;
    bool allowObjects = true;
    bool drawBlocks = true;
    bool drawSlopes = true;
    bool drawSpikes = true;
    bool drawSaws = true;
    bool drawOtherHazards = true;
    bool drawOrbs = true;
    bool drawPortals = true;
    bool drawPads = true;
    bool drawTriggers = false;
    bool drawInvisible = false;

    bool playerFill = true;
    bool playerMiniScale = true;
    bool playerShowRotation = true;

    bool renderDistanceEnabled = false;
    float renderDistance = 2400.f;
    bool includeOffscreen = false;
    bool fadeEdge = false;

    bool onlyRelevant = false;
    std::string relevanceScope = "Near Player";
    float relevanceMargin = 120.f;
    bool alwaysPlayer = true;
};

// Overlay state.
PlayLayer* gLayer = nullptr;
CCNode* gParent = nullptr;
cocos2d::CCDrawNode* gDraw = nullptr;
std::vector<LabelSlot> gLabels;
std::size_t gLabelCursor = 0;
std::uint64_t gFrameId = 0;

std::vector<TrailSample> gTrail;
float gTrailAccum = 0.f;
std::vector<Rect> gFrameRects;
std::vector<Rect> gPrevRects;
PlayerSnapshot gLastPlayer;
PlayerSnapshot gPrevPlayer;
PlayerSnapshot gDeadSnap;
bool gDeathActive = false;
double gDeathTime = 0.0;
std::vector<ContactMarker> gContacts;
std::vector<NearMissMarker> gNearMisses;
ContactMarker gLastContact;
bool gHasLastContact = false;
float gCollisionDistance = 0.f;
cocos2d::CCPoint gCollisionPoint{0.f, 0.f};
bool gHasCollisionPoint = false;
double gLastDistanceUpdate = -1.0;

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

void resetTransientState() {
    gTrail.clear();
    gTrailAccum = 0.f;
    gFrameRects.clear();
    gPrevRects.clear();
    gLastPlayer = {};
    gPrevPlayer = {};
    gDeadSnap = {};
    gDeathActive = false;
    gDeathTime = 0.0;
    gContacts.clear();
    gNearMisses.clear();
    gHasLastContact = false;
    gHasCollisionPoint = false;
    gCollisionDistance = 0.f;
    gLastDistanceUpdate = -1.0;
    gLabelCursor = 0;
}

void ensureNodes(PlayLayer* layer) {
    if (gLayer != layer) {
        destroyNodes();
        resetTransientState();
        gLayer = layer;
    }
    if (!layer) return;
    const bool worldLayer = bSetting("hitbox.master", "world-layer", true);
    CCNode* wantParent = worldLayer && layer->m_objectLayer
        ? static_cast<CCNode*>(layer->m_objectLayer)
        : static_cast<CCNode*>(layer);
    if (gParent != wantParent) {
        destroyNodes();
        gParent = wantParent;
    }
    if (!gDraw && gParent) {
        gDraw = cocos2d::CCDrawNode::create();
        if (gDraw) {
            gDraw->setID("pulse-hitbox-overlay");
            gParent->addChild(gDraw, 1002);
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
                gParent->addChild(slot.shadow, 1008);
            }
            slot.main = cocos2d::CCLabelBMFont::create("", "chatFont.fnt");
            if (slot.main) {
                slot.main->setAnchorPoint(cocos2d::CCPoint{0.5f, 0.5f});
                slot.main->setColor(cocos2d::ccColor3B{255, 255, 255});
                slot.main->setVisible(false);
                gParent->addChild(slot.main, 1009);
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
            slot.shadow->setPosition(cocos2d::CCPoint{pos.x + 1.4f, pos.y - 1.4f});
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

cocos2d::CCPoint localPoint(cocos2d::CCPoint objectPoint) {
    if (!gLayer || !gLayer->m_objectLayer || gParent == static_cast<CCNode*>(gLayer->m_objectLayer)) {
        return objectPoint;
    }
    if (!gParent) return objectPoint;
    cocos2d::CCPoint world = gLayer->m_objectLayer->convertToWorldSpace(objectPoint);
    return gParent->convertToNodeSpace(world);
}

void drawPolygonPoints(cocos2d::CCPoint const* points, unsigned int count, cocos2d::ccColor4F fill,
                       float borderWidth, cocos2d::ccColor4F border) {
    if (!gDraw || count < 3) return;
    cocos2d::CCPoint local[8];
    const unsigned int n = std::min(count, 8u);
    for (unsigned int i = 0; i < n; ++i) local[i] = localPoint(points[i]);
    gDraw->drawPolygon(local, n, fill, borderWidth, border, cocos2d::BorderAlignment::Center);
}

void drawAxisRect(Rect const& r, cocos2d::ccColor4F fill, float borderWidth, cocos2d::ccColor4F border) {
    if (!gDraw || !rectValid(r)) return;
    cocos2d::CCPoint corners[4] = {
        {r.x, r.y},
        {r.x + r.w, r.y},
        {r.x + r.w, r.y + r.h},
        {r.x, r.y + r.h}
    };
    drawPolygonPoints(corners, 4, fill, borderWidth, border);
}

void drawRotatedBox(float cx, float cy, float halfW, float halfH, float rotationDeg,
                    cocos2d::ccColor4F fill, float borderWidth, cocos2d::ccColor4F border) {
    const float rad = rotationDeg * (kPi / 180.f);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    cocos2d::CCPoint corners[4] = {
        {cx + (-halfW * c + halfH * s), cy + (-halfW * s - halfH * c)},
        {cx + (halfW * c + halfH * s), cy + (halfW * s - halfH * c)},
        {cx + (halfW * c - halfH * s), cy + (halfW * s + halfH * c)},
        {cx + (-halfW * c - halfH * s), cy + (-halfW * s + halfH * c)}
    };
    drawPolygonPoints(corners, 4, fill, borderWidth, border);
}

void drawLineNode(cocos2d::CCPoint a, cocos2d::CCPoint b, float width, cocos2d::ccColor4F color) {
    if (!gDraw) return;
    cocos2d::CCPoint pts[2] = {localPoint(a), localPoint(b)};
    gDraw->drawLines(pts, 2, width, color);
}

void drawDashedLine(cocos2d::CCPoint a, cocos2d::CCPoint b, float width, cocos2d::ccColor4F color,
                    float dashLength = 6.f, float gapLength = 4.f) {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float len = std::hypot(dx, dy);
    if (len < 0.5f) {
        drawLineNode(a, b, width, color);
        return;
    }
    const float ux = dx / len;
    const float uy = dy / len;
    const float dash = std::max(2.f, dashLength);
    const float gap = std::max(2.f, gapLength);
    int guard = 0;
    for (float t = 0.f; t < len && guard < 240; t += dash + gap, ++guard) {
        const float end = std::min(len, t + dash);
        drawLineNode({a.x + ux * t, a.y + uy * t}, {a.x + ux * end, a.y + uy * end}, width, color);
    }
}

void drawDashedRect(Rect const& r, float width, cocos2d::ccColor4F color) {
    const cocos2d::CCPoint tl{r.x, r.y + r.h};
    const cocos2d::CCPoint tr{r.x + r.w, r.y + r.h};
    const cocos2d::CCPoint br{r.x + r.w, r.y};
    const cocos2d::CCPoint bl{r.x, r.y};
    drawDashedLine(tl, tr, width, color);
    drawDashedLine(tr, br, width, color);
    drawDashedLine(br, bl, width, color);
    drawDashedLine(bl, tl, width, color);
}

void drawHatch(Rect const& r, float spacing, float width, cocos2d::ccColor4F color) {
    if (!gDraw || !rectValid(r)) return;
    spacing = std::max(6.f, spacing);
    const float x0 = r.x;
    const float y0 = r.y;
    const float x1 = r.x + r.w;
    const float y1 = r.y + r.h;
    int guard = 0;
    for (float offset = -r.h; offset < r.w && guard < 160; offset += spacing, ++guard) {
        const float sx = std::max(x0, y0 + offset);
        const float ex = std::min(x1, y1 + offset);
        if (ex <= sx + 0.5f) continue;
        drawLineNode({sx, sx - offset}, {ex, ex - offset}, width, color);
    }
}

void drawCircleNode(cocos2d::CCPoint center, float radius, cocos2d::ccColor4F fill, float borderWidth,
                    cocos2d::ccColor4F border, unsigned int segments) {
    if (!gDraw || radius <= 0.f) return;
    gDraw->drawCircle(localPoint(center), radius, fill, borderWidth, border,
                      std::clamp(segments, 8u, 96u));
}

void drawArrow(cocos2d::CCPoint origin, cocos2d::CCPoint tip, float width, cocos2d::ccColor4F color) {
    drawLineNode(origin, tip, width, color);
    const float dx = tip.x - origin.x;
    const float dy = tip.y - origin.y;
    const float len = std::hypot(dx, dy);
    if (len < 0.5f) return;
    const float ux = dx / len;
    const float uy = dy / len;
    const float head = std::clamp(len * 0.25f, 4.f, 10.f);
    const float px = -uy;
    const float py = ux;
    cocos2d::CCPoint pts[3] = {
        {tip.x, tip.y},
        {tip.x - ux * head + px * head * 0.55f, tip.y - uy * head + py * head * 0.55f},
        {tip.x - ux * head - px * head * 0.55f, tip.y - uy * head - py * head * 0.55f}
    };
    drawPolygonPoints(pts, 3, color, 0.f, clearColor());
}

PlayerSnapshot capturePlayer(PlayLayer* layer, PlayerObject* player, Style const& st) {
    PlayerSnapshot snap;
    if (!layer || !player) return snap;
    snap.valid = true;
    const cocos2d::CCPoint pos = toObjectLayer(layer, player);
    snap.x = pos.x;
    snap.y = pos.y;
    snap.rotation = player->getRotation();
    float halfW = 15.f;
    float halfH = 15.f;
    if (player->m_isShip || player->m_isBird) halfH = 10.f;
    float scale = 1.f;
    const float vehicle = player->m_vehicleSize;
    if (vehicle > 0.2f && vehicle < 1.05f) scale = vehicle;
    if (!st.playerMiniScale) scale = 1.f;
    snap.halfW = halfW * scale;
    snap.halfH = halfH * scale;
    return snap;
}

Style makeStyle(PlayLayer* layer) {
    Style st;
    st.playerColor = editorColor("color-player", "Cyan");
    st.solidColor = editorColor("color-solid", "Green");
    st.hazardColor = editorColor("color-hazard", "Red");
    st.interactiveColor = editorColor("color-interactive", "Amber");
    st.triggerColor = editorColor("color-trigger", "Blue");
    st.invisibleColor = editorColor("color-invisible", "Magenta");
    st.centerColor = editorColor("color-center", "White");
    st.collisionColor = editorColor("color-collision", "Yellow");
    st.prevColor = editorColor("color-previous-frame", "Purple");

    if (enabled("hitbox.opacity")) {
        st.opacity = static_cast<float>(std::clamp(fSetting("hitbox.opacity", "opacity", 0.85), 0.05, 1.0));
        st.dimInactive = bSetting("hitbox.opacity", "dim-inactive", false);
    }

    if (enabled("hitbox.thickness")) {
        st.outlineWidth = static_cast<float>(std::clamp(fSetting("hitbox.thickness", "width", 1.5), 0.5, 8.0));
        const std::string join = sSetting("hitbox.thickness", "join", "Round");
        if (join == "Miter") st.outlineWidth *= 1.12f;
        else if (join == "Bevel") st.outlineWidth *= 0.85f;
        if (!bSetting("hitbox.thickness", "scale-with-zoom", true) && layer && layer->m_objectLayer) {
            const float nodeScale = std::max(0.15f, layer->m_objectLayer->getScale());
            st.outlineWidth /= nodeScale;
        }
    }

    st.fillEnabled = enabled("hitbox.fill");
    if (st.fillEnabled) {
        st.fillOpacity = static_cast<float>(std::clamp(fSetting("hitbox.fill", "fill-opacity", 0.25), 0.0, 1.0));
        st.fillPattern = bSetting("hitbox.fill", "pattern", false);
        st.fillHazardsOnly = bSetting("hitbox.fill", "hazards-only", false);
    }

    const bool playerModule = enabled("hitbox.player");
    const bool explicitPlayer = playerModule || enabled("hitbox.inner") || enabled("hitbox.outer") ||
        enabled("hitbox.trail") || enabled("hitbox.trail-length") || enabled("hitbox.trail-fade") ||
        enabled("hitbox.previous-frame") || enabled("hitbox.player-center");
    const bool legacyObjects = enabled("hitbox.objects");
    const bool blocksModule = enabled("hitbox.blocks");
    const bool slopesModule = enabled("hitbox.slopes");
    const bool spikesModule = enabled("hitbox.spikes");
    const bool sawsModule = enabled("hitbox.saws");
    const bool hazardsModule = enabled("hitbox.hazards");
    const bool orbModule = enabled("hitbox.orb-activation");
    const bool portalModule = enabled("hitbox.portal-activation");
    const bool padModule = enabled("hitbox.pad-activation");
    const bool triggerModule = enabled("hitbox.trigger-activation");
    const bool invisibleModule = enabled("hitbox.invisible-collision");
    // Overlay modifiers (rotated axes, collision markers, centers, filters) never
    // gate which categories exist; they decorate or filter whatever is drawn.
    const bool explicitObjects = legacyObjects || blocksModule || slopesModule || spikesModule || sawsModule ||
        hazardsModule || orbModule || portalModule || padModule || triggerModule || invisibleModule;
    const bool forcePaused = layer && layer->m_isPaused && enabled("hitbox.while-paused") &&
                             bSetting("hitbox.while-paused", "force-visible", true);
    const bool showAll = forcePaused || bSetting("hitbox.master", "show-all-categories", true);
    if (explicitPlayer || explicitObjects) {
        st.allowPlayer = explicitPlayer;
        st.allowObjects = explicitObjects;
    } else {
        st.allowPlayer = showAll;
        st.allowObjects = showAll;
    }

    const bool defaultObjects = !explicitObjects && showAll;
    const bool legacySolids = legacyObjects && bSetting("hitbox.objects", "solids", true);
    const bool legacyHazards = legacyObjects && bSetting("hitbox.objects", "hazards", true);
    const bool legacyInteractives = legacyObjects && bSetting("hitbox.objects", "interactives", true);

    st.drawBlocks = defaultObjects || legacySolids || blocksModule;
    st.drawSlopes = defaultObjects || legacySolids || slopesModule;
    st.drawSpikes = defaultObjects || legacyHazards || spikesModule ||
        (hazardsModule && bSetting("hitbox.hazards", "spikes", true));
    st.drawSaws = defaultObjects || legacyHazards || sawsModule ||
        (hazardsModule && bSetting("hitbox.hazards", "saws", true));
    st.drawOtherHazards = defaultObjects || legacyHazards ||
        (hazardsModule && bSetting("hitbox.hazards", "other-hazards", true));
    st.drawOrbs = defaultObjects || legacyInteractives || orbModule;
    st.drawPortals = defaultObjects || legacyInteractives || portalModule;
    st.drawPads = defaultObjects || legacyInteractives || padModule;
    st.drawTriggers = st.allowObjects && triggerModule;
    st.drawInvisible = st.allowObjects && invisibleModule;

    if (playerModule) {
        st.playerFill = bSetting("hitbox.player", "fill", true);
        st.playerMiniScale = bSetting("hitbox.player", "show-mini-scale", true);
        st.playerShowRotation = bSetting("hitbox.player", "show-rotation", true);
    }

    st.renderDistanceEnabled = enabled("hitbox.render-distance");
    if (st.renderDistanceEnabled) {
        st.renderDistance = static_cast<float>(
            std::clamp(fSetting("hitbox.render-distance", "distance", 2400.0), 100.0, 10000.0));
        st.includeOffscreen = bSetting("hitbox.render-distance", "include-offscreen", false);
        st.fadeEdge = bSetting("hitbox.render-distance", "fade-edge", true);
    }

    st.onlyRelevant = enabled("hitbox.only-relevant");
    if (st.onlyRelevant) {
        st.relevanceScope = sSetting("hitbox.only-relevant", "scope", "Near Player");
        st.relevanceMargin = static_cast<float>(
            std::clamp(fSetting("hitbox.only-relevant", "margin", 120.0), 16.0, 1000.0));
        st.alwaysPlayer = bSetting("hitbox.only-relevant", "always-player", true);
    }
    return st;
}

struct SceneBounds {
    float minX = 0.f;
    float maxX = 0.f;
    float minY = 0.f;
    float maxY = 0.f;
    bool valid = false;
};

SceneBounds computeSceneBounds(PlayLayer* layer) {
    SceneBounds b;
    if (!layer || !layer->m_objectLayer) return b;
    const cocos2d::CCSize win = cocos2d::CCDirector::sharedDirector()->getWinSize();
    const cocos2d::CCPoint a = layer->m_objectLayer->convertToNodeSpace(cocos2d::CCPoint{0.f, 0.f});
    const cocos2d::CCPoint c =
        layer->m_objectLayer->convertToNodeSpace(cocos2d::CCPoint{win.width, win.height});
    b.minX = std::min(a.x, c.x);
    b.maxX = std::max(a.x, c.x);
    b.minY = std::min(a.y, c.y);
    b.maxY = std::max(a.y, c.y);
    b.valid = b.maxX > b.minX && b.maxY > b.minY;
    return b;
}

bool rectVisible(Rect const& r, SceneBounds const& bounds, float margin) {
    if (!bounds.valid) return true;
    return r.x + r.w >= bounds.minX - margin && r.x <= bounds.maxX + margin &&
           r.y + r.h >= bounds.minY - margin && r.y <= bounds.maxY + margin;
}

float clamp01(float v) {
    return std::clamp(v, 0.f, 1.f);
}

void drawTrails(PlayLayer* layer, Style const& st) {
    if (!enabled("hitbox.trail") || gTrail.size() < 2) return;
    const int tickLength = enabled("hitbox.trail-length")
        ? std::clamp(iSetting("hitbox.trail-length", "ticks", 24), 2, 240)
        : 24;
    const int interval = std::clamp(iSetting("hitbox.trail", "interval", 1), 1, 16);
    const int maxSamples = std::max(2, (tickLength + interval - 1) / interval);
    const bool includeRotation = !enabled("hitbox.trail-length") ||
        bSetting("hitbox.trail-length", "include-rotation", true);
    const bool showTicks = bSetting("hitbox.trail", "show-ticks", true);
    const bool fadeEnabled = enabled("hitbox.trail-fade");
    const float strength = fadeEnabled
        ? static_cast<float>(std::clamp(fSetting("hitbox.trail-fade", "strength", 0.85), 0.0, 1.0))
        : 0.f;
    const std::string curve = fadeEnabled ? sSetting("hitbox.trail-fade", "curve", "Linear") : "Linear";
    const int start = std::max<int>(0, static_cast<int>(gTrail.size()) - maxSamples);
    const int count = static_cast<int>(gTrail.size()) - start;
    for (int i = start; i < static_cast<int>(gTrail.size()); ++i) {
        const float age = count <= 1 ? 0.f : static_cast<float>(i - start) / static_cast<float>(count - 1);
        float alpha = st.opacity * 0.85f;
        if (fadeEnabled) {
            float t = age;
            if (curve == "Quadratic") t = age * age;
            else if (curve == "Exponential") t = std::pow(age, 2.4f);
            alpha *= (1.f - strength * t);
        }
        if (alpha <= 0.02f) continue;
        const TrailSample& s = gTrail[i];
        const cocos2d::ccColor4F border = cf(st.playerColor, alpha);
        const cocos2d::ccColor4F fill = cf(st.playerColor, alpha * 0.12f);
        if (includeRotation && std::abs(s.rotation) > 0.5f) {
            drawRotatedBox(s.x, s.y, s.halfW, s.halfH, s.rotation, clearColor(), st.outlineWidth * 0.8f, border);
        } else {
            Rect r{s.x - s.halfW, s.y - s.halfH, s.halfW * 2.f, s.halfH * 2.f};
            drawAxisRect(r, fill, st.outlineWidth * 0.8f, border);
        }
        if (showTicks) {
            drawLineNode({s.x, s.y}, {s.x + 2.5f, s.y}, 2.f, cf(st.playerColor, alpha));
        }
    }
    (void)layer;
}

void drawPreviousFrame(PlayLayer* layer, Style const& st) {
    if (!enabled("hitbox.previous-frame")) return;
    const std::string ghostStyle = sSetting("hitbox.previous-frame", "style", "Outline");
    const bool playerOnly = bSetting("hitbox.previous-frame", "player-only", false);
    const float alpha = st.opacity * 0.65f;
    const cocos2d::ccColor4F border = cf(st.prevColor, alpha);
    const cocos2d::ccColor4F fill = cf(st.prevColor, alpha * 0.22f);
    if (gPrevPlayer.valid) {
        if (ghostStyle == "Filled") {
            drawRotatedBox(gPrevPlayer.x, gPrevPlayer.y, gPrevPlayer.halfW, gPrevPlayer.halfH,
                           gPrevPlayer.rotation, fill, st.outlineWidth, border);
        } else if (ghostStyle == "Dotted") {
            const float rad = gPrevPlayer.rotation * (kPi / 180.f);
            const float c = std::cos(rad);
            const float s = std::sin(rad);
            const cocos2d::CCPoint local[4] = {
                {-gPrevPlayer.halfW, -gPrevPlayer.halfH},
                {gPrevPlayer.halfW, -gPrevPlayer.halfH},
                {gPrevPlayer.halfW, gPrevPlayer.halfH},
                {-gPrevPlayer.halfW, gPrevPlayer.halfH}
            };
            for (int e = 0; e < 4; ++e) {
                cocos2d::CCPoint a = local[e];
                cocos2d::CCPoint b = local[(e + 1) % 4];
                for (int k = 0; k < 5; ++k) {
                    const float t = static_cast<float>(k) / 5.f;
                    const float lx = a.x + (b.x - a.x) * t;
                    const float ly = a.y + (b.y - a.y) * t;
                    const float px = gPrevPlayer.x + lx * c - ly * s;
                    const float py = gPrevPlayer.y + lx * s + ly * c;
                    drawLineNode({px, py}, {px + 0.6f, py}, 2.4f, border);
                }
            }
        } else {
            drawRotatedBox(gPrevPlayer.x, gPrevPlayer.y, gPrevPlayer.halfW, gPrevPlayer.halfH,
                           gPrevPlayer.rotation, clearColor(), st.outlineWidth, border);
        }
    }
    if (!playerOnly) {
        for (const Rect& r : gPrevRects) {
            if (!rectVisible(r, computeSceneBounds(layer), 40.f)) continue;
            if (ghostStyle == "Filled") {
                drawAxisRect(r, fill, st.outlineWidth * 0.8f, border);
            } else if (ghostStyle == "Dotted") {
                drawDashedRect(r, st.outlineWidth * 0.8f, border);
            } else {
                drawAxisRect(r, clearColor(), st.outlineWidth * 0.8f, border);
            }
        }
    }
}

void drawPlayerHitboxes(PlayLayer* layer, Style const& st, bool useFrozen, PlayerObject* p1, PlayerObject* p2,
                        double now) {
    auto drawOne = [&](PlayerSnapshot const& snap, bool isPrimary) {
        if (!snap.valid) return;
        const cocos2d::CCPoint pos{snap.x, snap.y};
        const float rot = st.playerShowRotation ? snap.rotation : 0.f;
        const float fillAlpha = st.playerFill ? (st.fillEnabled ? st.fillOpacity : 0.25f) * st.opacity : 0.f;
        const cocos2d::ccColor4F fill = cf(st.playerColor, fillAlpha);
        const cocos2d::ccColor4F border = cf(st.playerColor, st.opacity);
        drawRotatedBox(snap.x, snap.y, snap.halfW, snap.halfH, rot, fill, st.outlineWidth, border);

        if (enabled("hitbox.inner")) {
            const float scale = static_cast<float>(std::clamp(fSetting("hitbox.inner", "scale", 0.4), 0.1, 0.9));
            const Color innerColor = moduleColor("hitbox.inner", "color", {1.f, 1.f, 1.f});
            const bool innerFill = bSetting("hitbox.inner", "inner-fill", false);
            const cocos2d::ccColor4F innerFillCol =
                cf(innerColor, innerFill ? std::max(0.18f, fillAlpha) : 0.f);
            drawRotatedBox(snap.x, snap.y, snap.halfW * scale, snap.halfH * scale, rot, innerFillCol,
                           st.outlineWidth, cf(innerColor, st.opacity * 0.9f));
        }
        if (enabled("hitbox.outer")) {
            const float scale = static_cast<float>(std::clamp(fSetting("hitbox.outer", "scale", 1.0), 1.0, 1.5));
            const Color outerColor = moduleColor("hitbox.outer", "color", st.playerColor);
            const bool outlineOnly = bSetting("hitbox.outer", "outline-only", true);
            const cocos2d::ccColor4F outerFill = outlineOnly ? clearColor() : cf(outerColor, fillAlpha * 0.8f);
            drawRotatedBox(snap.x, snap.y, snap.halfW * scale, snap.halfH * scale, rot, outerFill,
                           st.outlineWidth, cf(outerColor, st.opacity * 0.85f));
        }

        const bool centerModule = enabled("hitbox.player-center");
        const bool showCenter = centerModule || (isPrimary && st.allowPlayer);
        if (showCenter) {
            const float size = centerModule
                ? static_cast<float>(std::clamp(fSetting("hitbox.player-center", "size", 6.0), 2.0, 24.0))
                : 3.5f;
            const Color cc = centerModule
                ? moduleColor("hitbox.player-center", "color", st.centerColor)
                : st.centerColor;
            const cocos2d::ccColor4F centerCol = cf(cc, st.opacity);
            drawLineNode({snap.x - size, snap.y}, {snap.x + size, snap.y}, st.outlineWidth, centerCol);
            drawLineNode({snap.x, snap.y - size}, {snap.x, snap.y + size}, st.outlineWidth, centerCol);
            if (gDraw) {
                gDraw->drawDot(localPoint({snap.x, snap.y}), 1.6f, centerCol);
            }
        }
        (void)pos;
        (void)layer;
    };

    if (useFrozen) {
        drawOne(gDeadSnap, true);
    } else {
        (void)now;
        if (p1) drawOne(capturePlayer(layer, p1, st), true);
        if (p2 && p2->isVisible()) drawOne(capturePlayer(layer, p2, st), false);
    }
}

void drawTriggers(PlayLayer* layer, Style const& st, GameObject* object, Rect const& r, float baseAlpha) {
    if (!enabled("hitbox.trigger-activation")) return;
    if (bSetting("hitbox.trigger-activation", "hide-invisible", false) &&
        (object->m_isInvisible || !object->isVisible())) {
        return;
    }
    const Color color = st.triggerColor;
    const bool showRadius = bSetting("hitbox.trigger-activation", "show-radius", true);
    const bool showGroups = bSetting("hitbox.trigger-activation", "show-groups", false);
    const cocos2d::CCPoint center{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
    const cocos2d::ccColor4F border = cf(color, baseAlpha);
    if (showRadius) {
        const float radius = std::max(r.w, r.h) * 0.5f;
        drawCircleNode(center, radius, cf(color, baseAlpha * 0.08f), st.outlineWidth, border, 24);
    }
    drawAxisRect(r, cf(color, st.fillEnabled ? st.fillOpacity * baseAlpha * 0.5f : 0.f),
                 st.outlineWidth, cf(color, baseAlpha * 0.85f));
    if (showGroups && object->m_groups && object->m_groupCount > 0) {
        const int count = std::min<int>(object->m_groupCount, 10);
        for (int i = 0; i < count; ++i) {
            const float angle = (static_cast<float>(i) / static_cast<float>(std::max(1, count))) * 2.f * kPi;
            const cocos2d::CCPoint p{center.x + std::cos(angle) * 8.f, center.y + std::sin(angle) * 8.f};
            if (gDraw) gDraw->drawDot(localPoint(p), 1.5f, cf(st.centerColor, baseAlpha));
        }
    }
    (void)layer;
}

bool objectPassesRelevance(Style const& st, Rect const& objRect, Rect const& playerRect, SceneBounds const& bounds,
                           bool isHazard, bool isInteractive, float& outDistance) {
    const float dist = rectDistanceToRect(playerRect, objRect);
    outDistance = dist;
    if (!st.onlyRelevant) return true;
    if (st.relevanceScope == "Near Player") return dist <= st.relevanceMargin;
    if (st.relevanceScope == "On Screen") return rectVisible(objRect, bounds, 0.f);
    if (st.relevanceScope == "Hazardous Only") return isHazard;
    if (st.relevanceScope == "Interactive Only") return isInteractive;
    return true;
}

void drawSolidObject(Style const& st, GameObject* object, Rect const& r, float baseAlpha, double now,
                     bool forceInvisible, bool& outDrawn) {
    const bool invisibleObj = object->m_isInvisible || forceInvisible;
    if (invisibleObj) {
        if (!st.drawInvisible) return;
        const bool outlineOnly = bSetting("hitbox.invisible-collision", "outline-only", true);
        const std::string style = sSetting("hitbox.invisible-collision", "style", "Dashed");
        float alpha = baseAlpha;
        if (style == "Pulsing") {
            alpha *= 0.55f + 0.45f * static_cast<float>(0.5 + 0.5 * std::sin(now * 6.0));
        }
        const Color color = st.invisibleColor;
        const cocos2d::ccColor4F border = cf(color, alpha);
        const cocos2d::ccColor4F fill =
            cf(color, (outlineOnly || !st.fillEnabled) ? 0.f : st.fillOpacity * alpha);
        if (style == "Dashed") {
            drawDashedRect(r, st.outlineWidth, border);
            if (fill.a > 0.f) drawAxisRect(r, fill, 0.f, clearColor());
        } else {
            drawAxisRect(r, fill, st.outlineWidth, border);
        }
        outDrawn = true;
        return;
    }

    const bool blocksModule = enabled("hitbox.blocks");
    const bool showEdges = blocksModule ? bSetting("hitbox.blocks", "show-edges", true) : true;
    const bool showFace = blocksModule ? bSetting("hitbox.blocks", "show-solid-face", true) : true;
    const bool fillAllowed = st.fillEnabled && showFace && !st.fillHazardsOnly;
    const bool borderAllowed = showEdges;
    if (!fillAllowed && !borderAllowed) return;

    const Color color = st.solidColor;
    const cocos2d::ccColor4F border = borderAllowed ? cf(color, baseAlpha) : clearColor();
    const float width = borderAllowed ? st.outlineWidth : 0.f;
    const float fillAlpha = fillAllowed ? st.fillOpacity * baseAlpha : 0.f;
    const cocos2d::ccColor4F fill = st.fillPattern ? clearColor() : cf(color, fillAlpha);

    const float rotation = object->getRotation();
    const bool rotated = enabled("hitbox.rotated") && std::abs(rotation) > 0.5f;
    if (rotated) {
        const float halfW = r.w * 0.5f;
        const float halfH = r.h * 0.5f;
        const float cx = r.x + halfW;
        const float cy = r.y + halfH;
        const bool fillRotated = bSetting("hitbox.rotated", "fill-rotated", false);
        const cocos2d::ccColor4F rotFill = fillRotated ? fill : clearColor();
        drawRotatedBox(cx, cy, halfW, halfH, rotation, rotFill, width, border);
        if (st.fillPattern && fillAllowed) {
            drawAxisRect(r, clearColor(), 0.f, clearColor());
            drawHatch(r, 8.f, 1.f, cf(color, fillAlpha * 0.7f));
        }
        if (bSetting("hitbox.rotated", "show-axes", true)) {
            const float rad = rotation * (kPi / 180.f);
            const float c = std::cos(rad);
            const float s = std::sin(rad);
            const float len = std::min(halfW, halfH) + 4.f;
            drawLineNode({cx, cy}, {cx + c * len, cy + s * len}, st.outlineWidth,
                         cf(st.hazardColor, baseAlpha * 0.9f));
            drawLineNode({cx, cy}, {cx - s * len, cy + c * len}, st.outlineWidth,
                         cf(st.interactiveColor, baseAlpha * 0.9f));
        }
    } else {
        drawAxisRect(r, fill, width, border);
        if (st.fillPattern && fillAllowed) drawHatch(r, 8.f, 1.f, cf(color, fillAlpha * 0.7f));
    }
    outDrawn = true;
}

void drawSlopeObject(Style const& st, GameObject* object, Rect const& r, float baseAlpha, bool& outDrawn) {
    const bool slopeModule = enabled("hitbox.slopes");
    const bool showHyp = slopeModule ? bSetting("hitbox.slopes", "show-hypotenuse", true) : true;
    const bool showBase = slopeModule ? bSetting("hitbox.slopes", "show-baseline", false) : false;
    const float tolerance = slopeModule
        ? static_cast<float>(std::clamp(fSetting("hitbox.slopes", "tolerance", 0.5), 0.0, 5.0))
        : 0.f;
    if (!showHyp && !showBase) return;

    const Color color = st.solidColor;
    const cocos2d::ccColor4F border = cf(color, baseAlpha);
    const bool fillAllowed = st.fillEnabled && !st.fillHazardsOnly;
    const cocos2d::ccColor4F fill =
        fillAllowed && !st.fillPattern ? cf(color, st.fillOpacity * baseAlpha) : clearColor();
    const float x0 = r.x + tolerance;
    const float x1 = r.x + r.w - tolerance;
    const float y0 = r.y + tolerance;
    const float y1 = r.y + r.h - tolerance;
    if (x1 <= x0 || y1 <= y0) return;

    if (showHyp) {
        const bool uphill = object->m_slopeUphill;
        cocos2d::CCPoint tri[3];
        if (uphill) {
            tri[0].setPoint(x0, y0);
            tri[1].setPoint(x1, y0);
            tri[2].setPoint(x1, y1);
        } else {
            tri[0].setPoint(x0, y0);
            tri[1].setPoint(x1, y0);
            tri[2].setPoint(x0, y1);
        }
        drawPolygonPoints(tri, 3, fill, st.outlineWidth, border);
        if (st.fillPattern && fillAllowed) {
            drawHatch(r, 8.f, 1.f, cf(color, st.fillOpacity * baseAlpha * 0.7f));
        }
    }
    if (showBase) {
        drawLineNode({x0, y0}, {x1, y0}, st.outlineWidth, cf(color, baseAlpha * 0.8f));
    }
    outDrawn = true;
}

void drawHazardObject(Style const& st, GameObject* object, Rect const& r, bool isSaw, float baseAlpha,
                      double now, bool& outDrawn) {
    if (object->m_isInvisible && !st.drawInvisible) return;
    const Color color = object->m_isInvisible ? st.invisibleColor : st.hazardColor;
    const bool fillAllowed = st.fillEnabled;
    const float fillAlpha = fillAllowed ? st.fillOpacity * baseAlpha : 0.f;
    const cocos2d::CCPoint center{r.x + r.w * 0.5f, r.y + r.h * 0.5f};

    if (isSaw) {
        if (!st.drawSaws) return;
        if (enabled("hitbox.saws")) {
            const float radius = std::min(r.w, r.h) * 0.5f * 0.85f;
            const bool showRadius = bSetting("hitbox.saws", "show-radius", true);
            const bool showCenter = bSetting("hitbox.saws", "show-center", true);
            const unsigned int segments =
                static_cast<unsigned int>(std::clamp(iSetting("hitbox.saws", "segments", 32), 8, 96));
            if (showRadius) {
                drawCircleNode(center, radius, cf(color, st.fillPattern ? 0.f : fillAlpha), st.outlineWidth,
                               cf(color, baseAlpha), segments);
                if (st.fillPattern && fillAllowed) {
                    for (int i = 0; i < 6; ++i) {
                        const float a = static_cast<float>(i) * kPi / 6.f;
                        drawLineNode({center.x - std::cos(a) * radius * 0.7f, center.y - std::sin(a) * radius * 0.7f},
                                     {center.x + std::cos(a) * radius * 0.7f, center.y + std::sin(a) * radius * 0.7f},
                                     1.f, cf(color, fillAlpha * 0.8f));
                    }
                }
            } else {
                drawAxisRect(r, cf(color, fillAlpha), st.outlineWidth, cf(color, baseAlpha));
            }
            if (showCenter) {
                if (gDraw) gDraw->drawDot(localPoint(center), 2.2f, cf(st.centerColor, baseAlpha));
                drawCircleNode(center, 5.f, clearColor(), 1.f, cf(color, baseAlpha * 0.75f), 16);
            }
        } else {
            drawAxisRect(r, cf(color, fillAlpha), st.outlineWidth, cf(color, baseAlpha));
            if (st.fillPattern && fillAllowed) drawHatch(r, 8.f, 1.f, cf(color, fillAlpha * 0.7f));
        }
        outDrawn = true;
        return;
    }

    // Spikes and other instant-death hazards.
    if (!st.drawSpikes && !st.drawOtherHazards) return;
    bool drawBox = true;
    if (enabled("hitbox.spikes") && st.drawSpikes) {
        const bool impactBox = bSetting("hitbox.spikes", "show-impact-box", true);
        const bool showTip = bSetting("hitbox.spikes", "show-tip", true);
        if (impactBox) {
            const float insetX = r.w * 0.18f;
            const float insetY = r.h * 0.18f;
            Rect reduced{r.x + insetX, r.y + insetY, r.w - insetX * 2.f, r.h - insetY * 2.f};
            if (rectValid(reduced)) {
                drawAxisRect(reduced, cf(color, st.fillPattern ? 0.f : fillAlpha), st.outlineWidth,
                             cf(color, baseAlpha));
                if (st.fillPattern && fillAllowed) drawHatch(reduced, 6.f, 1.f, cf(color, fillAlpha * 0.8f));
                drawBox = false;
            }
        }
        if (showTip) {
            const cocos2d::CCPoint tip{r.x + r.w * 0.5f, r.y + r.h};
            if (gDraw) gDraw->drawDot(localPoint(tip), 2.f, cf(color, baseAlpha));
        }
    }
    if (drawBox) {
        drawAxisRect(r, cf(color, st.fillPattern ? 0.f : fillAlpha), st.outlineWidth, cf(color, baseAlpha));
        if (st.fillPattern && fillAllowed) drawHatch(r, 8.f, 1.f, cf(color, fillAlpha * 0.7f));
    }
    outDrawn = true;
    (void)now;
}

void drawInteractiveObject(Style const& st, GameObjectType type, Rect const& r, float baseAlpha,
                           bool& outDrawn) {
    const Color color = st.interactiveColor;
    const float width = st.outlineWidth;
    const float fillAlpha = st.fillEnabled && !st.fillPattern ? st.fillOpacity * baseAlpha : 0.f;
    const cocos2d::CCPoint center{r.x + r.w * 0.5f, r.y + r.h * 0.5f};

    if (isOrbType(type)) {
        if (!st.drawOrbs) return;
        if (enabled("hitbox.orb-activation")) {
            const bool showRadius = bSetting("hitbox.orb-activation", "show-radius", true);
            const float scale =
                static_cast<float>(std::clamp(fSetting("hitbox.orb-activation", "radius-scale", 1.0), 0.5, 2.0));
            const bool timingRing = bSetting("hitbox.orb-activation", "show-timing-ring", true);
            const float radius = (std::max(r.w, r.h) * 0.5f + 14.f) * scale;
            if (showRadius) {
                drawCircleNode(center, radius, cf(color, baseAlpha * 0.06f), width,
                               cf(color, baseAlpha * 0.8f), 32);
                if (timingRing) {
                    drawCircleNode(center, radius * 0.58f, clearColor(), width * 0.8f,
                                   cf(color, baseAlpha * 0.5f), 24);
                }
            }
            drawAxisRect(r, cf(color, fillAlpha * 0.6f), width, cf(color, baseAlpha));
        } else {
            drawAxisRect(r, cf(color, fillAlpha), width, cf(color, baseAlpha));
            if (st.fillEnabled && st.fillPattern) drawHatch(r, 8.f, 1.f, cf(color, fillAlpha * 0.7f));
        }
        outDrawn = true;
        return;
    }

    if (isPortalType(type)) {
        if (!st.drawPortals) return;
        const bool portalModule = enabled("hitbox.portal-activation");
        const bool showEntry = portalModule ? bSetting("hitbox.portal-activation", "show-entry", true) : true;
        const bool showExit = portalModule && bSetting("hitbox.portal-activation", "show-exit", false);
        const bool showPreview = portalModule && bSetting("hitbox.portal-activation", "show-preview", true);
        if (showEntry) {
            drawAxisRect(r, cf(color, fillAlpha), width, cf(color, baseAlpha));
            if (st.fillEnabled && st.fillPattern) drawHatch(r, 8.f, 1.f, cf(color, fillAlpha * 0.7f));
        }
        if (showExit) {
            Rect exitR{r.x + 10.f, r.y, r.w, r.h};
            drawDashedRect(exitR, width, cf(st.triggerColor, baseAlpha * 0.85f));
        }
        if (showPreview) {
            const cocos2d::CCPoint p{center.x, r.y + r.h + 10.f};
            const float s = 6.f;
            const cocos2d::ccColor4F gc = cf(st.triggerColor, baseAlpha);
            switch (type) {
                case GameObjectType::BallPortal:
                case GameObjectType::UfoPortal:
                    drawCircleNode(p, s, clearColor(), width, gc, 16);
                    break;
                case GameObjectType::ShipPortal:
                case GameObjectType::WavePortal: {
                    cocos2d::CCPoint tri[3] = {{p.x, p.y + s}, {p.x - s, p.y - s}, {p.x + s, p.y - s}};
                    drawPolygonPoints(tri, 3, clearColor(), width, gc);
                    break;
                }
                case GameObjectType::RobotPortal:
                case GameObjectType::SpiderPortal:
                case GameObjectType::SwingPortal: {
                    cocos2d::CCPoint diamond[4] = {
                        {p.x, p.y + s}, {p.x + s, p.y}, {p.x, p.y - s}, {p.x - s, p.y}
                    };
                    drawPolygonPoints(diamond, 4, clearColor(), width, gc);
                    break;
                }
                default: {
                    cocos2d::CCPoint sq[4] = {
                        {p.x - s, p.y - s}, {p.x + s, p.y - s}, {p.x + s, p.y + s}, {p.x - s, p.y + s}
                    };
                    drawPolygonPoints(sq, 4, clearColor(), width, gc);
                    break;
                }
            }
        }
        outDrawn = true;
        return;
    }

    if (isPadType(type)) {
        if (!st.drawPads) return;
        if (enabled("hitbox.pad-activation")) {
            const bool showRadius = bSetting("hitbox.pad-activation", "show-radius", true);
            const bool showDirection = bSetting("hitbox.pad-activation", "show-direction", true);
            if (showRadius) {
                Rect boundsR{r.x - 16.f, r.y - 10.f, r.w + 32.f, r.h + 20.f};
                drawAxisRect(boundsR, cf(color, baseAlpha * 0.06f), width, cf(color, baseAlpha * 0.8f));
            }
            drawAxisRect(r, cf(color, fillAlpha), width, cf(color, baseAlpha));
            if (showDirection) {
                const bool flipped = type == GameObjectType::GravityPad;
                const float len = std::max(16.f, r.h * 0.5f + 12.f);
                const cocos2d::CCPoint tip{center.x, center.y + (flipped ? -len : len)};
                drawArrow(center, tip, width, cf(color, baseAlpha));
            }
        } else {
            drawAxisRect(r, cf(color, fillAlpha), width, cf(color, baseAlpha));
            if (st.fillEnabled && st.fillPattern) drawHatch(r, 8.f, 1.f, cf(color, fillAlpha * 0.7f));
        }
        outDrawn = true;
        return;
    }
}

struct CollisionSample {
    bool hasContact = false;
    ContactMarker contact{};
    bool hasNearest = false;
    float nearestDist = 0.f;
    cocos2d::CCPoint nearestPoint{0.f, 0.f};
};

CollisionSample drawObjects(PlayLayer* layer, PlayerSnapshot const& pSnap, Style const& st, SceneBounds const& bounds,
                            double now, int maxBoxes) {
    CollisionSample sample;
    auto* objects = layer->m_objects;
    if (!objects) return sample;
    const unsigned int total = objects->count();
    const unsigned int scanLimit = std::min(total, 30000u);
    const Rect playerRect{pSnap.x - pSnap.halfW, pSnap.y - pSnap.halfH, pSnap.halfW * 2.f, pSnap.halfH * 2.f};
    const bool nearMissEnabled = enabled("hitbox.near-misses");
    const float nearMissThreshold = nearMissEnabled
        ? static_cast<float>(std::clamp(fSetting("hitbox.near-misses", "threshold", 6.0), 0.5, 32.0))
        : 0.f;
    const bool collectContacts = enabled("hitbox.collision-point") || enabled("hitbox.collision-normal") ||
                                 enabled("hitbox.collision-distance");
    float bestContactDist = 1e9f;
    float nearestDist = 1e9f;
    cocos2d::CCPoint nearestPoint{0.f, 0.f};
    bool hasNearest = false;
    int drawn = 0;
    const int budget = std::max(16, maxBoxes);

    for (unsigned int i = 0; i < scanLimit && drawn < budget; ++i) {
        auto* raw = objects->objectAtIndex(i);
        if (!raw) continue;
        auto* object = static_cast<GameObject*>(raw);
        if (!object) continue;
        if (object->m_isStartPos) continue;
        const GameObjectType type = object->getType();
        if (type == GameObjectType::Decoration) continue;

        if (object->m_isTrigger) {
            if (!st.drawTriggers) continue;
            if (st.onlyRelevant && (st.relevanceScope == "Hazardous Only" ||
                                    (st.relevanceScope == "Near Player" &&
                                     rectDistanceToRect(playerRect, rectFromCC(object->getObjectRect())) >
                                         st.relevanceMargin) ||
                                    (st.relevanceScope == "On Screen" &&
                                     !rectVisible(rectFromCC(object->getObjectRect()), bounds, 20.f)))) {
                continue;
            }
            Rect tr = rectFromCC(object->getObjectRect());
            if (!rectValid(tr) || !rectVisible(tr, bounds, 20.f)) continue;
            float fade = 1.f;
            if (st.renderDistanceEnabled) {
                const float d = rectDistanceToRect(playerRect, tr);
                if (d > st.renderDistance) continue;
                if (st.fadeEdge) {
                    fade = clamp01(1.f - (d - st.renderDistance * 0.75f) / (st.renderDistance * 0.25f));
                }
            }
            drawTriggers(layer, st, object, tr, st.opacity * fade);
            ++drawn;
            continue;
        }

        const bool isSolidType = type == GameObjectType::Solid || type == GameObjectType::Breakable;
        const bool isSlopeType = type == GameObjectType::Slope;
        const bool isCollisionType = type == GameObjectType::CollisionObject;
        const bool isHazardType = type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard;
        const bool isSaw = isHazardType &&
                           (type == GameObjectType::AnimatedHazard || sawId(object->m_objectID));
        const bool isSpike = isHazardType && !isSaw;
        const bool isOrb = isOrbType(type);
        const bool isPortal = isPortalType(type);
        const bool isPad = isPadType(type);
        if (!isSolidType && !isSlopeType && !isCollisionType && !isHazardType && !isOrb && !isPortal && !isPad) {
            continue;
        }
        const bool invisibleObj = object->m_isInvisible || isCollisionType;
        if (!object->isVisible() && !invisibleObj) continue;

        Rect r = rectFromCC(object->getObjectRect());
        if (!rectValid(r)) continue;

        float fade = 1.f;
        const float distToPlayer = rectDistanceToRect(playerRect, r);
        if (st.renderDistanceEnabled) {
            if (!st.includeOffscreen && !rectVisible(r, bounds, 24.f)) continue;
            if (distToPlayer > st.renderDistance) continue;
            if (st.fadeEdge) {
                fade = clamp01(1.f - (distToPlayer - st.renderDistance * 0.75f) / (st.renderDistance * 0.25f));
            }
        } else if (!rectVisible(r, bounds, 160.f)) {
            continue;
        }

        const bool interactiveType = isOrb || isPortal || isPad;
        if (invisibleObj && !st.drawInvisible) continue;
        float relevanceDist = 0.f;
        if (!objectPassesRelevance(st, r, playerRect, bounds, isHazardType, interactiveType, relevanceDist)) {
            continue;
        }

        const float baseAlpha = st.opacity * fade * ((st.dimInactive && st.allowPlayer) ? 0.45f : 1.f);
        bool drawnThis = false;

        if (isSlopeType) {
            if (invisibleObj) {
                if (st.drawInvisible) drawSolidObject(st, object, r, baseAlpha, now, true, drawnThis);
            } else if (st.drawSlopes) {
                drawSlopeObject(st, object, r, baseAlpha, drawnThis);
            }
        } else if (isSolidType || isCollisionType) {
            if (invisibleObj) {
                if (st.drawInvisible) drawSolidObject(st, object, r, baseAlpha, now, true, drawnThis);
            } else if (st.drawBlocks) {
                drawSolidObject(st, object, r, baseAlpha, now, false, drawnThis);
            }
        } else if (isHazardType) {
            if (isSaw) {
                if (st.drawSaws) drawHazardObject(st, object, r, true, baseAlpha, now, drawnThis);
            } else if (isSpike) {
                if (st.drawSpikes) drawHazardObject(st, object, r, false, baseAlpha, now, drawnThis);
            } else if (st.drawOtherHazards) {
                drawHazardObject(st, object, r, false, baseAlpha, now, drawnThis);
            }
        } else {
            drawInteractiveObject(st, type, r, baseAlpha, drawnThis);
        }

        if (!drawnThis) continue;
        ++drawn;
        if (gFrameRects.size() < 512) gFrameRects.push_back(r);

        if (enabled("hitbox.object-centers")) {
            const bool solidOnly = bSetting("hitbox.object-centers", "solid-only", false);
            if (!solidOnly || isSolidType || isSlopeType || isCollisionType) {
                const float size = static_cast<float>(
                    std::clamp(fSetting("hitbox.object-centers", "size", 4.0), 1.0, 16.0));
                const cocos2d::CCPoint c{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
                const cocos2d::ccColor4F col = cf(st.centerColor, baseAlpha);
                drawLineNode({c.x - size, c.y}, {c.x + size, c.y}, 1.5f, col);
                drawLineNode({c.x, c.y - size}, {c.x, c.y + size}, 1.5f, col);
            }
        }

        if (isSolidType || isSlopeType || isHazardType) {
            cocos2d::CCPoint cp{0.f, 0.f};
            cocos2d::CCPoint n{0.f, 1.f};
            const float d = rectDistanceToRect(playerRect, r, &cp, &n);
            if (collectContacts) {
                if (d <= 0.75f && d < bestContactDist) {
                    sample.hasContact = true;
                    sample.contact = {cp.x, cp.y, n.x, n.y, now};
                    bestContactDist = d;
                }
                if (d < nearestDist) {
                    nearestDist = d;
                    nearestPoint = cp;
                    hasNearest = true;
                }
            }
            if (isHazardType && nearMissEnabled && d > 0.75f && d <= nearMissThreshold) {
                bool duplicate = false;
                for (auto const& marker : gNearMisses) {
                    if (std::hypot(marker.x - cp.x, marker.y - cp.y) < 6.f && now - marker.time < 0.4) {
                        duplicate = true;
                        break;
                    }
                }
                if (!duplicate) gNearMisses.push_back({cp.x, cp.y, now});
            }
        }
    }

    if (hasNearest) {
        sample.hasNearest = true;
        sample.nearestDist = nearestDist;
        sample.nearestPoint = nearestPoint;
    }
    return sample;
}

void drawCollisionOverlays(PlayLayer* layer, PlayerSnapshot const& pSnap, CollisionSample const& sample,
                           Style const& st, double now) {
    gContacts.erase(
        std::remove_if(gContacts.begin(), gContacts.end(),
                       [now](ContactMarker const& c) { return now - c.time > 1.5; }),
        gContacts.end());
    if (sample.hasContact) {
        gLastContact = sample.contact;
        gHasLastContact = true;
        gContacts.push_back(sample.contact);
        if (gContacts.size() > 32) gContacts.erase(gContacts.begin());
    }

    const bool pointOn = enabled("hitbox.collision-point");
    const bool normalOn = enabled("hitbox.collision-normal");
    if (pointOn || normalOn) {
        const float size = pointOn
            ? static_cast<float>(std::clamp(fSetting("hitbox.collision-point", "size", 4.0), 1.0, 16.0))
            : 4.f;
        const float arrowLength = static_cast<float>(
            std::clamp(fSetting("hitbox.collision-normal", "length", 18.0), 4.0, 64.0));
        const bool normalize = bSetting("hitbox.collision-normal", "normalize", true);
        auto drawOne = [&](ContactMarker const& c, float alpha) {
            if (alpha <= 0.02f) return;
            const cocos2d::CCPoint p{c.x, c.y};
            if (pointOn) {
                if (gDraw) gDraw->drawDot(localPoint(p), std::max(1.5f, size * 0.7f),
                                          cf(st.collisionColor, alpha));
                drawCircleNode(p, size * 1.8f, clearColor(), 1.4f, cf(st.collisionColor, alpha), 16);
            }
            if (normalOn) {
                const float len = normalize ? arrowLength : arrowLength * 1.5f;
                const cocos2d::CCPoint tip{c.x + c.nx * len, c.y + c.ny * len};
                drawArrow(p, tip, 1.6f, cf(st.collisionColor, alpha));
            }
        };
        if (gHasLastContact && now - gLastContact.time <= 1.5) {
            const bool lastOnly = bSetting("hitbox.collision-point", "show-last-only", true);
            if (lastOnly) {
                drawOne(gLastContact, st.opacity);
            } else {
                for (auto const& c : gContacts) {
                    const float fade = clamp01(1.5f - static_cast<float>(now - c.time));
                    drawOne(c, st.opacity * fade);
                }
            }
        }
    }

    if (enabled("hitbox.near-misses")) {
        const int maxMarkers = std::clamp(iSetting("hitbox.near-misses", "max-markers", 16), 1, 128);
        gNearMisses.erase(
            std::remove_if(gNearMisses.begin(), gNearMisses.end(),
                           [now](NearMissMarker const& m) { return now - m.time > 1.5; }),
            gNearMisses.end());
        while (static_cast<int>(gNearMisses.size()) > maxMarkers) gNearMisses.erase(gNearMisses.begin());
        const bool flash = bSetting("hitbox.near-misses", "flash", true);
        for (auto const& m : gNearMisses) {
            const float age = clamp01(1.5f - static_cast<float>(now - m.time));
            const float pulse = flash ? (0.65f + 0.35f * static_cast<float>(0.5 + 0.5 * std::sin(now * 14.0))) : 1.f;
            const cocos2d::ccColor4F col = cf(st.collisionColor, st.opacity * age * pulse);
            drawCircleNode({m.x, m.y}, 6.f, clearColor(), 1.8f, col, 16);
            if (gDraw) gDraw->drawDot(localPoint({m.x, m.y}), 2.f, col);
        }
    }

    if (enabled("hitbox.collision-distance")) {
        if (sample.hasNearest) {
            const float hz = static_cast<float>(
                std::clamp(fSetting("hitbox.collision-distance", "update-hz", 60.0), 1.0, 240.0));
            if (!gHasCollisionPoint || gLastDistanceUpdate < 0.0 ||
                now - gLastDistanceUpdate >= 1.0 / static_cast<double>(hz)) {
                gCollisionDistance = sample.nearestDist;
                gCollisionPoint = sample.nearestPoint;
                gHasCollisionPoint = true;
                gLastDistanceUpdate = now;
            }
        } else if (gLastDistanceUpdate >= 0.0 && now - gLastDistanceUpdate > 0.2) {
            gHasCollisionPoint = false;
        }
        if (gHasCollisionPoint && pSnap.valid) {
            const cocos2d::ccColor4F col = cf(st.collisionColor, st.opacity * 0.85f);
            drawDashedLine({pSnap.x, pSnap.y}, gCollisionPoint, 1.2f, col, 5.f, 4.f);
            if (gDraw) gDraw->drawDot(localPoint(gCollisionPoint), 2.2f, col);
            if (bSetting("hitbox.collision-distance", "show-label", true)) {
                const std::string text = "Dist " + formatFixed(gCollisionDistance, 1) + "px";
                drawLabel(text, {gCollisionPoint.x, gCollisionPoint.y + 8.f}, 0.55f, st.collisionColor,
                          st.opacity, true);
            }
        }
    }
    (void)layer;
}

std::string makeStartPosLabel(StartPosObject* sp, Rect const& r, int index, double endX, PlayerObject* player) {
    const bool labelsModule = enabled("startpos.labels");
    const bool percentModule = enabled("startpos.percentage");
    const bool numberModule = enabled("startpos.number");
    const bool coordsModule = enabled("startpos.coordinates");

    const int pctDecimals = percentModule ? std::clamp(iSetting("startpos.percentage", "decimals", 1), 0, 4) : 1;
    const bool pctSign = percentModule ? bSetting("startpos.percentage", "show-percent-sign", true) : true;
    const double centerX = r.x + r.w * 0.5f;
    const double pct = endX > 1.0 ? std::clamp(centerX / endX * 100.0, 0.0, 100.0) : 0.0;
    const std::string pctText = formatFixed(pct, pctDecimals) + (pctSign ? "%" : "");

    const bool zeroBased = numberModule &&
        sSetting("startpos.number", "base", "1-based") == "0-based";
    const bool showPrefix = numberModule ? bSetting("startpos.number", "show-prefix", true) : true;
    const int displayIndex = zeroBased ? index : index + 1;
    const std::string indexText = (showPrefix ? "SP " : "") + std::to_string(displayIndex);

    std::string name = "StartPos " + std::to_string(index + 1);
    if (sp && sp->m_startSettings && !sp->m_startSettings->m_startPosName.empty()) {
        name = sp->m_startSettings->m_startPosName;
    }

    std::string primary;
    if (labelsModule) {
        const std::string fmt = sSetting("startpos.labels", "format", "Percentage");
        if (fmt == "Name") primary = name;
        else if (fmt == "Index") primary = indexText;
        else if (fmt == "Name + Percentage") primary = name + " " + pctText;
        else primary = pctText;
    } else if (percentModule) {
        primary = pctText;
    } else if (numberModule) {
        primary = indexText;
    }

    if (coordsModule) {
        const std::string fmt = sSetting("startpos.coordinates", "format", "Pixels");
        const int decimals = std::clamp(iSetting("startpos.coordinates", "decimals", 1), 0, 4);
        const double x = r.x + r.w * 0.5f;
        const double y = r.y + r.h * 0.5f;
        const std::string pixels = formatFixed(x, decimals) + ", " + formatFixed(y, decimals);
        const std::string blocks = formatFixed(x / 30.0, decimals) + ", " + formatFixed(y / 30.0, decimals);
        std::string coords;
        if (fmt == "Block Units") coords = blocks + " blk";
        else if (fmt == "Both") coords = pixels + " px | " + blocks + " blk";
        else coords = pixels + " px";
        if (bSetting("startpos.coordinates", "show-velocity", false) && player) {
            const double vx = static_cast<double>(player->m_playerSpeed) * 311.58;
            const double vy = player->m_yVelocity;
            coords += " v=" + formatFixed(std::hypot(vx, vy), 0);
        }
        if (!primary.empty()) primary += "\n";
        primary += coords;
    }
    return primary;
}

void drawStartPosMarkers(PlayLayer* layer, Style const& st, PlayerObject* player) {
    if (!layer) return;
    CCArray* arr = layer->m_startPosObjects;
    if (!arr) return;
    const unsigned int count = std::min(arr->count(), 128u);
    if (count == 0) return;
    const double endX = layer->m_endXPosition > 1.f ? static_cast<double>(layer->m_endXPosition)
                                                    : static_cast<double>(layer->m_levelLength);
    const bool labelsModule = enabled("startpos.labels");
    const float fontScale = labelsModule
        ? static_cast<float>(std::clamp(fSetting("startpos.labels", "font-scale", 1.0), 0.5, 2.0))
        : 1.0f;
    const bool outline = labelsModule ? bSetting("startpos.labels", "show-outline", true) : true;
    const SceneBounds bounds = computeSceneBounds(layer);
    const Color color = st.interactiveColor;
    const bool fillAllowed = st.fillEnabled;
    for (unsigned int i = 0; i < count; ++i) {
        auto* raw = arr->objectAtIndex(i);
        if (!raw) continue;
        auto* sp = static_cast<StartPosObject*>(raw);
        if (!sp) continue;
        Rect r = rectFromCC(sp->getObjectRect());
        if (!rectValid(r)) continue;
        if (!rectVisible(r, bounds, 60.f)) continue;
        drawAxisRect(r, cf(color, fillAllowed ? st.fillOpacity * st.opacity : 0.f), st.outlineWidth,
                     cf(color, st.opacity));
        const cocos2d::CCPoint center{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
        if (gDraw) gDraw->drawDot(localPoint(center), 2.f, cf(st.centerColor, st.opacity));
        const std::string text = makeStartPosLabel(sp, r, static_cast<int>(i), endX, player);
        if (!text.empty()) {
            const float scale = 0.55f * fontScale;
            const float lines = static_cast<float>(std::count(text.begin(), text.end(), '\n') + 1);
            const cocos2d::CCPoint labelPos{center.x, r.y + r.h + 10.f + (lines - 1.f) * 6.f * fontScale};
            drawLabel(text, labelPos, scale, color, st.opacity, outline);
        }
    }
}

void drawPracticeMarkers(PlayLayer* layer, PlayerSnapshot const& pSnap, Style const& st, double now) {
    if (!enabled("hitbox.during-practice") || !layer->m_isPracticeMode) return;
    const bool showCheckpoints = bSetting("hitbox.during-practice", "show-checkpoints", true);
    const bool showRespawnPath = bSetting("hitbox.during-practice", "show-respawn-path", false);
    cocos2d::CCPoint lastCheckpoint{0.f, 0.f};
    bool hasCheckpoint = false;

    if (showCheckpoints && layer->m_checkpointArray) {
        CCArray* arr = layer->m_checkpointArray;
        const unsigned int count = std::min(arr->count(), 64u);
        for (unsigned int i = 0; i < count; ++i) {
            auto* raw = arr->objectAtIndex(i);
            if (!raw) continue;
            auto* cp = static_cast<CheckpointObject*>(raw);
            if (!cp) continue;
            Rect r{};
            if (cp->m_physicalCheckpointObject) {
                r = rectFromCC(cp->m_physicalCheckpointObject->getObjectRect());
            } else if (cp->m_player1Checkpoint) {
                const cocos2d::CCPoint p = cp->m_player1Checkpoint->m_position;
                r = {p.x - 15.f, p.y - 15.f, 30.f, 30.f};
            }
            if (!rectValid(r)) continue;
            const cocos2d::ccColor4F col = cf(st.triggerColor, st.opacity);
            drawAxisRect(r, cf(st.triggerColor, st.fillEnabled ? st.fillOpacity * st.opacity * 0.6f : 0.f),
                         st.outlineWidth, col);
            const cocos2d::CCPoint center{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
            drawCircleNode(center, std::min(r.w, r.h) * 0.35f, clearColor(), 1.4f,
                           cf(st.centerColor, st.opacity), 16);
            lastCheckpoint = center;
            hasCheckpoint = true;
        }
    }
    if (showRespawnPath && hasCheckpoint && pSnap.valid) {
        drawDashedLine({lastCheckpoint.x, lastCheckpoint.y}, {pSnap.x, pSnap.y}, 1.4f,
                       cf(st.triggerColor, st.opacity * 0.8f), 8.f, 5.f);
    }
    (void)now;
}

void runOverlay(PlayLayer* layer, float dt) {
    if (!layer) return;
    ++gFrameId;
    gLabelCursor = 0;
    const bool master = enabled("hitbox.master");
    const bool startposModules = enabled("startpos.labels") || enabled("startpos.percentage") ||
                                 enabled("startpos.number") || enabled("startpos.coordinates");
    if (!master && !startposModules) {
        if (gDraw) gDraw->clear();
        hideUnusedLabels();
        return;
    }
    const bool paused = layer->m_isPaused;
    const bool pausedModule = enabled("hitbox.while-paused");
    const bool practiceModule = enabled("hitbox.during-practice");
    const bool practiceActive = practiceModule && layer->m_isPracticeMode;
    bool hideHitbox = !master;
    const bool forcePaused = paused && pausedModule && bSetting("hitbox.while-paused", "force-visible", true);
    if (master && practiceModule && !layer->m_isPracticeMode && !forcePaused) hideHitbox = true;
    if (master && paused && !pausedModule) hideHitbox = true;

    ensureNodes(layer);
    if (!gDraw) return;
    gDraw->clear();
    Style st = makeStyle(layer);

    PlayerObject* p1 = layer->m_player1;
    PlayerObject* p2 = layer->m_player2;
    const double now = nowSeconds();
    const bool deathModule = enabled("hitbox.on-death");
    const bool freezeFrame = deathModule ? bSetting("hitbox.on-death", "freeze-frame", true) : true;

    if (!paused && p1 && !p1->m_isDead) {
        PlayerSnapshot cur = capturePlayer(layer, p1, st);
        if (cur.valid) {
            gPrevPlayer = gLastPlayer;
            gLastPlayer = cur;
            const int interval = std::clamp(iSetting("hitbox.trail", "interval", 1), 1, 16);
            gTrailAccum += std::max(0.f, dt) * 240.f;
            int guard = 0;
            while (gTrailAccum >= static_cast<float>(interval) && guard < 8) {
                gTrailAccum -= static_cast<float>(interval);
                gTrail.push_back({cur.x, cur.y, cur.rotation, cur.halfW, cur.halfH});
                ++guard;
            }
            if (gTrailAccum > static_cast<float>(interval) * 8.f) gTrailAccum = 0.f;
            const int tickLength = enabled("hitbox.trail-length")
                ? std::clamp(iSetting("hitbox.trail-length", "ticks", 24), 2, 240)
                : 24;
            const int maxSamples = std::max(2, (tickLength + interval - 1) / interval) + 1;
            while (static_cast<int>(gTrail.size()) > maxSamples) gTrail.erase(gTrail.begin());
        }
    }

    bool deathVisible = false;
    if (gDeathActive) {
        const double duration = deathModule
            ? std::clamp(fSetting("hitbox.on-death", "duration", 1.0), 0.1, 10.0)
            : 1.0;
        if (now - gDeathTime <= duration) deathVisible = true;
        else gDeathActive = false;
    }
    const bool useFrozen = deathVisible && freezeFrame && gDeadSnap.valid;
    if (p1 && p1->m_isDead && !deathVisible) hideHitbox = true;

    const SceneBounds bounds = computeSceneBounds(layer);
    const PlayerSnapshot snap = useFrozen ? gDeadSnap
        : (gLastPlayer.valid ? gLastPlayer : capturePlayer(layer, p1, st));

    const int maxBoxes = std::clamp(iSetting("hitbox.master", "max-hitboxes", 2048), 64, 10000);

    if (!hideHitbox) {
        if (paused && pausedModule && bSetting("hitbox.while-paused", "dim-world", true) && bounds.valid) {
            const Rect screenR{bounds.minX, bounds.minY, bounds.maxX - bounds.minX, bounds.maxY - bounds.minY};
            drawAxisRect(screenR, {0.f, 0.f, 0.f, 0.45f}, 0.f, clearColor());
        }
        // Swap previous frame rect storage.
        gPrevRects = std::move(gFrameRects);
        gFrameRects.clear();

        CollisionSample sample;
        if (st.allowObjects && snap.valid) {
            sample = drawObjects(layer, snap, st, bounds, now, maxBoxes - 4);
        }
        if (st.allowPlayer) {
            if (useFrozen) drawPlayerHitboxes(layer, st, true, p1, p2, now);
            else drawPlayerHitboxes(layer, st, false, p1, p2, now);
        }
        if (enabled("hitbox.trail") && !useFrozen) drawTrails(layer, st);
        if (enabled("hitbox.previous-frame")) drawPreviousFrame(layer, st);
        if (st.allowObjects || st.allowPlayer) drawCollisionOverlays(layer, snap, sample, st, now);
        if (practiceActive) drawPracticeMarkers(layer, snap, st, now);
        if (deathVisible && deathModule && bSetting("hitbox.on-death", "include-death-effect", false) &&
            gDeadSnap.valid) {
            const double duration = std::clamp(fSetting("hitbox.on-death", "duration", 1.0), 0.1, 10.0);
            const float t = clamp01(static_cast<float>((now - gDeathTime) / duration));
            const float radius = 18.f + 110.f * t;
            const cocos2d::ccColor4F col = cf(st.hazardColor, st.opacity * (1.f - t));
            drawCircleNode({gDeadSnap.x, gDeadSnap.y}, radius, clearColor(), 2.f, col, 32);
            if (gDraw) gDraw->drawDot(localPoint({gDeadSnap.x, gDeadSnap.y}), 4.f, col);
        }
    }

    const bool startposPracticeHitbox = master && practiceActive && !hideHitbox &&
                                        bSetting("hitbox.during-practice", "show-start-positions", true);
    if (startposModules || startposPracticeHitbox) {
        drawStartPosMarkers(layer, st, p1);
    }
    hideUnusedLabels();
}

} // namespace

} // namespace pulse::runtime::hitboxdetail

using namespace geode::prelude;
using namespace pulse::runtime;
using namespace pulse::runtime::hitboxdetail;

class $modify(PulseHitboxPlayLayer, PlayLayer) {
public:
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        runOverlay(this, dt);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        resetTransientState();
        runOverlay(this, 0.f);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (enabled("hitbox.on-death") && player && (!this->m_player1 || player == this->m_player1)) {
            gDeathActive = true;
            gDeathTime = nowSeconds();
            if (bSetting("hitbox.on-death", "freeze-frame", true)) {
                gDeadSnap = capturePlayer(this, player, makeStyle(this));
            }
        }
        PlayLayer::destroyPlayer(player, object);
        runOverlay(this, 0.f);
    }

    void pauseGame(bool unfocused) {
        PlayLayer::pauseGame(unfocused);
        runOverlay(this, 0.f);
    }

    void resume() {
        PlayLayer::resume();
        runOverlay(this, 0.f);
    }

    void onExit() {
        destroyNodes();
        gLayer = nullptr;
        PlayLayer::onExit();
    }
};
