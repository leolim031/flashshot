#pragma once
#include "common.h"

// Pure selection geometry: no window or graphics dependencies (unit tested).
enum class SnipMode { Rect = 0, Window = 1, Fullscreen = 2, Freeform = 3 };
enum class Grip { None, Move, L, T, R, B, LT, RT, LB, RB };

// Rectangle covering both end pixels of a drag.
RectI RectFromPoints(int x0, int y0, int x1, int y1);
// Which part of the selection is under (x, y); `tol` is the grab distance around edges.
Grip HitGrip(const RectI& sel, int x, int y, int tol);
// Selection after dragging `g` by (dx, dy) from `start`, kept inside `bounds` and at least 1x1.
RectI DragGrip(const RectI& start, Grip g, int dx, int dy, const RectI& bounds);
RectI BoundsOfPoints(const std::vector<POINT>& pts);
bool PointInPolygon(const std::vector<POINT>& poly, double x, double y);   // even-odd rule
// Index of the rect containing (x, y), else of the nearest one; -1 when the list is empty.
int NearestRect(const std::vector<RectI>& rects, double x, double y);
// Moves the w x h box at (x, y) the least distance that puts it inside `area` (left / top edge kept if too big).
void KeepInside(float& x, float& y, float w, float h, const RectI& area);
