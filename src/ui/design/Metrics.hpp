#pragma once

#include <algorithm>
#include <cmath>

namespace pulse::design {

// Centralised physical-pixel metrics for the floating panel interface.
// All values are physical screen pixels at 100% UI scale; convert to cocos
// points with toPt() using the live framebuffer pixels-per-point ratio. That
// keeps a 190 px panel 190 physical pixels wide at 1280x720 and 2560x1440
// alike, which is what makes the dense Mega-Hack-style layout readable.
struct Metrics {
    float uiScale = 1.f;
    float ppp = 2.25f;   // framebuffer pixels per cocos point
    float winW = 569.f;  // cocos points
    float winH = 320.f;

    // Reference dimensions (physical px at 1920x1080, before UI scale).
    float panelW = 270.f;
    float headerH = 23.f;
    float rowH = 20.f;
    float gapX = 6.f;
    float gapY = 6.f;
    float padX = 6.f;
    float padY = 2.f;
    float margin = 8.f;
    float checkbox = 14.f;
    float triW = 6.f;
    float fontHeader = 13.f;
    float fontRow = 13.f;
    float fontValue = 12.f;
    float fontSmall = 11.f;
    float popW = 250.f;
    float headerFontNative = 26.f;

    float s(float px) const { return px * uiScale; }
    float panelWpx() const { return s(panelW); }
    float headerHpx() const { return s(headerH); }
    float rowHpx() const { return s(rowH); }
    float gapXpx() const { return s(gapX); }
    float gapYpx() const { return s(gapY); }
    float padXpx() const { return s(padX); }
    float padYpx() const { return s(padY); }
    float marginPx() const { return s(margin); }
    float checkboxPx() const { return s(checkbox); }
    float popWpx() const { return s(popW); }

    float screenW() const { return winW * ppp; }
    float screenH() const { return winH * ppp; }

    float toPt(float px) const { return px / ppp; }
    float toPx(float pt) const { return pt * ppp; }

    // columnX = margin + i * (panelWidth + gap)
    int columns() const {
        const float avail = screenW() - 2.f * marginPx();
        const float step = panelWpx() + gapXpx();
        if (step <= 0.f) return 1;
        const int cols = static_cast<int>(std::floor((avail + gapXpx()) / step));
        return std::max(1, cols);
    }

    float columnX(int index) const { return marginPx() + static_cast<float>(index) * (panelWpx() + gapXpx()); }

    int columnAt(float xPx) const {
        const float step = panelWpx() + gapXpx();
        if (step <= 0.f) return 0;
        int col = static_cast<int>(std::floor((xPx - marginPx()) / step));
        return std::clamp(col, 0, columns() - 1);
    }
};

} // namespace pulse::design
