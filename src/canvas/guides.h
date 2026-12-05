#pragma once
#include "common.h"

// Drawing aids (ruler, protractor): pure geometry, unit tested. Positions are document coordinates.

struct RulerGuide {
    D2D1_POINT_2F c{};        // centre
    float angle = 0;          // degrees, clockwise on screen
    float halfLen = 420, halfThick = 38;
};

struct ArcGuide {
    D2D1_POINT_2F c{};
    float radius = 190;
};

namespace guide {
// Ruler-local coordinates: x along the ruler, y across it.
D2D1_POINT_2F ToLocal(const RulerGuide& g, D2D1_POINT_2F p);
D2D1_POINT_2F FromLocal(const RulerGuide& g, D2D1_POINT_2F uv);
bool InRuler(const RulerGuide& g, D2D1_POINT_2F p);
// Which long edge a stroke starting at p should follow: -1 / +1, or 0 when p is not close enough.
int RulerSide(const RulerGuide& g, D2D1_POINT_2F p, float reach);
// p moved onto the chosen edge, offset outward by half the stroke width so the ink touches the ruler.
D2D1_POINT_2F SnapToRuler(const RulerGuide& g, D2D1_POINT_2F p, int side, float halfStroke);

bool InArc(const ArcGuide& g, D2D1_POINT_2F p);
bool NearArc(const ArcGuide& g, D2D1_POINT_2F p, float reach);   // just outside the rim
D2D1_POINT_2F SnapToArc(const ArcGuide& g, D2D1_POINT_2F p, float halfStroke);
}
