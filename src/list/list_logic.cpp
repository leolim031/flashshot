#include "common.h"
#include "list/list_logic.h"

ShotGrid ShotGrid::Make(int count, float viewW, float viewH, float topBand, float scale) {
    ShotGrid g;
    g.count = std::max(count, 0);
    g.cellW = 208 * scale;
    g.cellH = 146 * scale;
    g.gap = 12 * scale;
    const float margin = 16 * scale;
    g.cols = std::max(1, (int)((viewW - 2 * margin + g.gap) / (g.cellW + g.gap)));
    const float rowW = g.cols * (g.cellW + g.gap) - g.gap;
    g.left = std::round(std::max(margin, (viewW - rowW) / 2));
    g.top = topBand;
    const int rows = (g.count + g.cols - 1) / g.cols;
    const float bottom = g.top + rows * (g.cellH + g.gap) - g.gap + margin;
    g.maxScroll = rows > 0 ? std::max(0.f, std::ceil(bottom - viewH)) : 0.f;
    return g;
}

D2D1_RECT_F ShotGrid::Cell(int i, float scroll) const {
    const float x = left + (i % cols) * (cellW + gap), y = top + (i / cols) * (cellH + gap) - scroll;
    return D2D1::RectF(x, y, x + cellW, y + cellH);
}

int ShotGrid::Hit(float x, float y, float scroll) const {
    if (y < top) return -1;   // cells scrolled up under the toolbar band are not live
    for (int i = 0; i < count; ++i) {
        const D2D1_RECT_F c = Cell(i, scroll);
        if (x >= c.left && x < c.right && y >= c.top && y < c.bottom) return i;
    }
    return -1;
}

std::vector<uint8_t> BuildDropFiles(const std::vector<std::wstring>& paths) {
    std::wstring names;
    for (const auto& p : paths) {
        if (p.empty()) continue;   // an empty name would end the list early
        names += p;
        names.push_back(L'\0');
    }
    if (names.empty()) return {};
    names.push_back(L'\0');
    DROPFILES df{};
    df.pFiles = sizeof df;
    df.fWide = TRUE;
    std::vector<uint8_t> out(sizeof df + names.size() * sizeof(wchar_t));
    memcpy(out.data(), &df, sizeof df);
    memcpy(out.data() + sizeof df, names.data(), names.size() * sizeof(wchar_t));
    return out;
}
