// Pure-logic unit tests. Build and run with: .\build.ps1 -Test
#include "common.h"
#include "overlay/select.h"
#include "canvas/guides.h"
#include "canvas/shape.h"
#include "ocr/ocr_text.h"
#include "i18n.h"
#include "list/list_logic.h"
#include <cstdio>

static int g_fail = 0, g_total = 0;
#define CHECK(cond)                                                    \
    do {                                                               \
        ++g_total;                                                     \
        if (!(cond)) {                                                 \
            ++g_fail;                                                  \
            printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);     \
        }                                                              \
    } while (0)

static void TestRectFromPoints() {
    CHECK((RectFromPoints(10, 20, 30, 40) == RectI{ 10, 20, 31, 41 }));
    CHECK((RectFromPoints(30, 40, 10, 20) == RectI{ 10, 20, 31, 41 }));
    CHECK((RectFromPoints(5, 5, 5, 5) == RectI{ 5, 5, 6, 6 }));
    CHECK((RectFromPoints(-10, 3, -20, 1) == RectI{ -20, 1, -9, 4 }));
}

static void TestHitGrip() {
    const RectI s{ 100, 100, 200, 180 };
    CHECK(HitGrip(s, 100, 100, 5) == Grip::LT);
    CHECK(HitGrip(s, 199, 100, 5) == Grip::RT);
    CHECK(HitGrip(s, 100, 179, 5) == Grip::LB);
    CHECK(HitGrip(s, 199, 179, 5) == Grip::RB);
    CHECK(HitGrip(s, 150, 97, 5) == Grip::T);
    CHECK(HitGrip(s, 150, 183, 5) == Grip::B);
    CHECK(HitGrip(s, 96, 140, 5) == Grip::L);
    CHECK(HitGrip(s, 203, 140, 5) == Grip::R);
    CHECK(HitGrip(s, 150, 140, 5) == Grip::Move);
    CHECK(HitGrip(s, 50, 140, 5) == Grip::None);
    CHECK(HitGrip(s, 150, 190, 5) == Grip::None);
    CHECK(HitGrip({}, 0, 0, 5) == Grip::None);
    // Tiny selection: both edges are within tolerance, the nearer one wins.
    const RectI tiny{ 10, 10, 14, 14 };
    CHECK(HitGrip(tiny, 10, 10, 5) == Grip::LT);
    CHECK(HitGrip(tiny, 13, 13, 5) == Grip::RB);
}

static void TestDragGrip() {
    const RectI b{ 0, 0, 1000, 800 };
    const RectI s{ 100, 100, 200, 180 };
    CHECK((DragGrip(s, Grip::Move, 10, -20, b) == RectI{ 110, 80, 210, 160 }));
    CHECK((DragGrip(s, Grip::Move, -500, -500, b) == RectI{ 0, 0, 100, 80 }));        // clamped, size kept
    CHECK((DragGrip(s, Grip::Move, 5000, 5000, b) == RectI{ 900, 720, 1000, 800 }));
    CHECK((DragGrip(s, Grip::R, 50, 999, b) == RectI{ 100, 100, 250, 180 }));         // dy ignored
    CHECK((DragGrip(s, Grip::LT, -20, -30, b) == RectI{ 80, 70, 200, 180 }));
    CHECK((DragGrip(s, Grip::RB, 5000, 5000, b) == RectI{ 100, 100, 1000, 800 }));
    // Left edge dragged past the right edge flips around the fixed right pixel (199).
    RectI f = DragGrip(s, Grip::L, 150, 0, b);
    CHECK(f.l == 199 && f.r == 251 && f.t == 100 && f.b == 180);
    RectI g = DragGrip(s, Grip::B, 0, -200, b);
    CHECK(g.t == 0 && g.b == 101);
    CHECK(!DragGrip(s, Grip::L, 100, 0, b).empty());
    CHECK((DragGrip(s, Grip::None, 9, 9, b) == s));
}

static void TestPolygon() {
    const std::vector<POINT> sq{ { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 } };
    CHECK(PointInPolygon(sq, 5, 5));
    CHECK(!PointInPolygon(sq, 15, 5));
    CHECK(!PointInPolygon(sq, 5, -1));
    const std::vector<POINT> tri{ { 0, 0 }, { 10, 0 }, { 0, 10 } };
    CHECK(PointInPolygon(tri, 2, 2));
    CHECK(!PointInPolygon(tri, 8, 8));
    CHECK((BoundsOfPoints(tri) == RectI{ 0, 0, 11, 11 }));
    CHECK(BoundsOfPoints({}).empty());
}

static void TestRectI() {
    CHECK((Intersect({ 0, 0, 10, 10 }, { 5, 5, 20, 20 }) == RectI{ 5, 5, 10, 10 }));
    CHECK(Intersect({ 0, 0, 10, 10 }, { 10, 0, 20, 10 }).empty());
    CHECK((RectI{ 0, 0, 10, 10 }.contains(9, 9)));
    CHECK(!(RectI{ 0, 0, 10, 10 }.contains(10, 9)));
}

static Shape Mk(ShapeKind k, std::initializer_list<D2D1_POINT_2F> pts, float width = 4.f) {
    Shape s;
    s.kind = k;
    s.pts = pts;
    s.width = width;
    return s;
}

static bool Near(float a, float b) { return std::fabs(a - b) < 0.01f; }

static void TestGeo() {
    using geo::Pt;
    CHECK(Near(geo::DistToSegment(Pt(5, 5), Pt(0, 0), Pt(10, 0)), 5));
    CHECK(Near(geo::DistToSegment(Pt(-3, 4), Pt(0, 0), Pt(10, 0)), 5));      // beyond the start: distance to the endpoint
    CHECK(Near(geo::DistToSegment(Pt(3, 4), Pt(0, 0), Pt(0, 0)), 5));        // degenerate segment

    const Shape line = Mk(ShapeKind::Line, { Pt(0, 0), Pt(100, 0) });
    CHECK(geo::Hit(line, Pt(50, 3), 2));
    CHECK(!geo::Hit(line, Pt(50, 10), 2));
    CHECK(!geo::Hit(line, Pt(120, 0), 2));

    const Shape rect = Mk(ShapeKind::Rect, { Pt(100, 100), Pt(300, 200) });
    CHECK(geo::Hit(rect, Pt(100, 150), 3));     // on the outline
    CHECK(geo::Hit(rect, Pt(200, 201), 3));
    CHECK(!geo::Hit(rect, Pt(200, 150), 3));    // hollow interior
    CHECK(!geo::Hit(rect, Pt(320, 150), 3));

    const Shape ell = Mk(ShapeKind::Ellipse, { Pt(0, 0), Pt(200, 100) });
    CHECK(geo::Hit(ell, Pt(0, 50), 3));         // leftmost point of the outline
    CHECK(geo::Hit(ell, Pt(100, 0), 3));
    CHECK(!geo::Hit(ell, Pt(100, 50), 3));      // centre
    CHECK(!geo::Hit(ell, Pt(2, 2), 3));         // bounding-box corner is outside the ellipse

    const Shape pen = Mk(ShapeKind::Pen, { Pt(0, 0), Pt(10, 10), Pt(20, 0) });
    CHECK(geo::Hit(pen, Pt(10, 9), 2));
    CHECK(!geo::Hit(pen, Pt(10, 0), 2));
    const Shape dot = Mk(ShapeKind::Pen, { Pt(5, 5) }, 6.f);
    CHECK(geo::Hit(dot, Pt(7, 5), 1));
    CHECK(!geo::Hit(dot, Pt(12, 5), 1));

    Shape num = Mk(ShapeKind::Number, { Pt(50, 50) }, 30.f);
    CHECK(geo::Hit(num, Pt(60, 50), 0));
    CHECK(!geo::Hit(num, Pt(70, 50), 0));
    D2D1_RECT_F nb = geo::Box(num);
    CHECK(Near(nb.left, 35) && Near(nb.bottom, 65));

    const Shape box = Mk(ShapeKind::MosaicRect, { Pt(10, 10), Pt(50, 40) });
    CHECK(geo::Hit(box, Pt(30, 25), 0));        // filled kinds hit anywhere inside
    CHECK(!geo::Hit(box, Pt(60, 25), 2));

    // Bounds include half the stroke width.
    D2D1_RECT_F b = geo::Bounds(rect);
    CHECK(Near(b.left, 98) && Near(b.top, 98) && Near(b.right, 302) && Near(b.bottom, 202));

    Shape moved = geo::Translate(rect, 10, -5);
    CHECK(Near(moved.pts[0].x, 110) && Near(moved.pts[1].y, 195));

    // Scaling a stroke to a box twice as wide, same height, shifted.
    Shape scaled = geo::MapBox(pen, geo::Box(pen), D2D1::RectF(100, 100, 140, 110));
    CHECK(Near(scaled.pts[0].x, 100) && Near(scaled.pts[1].x, 120) && Near(scaled.pts[2].x, 140));
    CHECK(Near(scaled.pts[1].y, 110) && Near(scaled.pts[2].y, 100));
    // Mirroring through a flipped target box.
    Shape flipped = geo::MapBox(rect, geo::Box(rect), D2D1::RectF(300, 100, 100, 200));
    CHECK(Near(flipped.pts[0].x, 300) && Near(flipped.pts[1].x, 100));
    // Numbers keep their size and only move.
    Shape numMoved = geo::MapBox(num, geo::Box(num), D2D1::RectF(100, 100, 400, 400));
    CHECK(Near(numMoved.pts[0].x, 115) && Near(numMoved.width, 30));

    // Cross mark: both diagonals hit, the gaps between them do not; the stroke follows the size.
    const Shape cross = Mk(ShapeKind::Cross, { Pt(100, 100), Pt(140, 140) }, 6.f);
    CHECK(geo::Hit(cross, Pt(110, 110), 1));
    CHECK(geo::Hit(cross, Pt(110, 130), 1));     // the other diagonal
    CHECK(!geo::Hit(cross, Pt(120, 102), 1));    // between the arms
    D2D1_RECT_F cb = geo::Bounds(cross);
    CHECK(Near(cb.left, 97) && Near(cb.bottom, 143));
    Shape big = geo::ResizeAboutCentre(cross, 80);
    CHECK(Near(big.pts[0].x, 80) && Near(big.pts[1].y, 160) && Near(big.width, 12));
    Shape wide = geo::MapBox(cross, geo::Box(cross), D2D1::RectF(0, 0, 200, 20));   // stroke follows the shorter side
    CHECK(Near(wide.pts[1].x, 200) && Near(wide.width, 3));
    Shape same = geo::ResizeAboutCentre(Mk(ShapeKind::Cross, { Pt(5, 5), Pt(5, 5) }), 50);   // degenerate: unchanged
    CHECK(Near(same.pts[1].x, 5));

    // Check mark: short arm down to the elbow, long arm up to the top-right corner region.
    const Shape check = Mk(ShapeKind::Check, { Pt(0, 0), Pt(100, 100) }, 8.f);
    const auto cp = geo::CheckPoints(check);
    CHECK(Near(cp[0].x, 0) && Near(cp[0].y, 52) && Near(cp[1].x, 37) && Near(cp[1].y, 90) && Near(cp[2].x, 100) && Near(cp[2].y, 10));
    CHECK(geo::Hit(check, Pt(37, 90), 1));       // elbow
    CHECK(geo::Hit(check, Pt(68, 50), 2));       // on the long arm
    CHECK(!geo::Hit(check, Pt(20, 20), 2));      // empty corner of the box
    CHECK(geo::IsMark(ShapeKind::Check) && geo::IsMark(ShapeKind::Cross) && !geo::IsMark(ShapeKind::Rect));
    Shape bigCheck = geo::ResizeAboutCentre(check, 200);
    CHECK(Near(bigCheck.pts[0].x, -50) && Near(bigCheck.pts[1].x, 150) && Near(bigCheck.width, 16));

    // Shift constraints.
    D2D1_POINT_2F c = geo::Constrain(ShapeKind::Line, Pt(0, 0), Pt(100, 8));
    CHECK(Near(c.y, 0) && c.x > 99);
    c = geo::Constrain(ShapeKind::Arrow, Pt(0, 0), Pt(70, 80));
    CHECK(std::fabs(c.x - c.y) < 0.01f);
    c = geo::Constrain(ShapeKind::Rect, Pt(10, 10), Pt(60, -20));
    CHECK(Near(c.x, 60) && Near(c.y, -40));
}

static void TestTextStyle() {
    // Font size presets and wheel steps.
    CHECK(geo::StepFontSize(24, 1) == 28);
    CHECK(geo::StepFontSize(24, -1) == 20);
    CHECK(geo::StepFontSize(25, -1) == 24);   // off-preset sizes snap to the neighbouring preset
    CHECK(geo::StepFontSize(25, 1) == 28);
    CHECK(geo::StepFontSize(8, -1) == geo::kMinFontSize);
    CHECK(geo::StepFontSize(geo::kMaxFontSize, 1) == geo::kMaxFontSize);
    CHECK(geo::WheelFontSize(10, 1) == 11);    // at least one per notch
    CHECK(geo::WheelFontSize(100, 1) == 110);
    CHECK(geo::WheelFontSize(100, -1) == 91);
    CHECK(geo::WheelFontSize(7, -5) == geo::kMinFontSize);
    CHECK(geo::WheelFontSize(390, 3) == geo::kMaxFontSize);

    // The outline is a fraction of the font size, so it grows with the text, with a 1 px floor.
    Shape t;
    t.kind = ShapeKind::Text;
    t.text = L"hi";
    t.fontSize = 40;
    t.pts = { geo::Pt(10, 10), geo::Pt(60, 60) };
    CHECK(geo::TextOutlineWidth(t) == 0);
    CHECK((geo::Bounds(t).left == 10 && geo::Bounds(t).bottom == 60));
    t.outline = 0.1f;
    CHECK(std::fabs(geo::TextOutlineWidth(t) - 4.f) < 1e-4f);
    CHECK(std::fabs(geo::Bounds(t).left - 6.f) < 1e-4f && std::fabs(geo::Bounds(t).bottom - 64.f) < 1e-4f);
    t.fontSize = 80;
    CHECK(std::fabs(geo::TextOutlineWidth(t) - 8.f) < 1e-4f);
    t.fontSize = 5;
    CHECK(geo::TextOutlineWidth(t) == 1.f);

    // Auto-width text only moves on a box resize; a text box takes the new box (normalised, at least one em wide).
    t.fontSize = 20;
    Shape moved = geo::MapBox(t, geo::Box(t), D2D1::RectF(100, 100, 300, 300));
    CHECK((moved.pts[0].x == 100 && moved.pts[1].x == 150 && moved.boxW == 0));
    Shape box = t;
    box.boxW = 50;
    box.boxH = 50;
    Shape wide = geo::MapBox(box, geo::Box(box), D2D1::RectF(10, 10, 210, 40));
    CHECK((wide.boxW == 200 && wide.boxH == 30 && wide.pts[0].x == 10 && wide.pts[1].x == 210 && wide.pts[1].y == 40));
    Shape flipped = geo::MapBox(box, geo::Box(box), D2D1::RectF(60, 60, 0, 0));
    CHECK((flipped.pts[0].x == 0 && flipped.pts[0].y == 0 && flipped.boxW == 60));
    Shape narrow = geo::MapBox(box, geo::Box(box), D2D1::RectF(10, 10, 12, 80));
    CHECK(narrow.boxW == 20);
    Shape shifted = geo::Translate(wide, 5, 5);
    CHECK((shifted.boxW == 200 && shifted.pts[0].x == 15));

    // Vertical alignment places the text inside a box taller than it; auto-width text has no spare height.
    Shape tall = box;
    tall.pts = { geo::Pt(0, 0), geo::Pt(50, 100) };
    CHECK(geo::TextOffsetY(tall, 40) == 0);
    tall.alignV = 1;
    CHECK(geo::TextOffsetY(tall, 40) == 30);
    tall.alignV = 2;
    CHECK(geo::TextOffsetY(tall, 40) == 60);
    CHECK(geo::TextOffsetY(tall, 120) == 0);   // text taller than the box: from the top
    Shape tallMoved = geo::Translate(tall, 3, 3);
    CHECK((tallMoved.alignV == 2 && geo::TextOffsetY(tallMoved, 40) == 60));
    Shape free = t;
    free.alignV = 2;
    CHECK(geo::TextOffsetY(free, 10) == 0);
}

// Every string exists in both languages, and both carry the same printf specifiers in the same order.
static std::wstring Specifiers(const wchar_t* s) {
    std::wstring r;
    for (; *s; ++s)
        if (*s == L'%' && s[1]) r += *++s;
    return r;
}

static void TestStrings() {
    for (int i = 0; i < (int)S::Count; ++i) {
        const wchar_t* zh = i18n::Get((S)i, Lang::Zh);
        const wchar_t* en = i18n::Get((S)i, Lang::En);
        CHECK(zh && *zh && en && *en);
        CHECK(Specifiers(zh) == Specifiers(en));
    }
    CHECK(Specifiers(i18n::Get(S::SetHotkeyFailed, Lang::En)) == L"s");
    CHECK(i18n::FromConfig(0) == Lang::Zh && i18n::FromConfig(1) == Lang::En && i18n::FromConfig(7) == Lang::En);
    i18n::SetLang(Lang::En);
    CHECK(std::wstring(T(S::ToolPen)) == L"Pen");
    i18n::SetLang(Lang::Zh);
    CHECK(std::wstring(T(S::ToolPen)) == L"画笔");
}

static void TestDocument() {
    Document d;
    auto add = [&](int n) {
        DocState before = d.cur;
        Shape s = Mk(ShapeKind::Number, { geo::Pt(0, 0) });
        s.number = n;
        d.cur.shapes.push_back(std::make_shared<const Shape>(s));
        d.PushUndo(before);
    };
    CHECK(geo::NextNumber(d.cur) == 1);
    add(1);
    add(2);
    add(3);
    CHECK(geo::NextNumber(d.cur) == 4);
    CHECK(d.cur.shapes.size() == 3 && d.CanUndo() && !d.CanRedo());
    CHECK(d.Undo() && d.cur.shapes.size() == 2);
    CHECK(d.Undo() && d.cur.shapes.size() == 1);
    CHECK(d.Redo() && d.cur.shapes.size() == 2 && d.cur.shapes.back()->number == 2);
    add(9);                                  // a new edit discards the redo branch
    CHECK(!d.CanRedo() && d.cur.shapes.size() == 3 && d.cur.shapes.back()->number == 9);
    CHECK(geo::NextNumber(d.cur) == 10);
    CHECK(d.Undo() && d.Undo() && d.Undo() && d.cur.shapes.empty());
    CHECK(!d.Undo());
    CHECK(geo::HitTop(d.cur, geo::Pt(0, 0), 5) == -1);
    d.Redo();
    d.Redo();
    CHECK(geo::HitTop(d.cur, geo::Pt(0, 0), 5) == 1);   // topmost of two stacked shapes
    d.Reset();
    CHECK(d.cur.shapes.empty() && !d.CanUndo() && !d.CanRedo());
}

static void TestGuides() {
    using geo::Pt;
    RulerGuide r;
    r.c = Pt(100, 100);
    r.angle = 0;
    r.halfLen = 50;
    r.halfThick = 10;
    CHECK(guide::InRuler(r, Pt(140, 105)));
    CHECK(!guide::InRuler(r, Pt(140, 115)));
    CHECK(!guide::InRuler(r, Pt(160, 100)));
    CHECK(guide::RulerSide(r, Pt(120, 85), 8) == -1);    // just above the top edge
    CHECK(guide::RulerSide(r, Pt(120, 114), 8) == 1);
    CHECK(guide::RulerSide(r, Pt(120, 100), 8) == 0);    // inside the body
    CHECK(guide::RulerSide(r, Pt(120, 60), 8) == 0);     // too far
    D2D1_POINT_2F s = guide::SnapToRuler(r, Pt(123, 70), -1, 2);
    CHECK(Near(s.x, 123) && Near(s.y, 88));              // top edge (90) minus half the stroke width

    // Rotated 90 degrees: the long axis is vertical.
    r.angle = 90;
    CHECK(guide::InRuler(r, Pt(105, 140)));
    CHECK(!guide::InRuler(r, Pt(140, 105)));
    D2D1_POINT_2F l = guide::ToLocal(r, Pt(100, 130));
    CHECK(Near(l.x, 30) && Near(l.y, 0));
    D2D1_POINT_2F back = guide::FromLocal(r, l);
    CHECK(Near(back.x, 100) && Near(back.y, 130));
    s = guide::SnapToRuler(r, Pt(60, 120), guide::RulerSide(r, Pt(86, 120), 8), 0);
    CHECK(Near(s.y, 120) && (Near(s.x, 90) || Near(s.x, 110)));

    ArcGuide a;
    a.c = Pt(0, 0);
    a.radius = 100;
    CHECK(guide::InArc(a, Pt(50, 50)));
    CHECK(!guide::InArc(a, Pt(80, 80)));
    CHECK(guide::NearArc(a, Pt(105, 0), 10));
    CHECK(!guide::NearArc(a, Pt(95, 0), 10));            // inside the disc
    CHECK(!guide::NearArc(a, Pt(130, 0), 10));
    D2D1_POINT_2F q = guide::SnapToArc(a, Pt(0, 300), 3);
    CHECK(Near(q.x, 0) && Near(q.y, 103));
}

static void TestOcrText() {
    using namespace ocrtext;
    CHECK(Tidy(L"\u4f60 \u597d \u4e16 \u754c") == L"\u4f60\u597d\u4e16\u754c");
    CHECK(Tidy(L"\u4f60 \u597d world") == L"\u4f60\u597d world");
    CHECK(Tidy(L"hello   world") == L"hello world");
    CHECK(Tidy(L"  padded  ") == L"padded");
    CHECK(Tidy(L"\u7b2c 3 \u7ae0") == L"\u7b2c 3 \u7ae0");
    CHECK(Tidy(L"\u5b8c\u6210 \uff0c \u597d") == L"\u5b8c\u6210\uff0c\u597d");   // full-width punctuation counts as CJK
    CHECK(Tidy(L"13 \uff1a 41") == L"13\uff1a41");
    CHECK(Tidy(L"1 \u00b7 5 \u5c0f\u65f6") == L"1.5 \u5c0f\u65f6");
    CHECK(Tidy(L"2 \u4e00 3 \u5206\u949f") == L"2-3 \u5206\u949f");
    CHECK(Tidy(L"\u7b2c \u4e00 \u7ae0") == L"\u7b2c\u4e00\u7ae0");   // a real "one" stays
    CHECK(HasCjk(L"abc\u4e2d") && !HasCjk(L"abc 123"));
    CHECK(CountCjkLetters(L"v1\uff0c5 \u4e2d\u6587") == 2);   // the full-width comma is not a letter
}

static void TestKeepOnMonitor() {
    // Left 2560x1440 beside a right 1920x1080 aligned to the top: the area under the right one is off-screen.
    const std::vector<RectI> mons{ { 0, 0, 2560, 1440 }, { 2560, 0, 4480, 1080 } };
    CHECK(NearestRect(mons, 100, 100) == 0);
    CHECK(NearestRect(mons, 3000, 500) == 1);
    CHECK(NearestRect(mons, 2600, 1300) == 0);   // dead zone, nearer the left monitor's edge
    CHECK(NearestRect(mons, 4000, 1100) == 1);   // dead zone, just under the right monitor
    CHECK(NearestRect({}, 0, 0) == -1);
    const std::vector<RectI> gap{ { 0, 0, 100, 100 }, { 104, 0, 200, 100 } };   // 4 px apart
    CHECK(NearestRect(gap, 101.75, 50) == 0);
    CHECK(NearestRect(gap, 102.25, 50) == 1);
    CHECK(NearestRect(gap, 99.5, 50) == 0);
    float x = 2400, y = 1070;
    KeepInside(x, y, 300, 60, mons[1]);
    CHECK(x == 2560 && y == 1020);
    x = -50, y = 1400;
    KeepInside(x, y, 300, 60, mons[0]);
    CHECK(x == 0 && y == 1380);
    x = 500, y = 500;
    KeepInside(x, y, 300, 60, mons[0]);
    CHECK(x == 500 && y == 500);
    x = 10, y = 10;
    KeepInside(x, y, 3000, 60, mons[1]);   // wider than the monitor: left edge wins
    CHECK(x == 2560);
}

// Real errors these catch: a click removing the wrong picture, the last row unreachable by scrolling.
static void TestShotGrid() {
    const ShotGrid g = ShotGrid::Make(7, 712, 540, 64, 1);
    CHECK(g.cols == 3);
    for (float scroll : { 0.f, g.maxScroll })
        for (int i = 0; i < 7; ++i) {
            const D2D1_RECT_F c = g.Cell(i, scroll);
            if (c.top >= 64) CHECK(g.Hit(c.left + 1, c.top + 1, scroll) == i);
            CHECK(c.left >= 0 && c.right <= 712);
        }
    CHECK(g.maxScroll > 0);
    CHECK(g.Cell(6, g.maxScroll).bottom <= 540);
    CHECK(g.Hit(g.Cell(0, 0).right + 1, 100, 0) == -1);      // the gap
    CHECK(g.Hit(g.Cell(0, 0).left + 1, 63, 40) == -1);       // scrolled under the toolbar
    CHECK(g.Hit(g.Cell(7, 0).left + 1, g.Cell(7, 0).top + 1, 0) == -1);   // free place after the last one
    CHECK(ShotGrid::Make(0, 712, 540, 64, 1).maxScroll == 0);
    CHECK(ShotGrid::Make(2, 712, 540, 64, 1).maxScroll == 0);
    CHECK(ShotGrid::Make(3, 100, 540, 64, 1).cols == 1);     // narrower than one cell
}

// Read back the way Windows does: a wrong terminator or offset loses pictures from the paste.
static void TestDropFiles() {
    std::vector<uint8_t> b = BuildDropFiles({ L"C:\\a b\\1.png", L"", L"D:\\\u622a\u56fe.png" });
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, b.size());
    memcpy(GlobalLock(h), b.data(), b.size());
    GlobalUnlock(h);
    CHECK(DragQueryFileW((HDROP)h, 0xFFFFFFFF, nullptr, 0) == 2);
    wchar_t p[MAX_PATH]{};
    DragQueryFileW((HDROP)h, 0, p, MAX_PATH);
    CHECK(std::wstring(p) == L"C:\\a b\\1.png");
    DragQueryFileW((HDROP)h, 1, p, MAX_PATH);
    CHECK(std::wstring(p) == L"D:\\\u622a\u56fe.png");
    GlobalFree(h);
    CHECK(BuildDropFiles({}).empty());
}

int main() {
    TestGuides();
    TestOcrText();
    TestGeo();
    TestDocument();
    TestTextStyle();
    TestStrings();
    TestRectFromPoints();
    TestHitGrip();
    TestDragGrip();
    TestPolygon();
    TestRectI();
    TestKeepOnMonitor();
    TestShotGrid();
    TestDropFiles();
    printf("%d checks, %d failed\n", g_total, g_fail);
    return g_fail ? 1 : 0;
}
