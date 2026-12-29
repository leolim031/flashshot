#pragma once
#include "common.h"

// Capture list: grid geometry and clipboard payload. No window dependencies: unit tested.

// Equal cells in rows, centred, scrolling below a fixed top band. All sizes in physical pixels.
struct ShotGrid {
    int count = 0, cols = 1;
    float cellW = 0, cellH = 0, gap = 0;
    float left = 0, top = 0;     // first cell with scroll 0
    float maxScroll = 0;

    static ShotGrid Make(int count, float viewW, float viewH, float topBand, float scale);
    D2D1_RECT_F Cell(int i, float scroll) const;
    int Hit(float x, float y, float scroll) const;   // cell under the point, -1 if none
};

// CF_HDROP payload: DROPFILES followed by a double-null-terminated list of wide paths.
std::vector<uint8_t> BuildDropFiles(const std::vector<std::wstring>& paths);
