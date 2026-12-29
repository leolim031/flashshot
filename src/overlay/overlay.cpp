#include "common.h"
#include "overlay/overlay.h"
#include "app.h"
#include "i18n.h"

using namespace ui;

namespace {
const wchar_t* kClass = L"FS_Overlay";
enum : int { kIdModeBase = 1, kIdClose = 10, kIdDelay = 11, kIdPicker = 12, kIdList = 13, kIdSave = 20, kIdCopy = 21, kIdCancel = 22, kIdOcr = 23, kIdOcrCopyAll = 24, kIdAddList = 25 };
enum : UINT_PTR { kTipTimer = 1, kCopyTimer = 2 };

const wchar_t* OwnTip(int id) {
    switch (id) {
    case kIdModeBase + 0: return T(S::ModeRect);
    case kIdModeBase + 1: return T(S::ModeWindow);
    case kIdModeBase + 2: return T(S::ModeFull);
    case kIdModeBase + 3: return T(S::ModeFree);
    case kIdDelay: return T(S::Delay);
    case kIdPicker: return T(S::Picker);
    case kIdList: return T(S::List);
    case kIdAddList: return T(S::ListAdd);
    case kIdClose:
    case kIdCancel: return T(S::CancelEsc);
    case kIdOcr: return T(S::Ocr);
    case kIdSave: return T(S::SaveCtrlS);
    case kIdCopy: return T(S::CopyEnter);
    default: return nullptr;
    }
}
}
static Grip HitDots(const RectI& s, int x, int y, float reach);

bool Overlay::Create(HINSTANCE inst) {
    WNDCLASSEXW wc{ sizeof wc };
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = WndProcS;
    wc.hInstance = inst;
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    hwnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP, kClass, L"Flashshot", WS_POPUP,
                            0, 0, 16, 16, nullptr, nullptr, inst, this);
    if (!hwnd_) return false;
    BOOL on = TRUE;
    DwmSetWindowAttribute(hwnd_, DWMWA_TRANSITIONS_FORCEDISABLED, &on, sizeof on);

    modeBar_.Add(kIdModeBase + 0, Icon::ModeRect, OwnTip(kIdModeBase + 0));
    modeBar_.Add(kIdModeBase + 1, Icon::ModeWindow, OwnTip(kIdModeBase + 1));
    modeBar_.Add(kIdModeBase + 2, Icon::ModeFull, OwnTip(kIdModeBase + 2));
    modeBar_.Add(kIdModeBase + 3, Icon::ModeFree, OwnTip(kIdModeBase + 3));
    modeBar_.AddSeparator();
    modeBar_.Add(kIdDelay, Icon::Timer, OwnTip(kIdDelay));
    modeBar_.Add(kIdPicker, Icon::Picker, OwnTip(kIdPicker));
    modeBar_.Add(kIdList, Icon::List, OwnTip(kIdList));
    modeBar_.AddSeparator();
    modeBar_.Add(kIdClose, Icon::Close, OwnTip(kIdClose));

    AddToolButtons(actionBar_, false);
    actionBar_.AddSeparator();
    actionBar_.Add(kIdOcr, Icon::Ocr, OwnTip(kIdOcr));
    actionBar_.Add(kIdSave, Icon::Save, OwnTip(kIdSave));
    actionBar_.Add(kIdAddList, Icon::AddList, OwnTip(kIdAddList));
    actionBar_.Add(kIdCancel, Icon::Close, OwnTip(kIdCancel));
    actionBar_.Add(kIdCopy, Icon::Done, OwnTip(kIdCopy));
    canvas_.hwnd = hwnd_;
    canvas_.onChange = [this] {
        if (ocr_.active && (canvas_.tool() != Tool::None || !ocr_.Matches(canvas_.doc.cur))) ocr_.Close();
        RefreshBars();
        Invalidate();
        if (st_ == St::Selected) ArmCopy();
    };
    return target_.Create(hwnd_, 16, 16, true);
}

void Overlay::Retitle() {
    RetitleBar(modeBar_, OwnTip);
    RetitleBar(actionBar_, OwnTip);
    if (active_) RefreshBars();
}

LRESULT CALLBACK Overlay::WndProcS(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE) {
        auto* self = (Overlay*)((CREATESTRUCTW*)l)->lpCreateParams;
        self->hwnd_ = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
    }
    auto* self = (Overlay*)GetWindowLongPtrW(h, GWLP_USERDATA);
    return self ? self->WndProc(m, w, l) : DefWindowProcW(h, m, w, l);
}

LRESULT Overlay::WndProc(UINT m, WPARAM w, LPARAM l) {
    // Test mode: only injected input (IPC commands) drives the overlay, real mouse/keyboard is ignored.
    if (sticky_ && ((m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) || m == WM_KEYDOWN || m == WM_CHAR || m == WM_SETCURSOR)) return DefWindowProcW(hwnd_, m, w, l);
    switch (m) {
    case WM_PAINT:
        Paint();
        ValidateRect(hwnd_, nullptr);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE:
        if (active_) MouseMove(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    case WM_LBUTTONDOWN:
        if (active_) {
            SetCapture(hwnd_);
            MouseDown(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        }
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd_) ReleaseCapture();
        if (active_) MouseUp(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    case WM_LBUTTONDBLCLK:
        if (active_) {
            SetCapture(hwnd_);
            DoubleClick(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        }
        return 0;
    case WM_CHAR:
        if (active_) Char((wchar_t)w);
        return 0;
    case WM_MOUSEWHEEL:
        if (active_ && st_ == St::Selected) {
            POINT p{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
            ScreenToClient(hwnd_, &p);
            Wheel(p.x, p.y, GET_WHEEL_DELTA_WPARAM(w) / 120.f, (GET_KEYSTATE_WPARAM(w) & MK_CONTROL) != 0);
        }
        return 0;
    case WM_RBUTTONUP:
        if (active_) RightClick(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    case WM_KEYDOWN:
        if (w == VK_SHIFT && (l & (1 << 30))) return 0;   // auto-repeat must not keep flipping the colour format
        if (active_) KeyDown((UINT)w, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0);
        return 0;
    case WM_SETCURSOR:
        if (active_ && LOWORD(l) == HTCLIENT) {
            UpdateCursor(cursor_.x, cursor_.y);
            return TRUE;
        }
        break;
    case WM_OCR_DONE:
        if (ocr_.OnDone(w, l)) {
            RefreshBars();
            Invalidate();
        }
        return 0;
    case WM_TIMER:
        if (w == kTipTimer) {
            KillTimer(hwnd_, kTipTimer);
            if (active_) Invalidate();
        } else if (w == kCopyTimer) {
            CopyNow();
        }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE && active_ && !sticky_) Leave();
        return 0;
    case WM_DISPLAYCHANGE:
        if (active_) Cancel();
        return 0;
    case WM_CLOSE:
        Cancel();
        return 0;
    }
    return DefWindowProcW(hwnd_, m, w, l);
}

// ---------------------------------------------------------------- lifecycle

void Overlay::EnsureDevice() {
    if (target_.generation() != G().generation) {
        frameBmp_ = nullptr;
        target_.Create(hwnd_, std::max(frame_.w, 1), std::max(frame_.h, 1), true);
    }
}

void Overlay::UploadFrame() {
    auto* dc = target_.dc();
    if (!dc || !frame_.bits) return;
    if (frameBmp_) {
        D2D1_SIZE_U sz = frameBmp_->GetPixelSize();
        if ((int)sz.width != frame_.w || (int)sz.height != frame_.h) frameBmp_ = nullptr;
    }
    if (!frameBmp_) frameBmp_ = BitmapFromPixels(dc, frame_.bits, frame_.w, frame_.h, frame_.stride, false);
    else frameBmp_->CopyFromMemory(nullptr, frame_.bits, (UINT32)frame_.stride);
}

// Pays the one-time costs at startup instead of on the first hotkey: full-size swap chain and frame
// bitmap, shader compilation, glyph caches. Nothing becomes visible.
void Overlay::Warmup(const RectI& screen) {
    if (active_ || screen.empty()) return;
    frame_ = { screen.l, screen.t, screen.w(), screen.h(), 0, nullptr };
    SetWindowPos(hwnd_, nullptr, frame_.x, frame_.y, frame_.w, frame_.h, SWP_NOACTIVATE | SWP_NOZORDER);
    target_.Resize(frame_.w, frame_.h);
    auto* dc = target_.Begin();
    if (!dc) return;
    {
        const std::vector<uint8_t> blank((size_t)frame_.w * frame_.h * 4);
        frameBmp_ = BitmapFromPixels(dc, blank.data(), frame_.w, frame_.h, frame_.w * 4, false);
    }
    const D2D1_RECT_F full = D2D1::RectF(0, 0, (float)frame_.w, (float)frame_.h);
    if (frameBmp_) dc->DrawBitmap(frameBmp_.get(), &full, 1.f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, &full);
    UiRes r;
    r.Init(dc, 1.f);
    dc->FillRectangle(full, r.Color(D2D1::ColorF(0, 0, 0, 0.45f)));
    for (Toolbar* b : { &modeBar_, &actionBar_ }) {
        b->visible = true;
        b->Layout(0, 0);
        b->Draw(r);
        b->visible = false;
    }
    DrawLabel(r, L"0123456789 × #ABCDEF", D2D1::RectF(0, 0, 300, 40), 12.f, Rgb(0xFFFFFF));
    dc->Clear(D2D1::ColorF(0, 0, 0, 0));
    target_.End(false);
}

void Overlay::Prepare(const RectI& screen, SnipMode mode, double t0, Timing* tm) {
    const double ta = NowMs();
    frame_ = { screen.l, screen.t, screen.w(), screen.h(), 0, nullptr };
    hasFrame_ = false;
    EnumMonitorRects(mons_);
    for (auto& m : mons_) m = { m.l - screen.l, m.t - screen.t, m.r - screen.l, m.b - screen.t };
    EnumTopWindows(wins_, screen);
    for (auto& wi : wins_) wi.rc = { wi.rc.l - screen.l, wi.rc.t - screen.t, wi.rc.r - screen.l, wi.rc.b - screen.t };

    RECT wr{};
    GetWindowRect(hwnd_, &wr);
    if (wr.left != frame_.x || wr.top != frame_.y || wr.right - wr.left != frame_.w || wr.bottom - wr.top != frame_.h)
        SetWindowPos(hwnd_, HWND_TOPMOST, frame_.x, frame_.y, frame_.w, frame_.h, SWP_NOACTIVATE);
    EnsureDevice();
    target_.Resize(frame_.w, frame_.h);

    POINT cp{};
    GetCursorPos(&cp);
    cursor_ = { cp.x - frame_.x, cp.y - frame_.y };
    active_ = true;
    shown_ = false;
    st_ = St::Choosing;
    sel_ = hover_ = {};
    freeSel_ = false;
    free_.clear();
    freeGeo_ = nullptr;
    barCapture_ = nullptr;
    barMoving_ = modePinned_ = actionPinned_ = false;
    canvasCapture_ = false;
    canvas_.Clear();
    ocr_.Close();
    grip_ = Grip::None;
    ocrBar_.OnMouseLeave();
    modeBar_.OnMouseLeave();
    actionBar_.OnMouseLeave();
    propsBar_.OnMouseLeave();
    barMon_ = MonitorAt(cursor_.x, cursor_.y);
    lastCopy_.reset();
    copiedGen_ = -1;
    copiedDoc_ = {};
    if (auto* it = modeBar_.Find(kIdPicker)) it->toggled = TheApp().cfg.magnifier;
    SetMode(mode);

    // Excluding the window from capture lets it appear before the grab without ending up in the shot.
    if (SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE)) {
        Paint(false);
        const double tb = NowMs();
        SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | SWP_NOACTIVATE);
        shown_ = true;
        if (tm) {
            tm->prepare = tb - ta;
            tm->show = NowMs() - tb;
            tm->visible = NowMs() - t0;
        }
    } else if (tm) {
        tm->prepare = NowMs() - ta;
    }
}

void Overlay::SetFrame(const Frame& f, double t0, Timing* tm) {
    if (!active_) return;
    const double ta = NowMs();
    if (f.x != frame_.x || f.y != frame_.y || f.w != frame_.w || f.h != frame_.h) {   // display layout changed meanwhile
        SetWindowPos(hwnd_, HWND_TOPMOST, f.x, f.y, f.w, f.h, SWP_NOACTIVATE);
        target_.Resize(f.w, f.h);
    }
    frame_ = f;
    UploadFrame();
    hasFrame_ = frameBmp_ != nullptr;
    canvas_.renderer.SetSource(f.bits, f.w, f.h, f.stride, D2D1::Point2F(0, 0));
    const double tb = NowMs();
    Paint(false);
    if (!shown_) {
        const double ts = NowMs();
        SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | SWP_NOACTIVATE);
        shown_ = true;
        if (tm) {
            tm->show = NowMs() - ts;
            tm->visible = NowMs() - t0;
        }
    }
    const double tc = NowMs();
    SetWindowDisplayAffinity(hwnd_, WDA_NONE);
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);
    Invalidate();
    if (tm) {
        tm->upload = tb - ta;
        tm->redraw = tc - tb;
        tm->frozen = tc - t0;
        tm->activate = NowMs() - tc;
    }
    if (st_ == St::Selected) ArmCopy();   // a full-screen start was selected before the frame existed
}

void Overlay::Cancel() {
    if (!active_) return;
    active_ = false;
    hasFrame_ = false;
    KillTimer(hwnd_, kTipTimer);
    KillTimer(hwnd_, kCopyTimer);
    lastCopy_.reset();
    if (GetCapture() == hwnd_) ReleaseCapture();
    ShowWindow(hwnd_, SW_HIDE);
    ocr_.Close();
    canvas_.Clear();
    canvasCapture_ = false;
    freeGeo_ = nullptr;
    free_.clear();
}

// ---------------------------------------------------------------- helpers

RectI Overlay::MonitorAt(int x, int y) const {
    for (auto& m : mons_)
        if (m.contains(x, y)) return m;
    if (!mons_.empty()) return mons_[0];
    return { 0, 0, frame_.w, frame_.h };
}

RectI Overlay::MonitorNear(float x, float y) const {
    const int i = NearestRect(mons_, x, y);
    return i >= 0 ? mons_[(size_t)i] : RectI{ 0, 0, frame_.w, frame_.h };
}

float Overlay::ScaleAt(int x, int y) const {
    POINT p{ x + frame_.x, y + frame_.y };
    HMONITOR mon = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
    UINT dx = 96, dy = 96;
    if (FAILED(GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy))) return 1.f;
    return std::max(1.f, dx / 96.f);
}

// The mode bar stays up after a region is chosen, so this also runs with a selection (and annotations) present.
void Overlay::SetMode(SnipMode m) {
    mode_ = m;
    for (int i = 0; i < 4; ++i)
        if (auto* it = modeBar_.Find(kIdModeBase + i)) it->toggled = (i == (int)m);
    canvas_.CommitText();
    canvasCapture_ = false;
    ocr_.Close();
    freeSel_ = false;
    freeGeo_ = nullptr;
    free_.clear();
    if (m == SnipMode::Fullscreen) {   // annotations are in frame coordinates and stay valid
        const bool fresh = st_ != St::Selected && st_ != St::Adjusting;
        sel_ = { 0, 0, frame_.w, frame_.h };
        EnterSelected(fresh);
        return;
    }
    KillTimer(hwnd_, kCopyTimer);
    lastCopy_.reset();
    // The other modes start a new selection from scratch. (At startup Prepare has already cleared the canvas.)
    if (hasFrame_) {
        canvas_.Clear();
        canvas_.renderer.SetSource(frame_.bits, frame_.w, frame_.h, frame_.stride, D2D1::Point2F(0, 0));
    }
    st_ = St::Choosing;
    sel_ = hover_ = {};
    UpdateHover(cursor_.x, cursor_.y);
    LayoutBars();
    Invalidate();
}

void Overlay::EnterSelected(bool fresh) {
    st_ = St::Selected;
    actionPinned_ = false;   // a new selection: the action bar goes back next to it
    canvas_.bounds = ToF(sel_);
    if (fresh) canvas_.SetTool(Tool::Rect);   // ready to box things in straight away
    RefreshBars();
    Invalidate();
    SelChanged();
}

void Overlay::RefreshBars() {
    SyncBars(actionBar_, propsBar_, canvas_);
    if (auto* it = actionBar_.Find(kIdOcr)) it->toggled = ocr_.active;
    ocr_.SyncBar(ocrBar_, kIdOcrCopyAll);
    LayoutBars();
}

void Overlay::BackToChoosing() {
    st_ = St::Choosing;
    KillTimer(hwnd_, kCopyTimer);
    lastCopy_.reset();   // the clipboard keeps the last picture, but it is no longer this capture's result
    ocr_.Close();
    canvas_.Clear();
    canvas_.renderer.SetSource(frame_.bits, frame_.w, frame_.h, frame_.stride, D2D1::Point2F(0, 0));
    canvasCapture_ = false;
    sel_ = {};
    freeSel_ = false;
    freeGeo_ = nullptr;
    free_.clear();
    if (mode_ == SnipMode::Fullscreen) {
        mode_ = SnipMode::Rect;
        for (int i = 0; i < 4; ++i)
            if (auto* it = modeBar_.Find(kIdModeBase + i)) it->toggled = (i == 0);
    }
    hover_ = {};
    UpdateHover(cursor_.x, cursor_.y);
    LayoutBars();
    Invalidate();
}

void Overlay::UpdateHover(int x, int y) {
    if (st_ != St::Choosing || mode_ != SnipMode::Window) return;
    RectI h = MonitorAt(x, y);
    for (auto& wi : wins_)
        if (wi.rc.contains(x, y)) {
            h = wi.rc;
            break;
        }
    if (!(h == hover_)) {
        hover_ = h;
        Invalidate();
    }
}

void Overlay::LayoutBars() {
    // The mode bar is always up so the mode can be changed at any point. It is drawn by the overlay and
    // never part of the frozen frame, so it cannot end up in the result.
    modeBar_.visible = true;
    actionBar_.visible = st_ == St::Selected;
    {
        uiScale_ = ScaleAt((barMon_.l + barMon_.r) / 2, (barMon_.t + barMon_.b) / 2);
        modeBar_.scale = uiScale_;
        D2D1_SIZE_F sz = modeBar_.Measure();
        if (modePinned_) {
            float x = modePin_.x, y = modePin_.y;
            KeepInside(x, y, sz.width, sz.height, MonitorNear(x + sz.width / 2, y + sz.height / 2));
            modeBar_.Layout(x, y);
        } else
            modeBar_.Layout(barMon_.l + (barMon_.w() - sz.width) / 2, barMon_.t + 14 * uiScale_);
    }
    propsBar_.visible = ocrBar_.visible = false;
    Toolbar* sub = !actionBar_.visible ? nullptr : ocr_.active ? &ocrBar_ : !propsBar_.items.empty() ? &propsBar_ : nullptr;
    if (sub) sub->visible = true;
    if (actionBar_.visible) {
        const RectI mon = MonitorAt(sel_.r - 1, sel_.b - 1);
        uiScale_ = ScaleAt(sel_.r - 1, sel_.b - 1);
        actionBar_.scale = propsBar_.scale = ocrBar_.scale = canvas_.uiScale = uiScale_;
        canvas_.guideHome = D2D1::Point2F((sel_.l + sel_.r) / 2.f, (sel_.t + sel_.b) / 2.f);
        const float gap = 8 * uiScale_;
        const D2D1_SIZE_F sz = actionBar_.Measure();
        const D2D1_SIZE_F ps = sub ? sub->Measure() : D2D1::SizeF(0, 0);
        const float stack = sz.height + (sub ? ps.height + gap * 0.75f : 0);
        const float maxW = std::max(sz.width, ps.width);
        if (actionPinned_) {
            // Where the user dragged it, with the sub bar below it (above when that runs off the bottom), the
            // whole stack kept on one monitor so no button lands in a gap between screens.
            // The sub bar keeps the side it had when the drag started, so a grabbed sub bar never jumps away
            // from the pointer; KeepInside keeps the stack on screen either way.
            const RectI m = MonitorNear(actionPin_.x + sz.width / 2, actionPin_.y + sz.height / 2);
            const bool below = actionPinBelow_;
            float sx = actionPin_.x + sz.width - maxW, sy = below ? actionPin_.y : actionPin_.y - (stack - sz.height);
            KeepInside(sx, sy, maxW, stack, m);
            const float r = sx + maxW, y = below ? sy : sy + stack - sz.height;
            actionBar_.Layout(r - sz.width, y);
            actionBar_.tipAbove = sub ? below : y + sz.height + 40 * uiScale_ > m.b;
            if (sub) {
                sub->Layout(r - ps.width, below ? actionBar_.bounds.bottom + gap * 0.75f : actionBar_.bounds.top - gap * 0.75f - ps.height);
                sub->tipAbove = !below;
            }
            return;
        }
        float right = std::clamp((float)sel_.r, mon.l + gap + maxW, std::max(mon.l + gap + maxW, mon.r - gap));
        auto underModeBar = [&](float top, float bottom) {
            const D2D1_RECT_F& b = modeBar_.bounds;
            return right - maxW < b.right + gap && right > b.left - gap && top < b.bottom + gap && bottom > b.top - gap;
        };
        // Preferred: below the selection; otherwise above it; otherwise inside its bottom edge.
        float y = sel_.b + gap;
        bool propsBelow = true;
        if (y + stack > mon.b || underModeBar(y, y + stack)) {
            y = sel_.t - gap - sz.height;
            propsBelow = false;
            const float top = y - (stack - sz.height);
            if (top < mon.t || underModeBar(top, y + sz.height)) y = sel_.b - gap - sz.height;
        }
        actionBar_.Layout(right - sz.width, y);
        actionBar_.tipAbove = sub ? propsBelow : y + sz.height + 40 * uiScale_ > mon.b;
        if (sub) {
            const float py = propsBelow ? actionBar_.bounds.bottom + gap * 0.75f : actionBar_.bounds.top - gap * 0.75f - ps.height;
            sub->Layout(right - ps.width, py);
            sub->tipAbove = !propsBelow;
        }
    }
}

void Overlay::BuildFreeGeometry() {
    freeGeo_ = nullptr;
    if (free_.size() < 3) return;
    com_ptr<ID2D1PathGeometry> g;
    com_ptr<ID2D1GeometrySink> sink;
    if (FAILED(G().d2d->CreatePathGeometry(g.put())) || FAILED(g->Open(sink.put()))) return;
    sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);
    sink->BeginFigure(D2D1::Point2F(free_[0].x + 0.5f, free_[0].y + 0.5f), D2D1_FIGURE_BEGIN_FILLED);
    for (size_t i = 1; i < free_.size(); ++i) sink->AddLine(D2D1::Point2F(free_[i].x + 0.5f, free_[i].y + 0.5f));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (SUCCEEDED(sink->Close())) freeGeo_ = g;
}

void Overlay::ArmTipTimer() { SetTimer(hwnd_, kTipTimer, 470, nullptr); }

void Overlay::UpdateCursor(int x, int y) {
    LPCWSTR id = IDC_ARROW;
    const float fx = (float)x, fy = (float)y;
    const D2D1_POINT_2F cp = D2D1::Point2F(fx, fy);
    const bool toolOn = canvas_.tool() != Tool::None;
    if (barMoving_) {
        id = IDC_SIZEALL;
    } else if (barCapture_) {
        id = barCapture_->pressed >= 0 ? IDC_ARROW : IDC_SIZEALL;   // pressed on the panel: already a drag handle
    } else if (Toolbar* b = propsBar_.Contains(fx, fy) ? &propsBar_ : ocrBar_.Contains(fx, fy) ? &ocrBar_
                          : actionBar_.Contains(fx, fy) ? &actionBar_ : modeBar_.Contains(fx, fy) ? &modeBar_ : nullptr) {
        id = b->Hit(fx, fy) >= 0 ? IDC_ARROW : IDC_SIZEALL;   // the panel between buttons is a drag handle
    } else if (st_ == St::Selected && ocr_.Hit(cp) >= 0) {
        id = IDC_HAND;
    } else if (st_ == St::Selected && (toolOn || canvas_.EditingText() || canvas_.WouldHit(cp) || canvasCapture_)) {
        const Grip g = freeSel_ ? Grip::None : HitDots(sel_, x, y, 7 * uiScale_);
        LPCWSTR c = canvas_.CursorAt(cp);
        switch (g) {
        case Grip::L: case Grip::R: id = IDC_SIZEWE; break;
        case Grip::T: case Grip::B: id = IDC_SIZENS; break;
        case Grip::LT: case Grip::RB: id = IDC_SIZENWSE; break;
        case Grip::RT: case Grip::LB: id = IDC_SIZENESW; break;
        default: id = c ? c : IDC_ARROW; break;
        }
    } else if (st_ == St::Choosing || st_ == St::Dragging) {
        id = mode_ == SnipMode::Window ? IDC_ARROW : IDC_CROSS;
    } else {
        Grip g = st_ == St::Adjusting ? grip_ : (freeSel_ ? Grip::None : HitGrip(sel_, x, y, (int)(6 * uiScale_)));
        switch (g) {
        case Grip::Move: id = IDC_SIZEALL; break;
        case Grip::L: case Grip::R: id = IDC_SIZEWE; break;
        case Grip::T: case Grip::B: id = IDC_SIZENS; break;
        case Grip::LT: case Grip::RB: id = IDC_SIZENWSE; break;
        case Grip::RT: case Grip::LB: id = IDC_SIZENESW; break;
        default: id = (mode_ == SnipMode::Rect || mode_ == SnipMode::Freeform) ? IDC_CROSS : IDC_ARROW; break;
        }
    }
    SetCursor(LoadCursorW(nullptr, id));
}

// ---------------------------------------------------------------- input

// Selection resize handles only (the eight dots), used while an annotation tool owns the interior.
static Grip HitDots(const RectI& s, int x, int y, float reach) {
    const float xs[3] = { (float)s.l, (s.l + s.r) / 2.f, (float)s.r }, ys[3] = { (float)s.t, (s.t + s.b) / 2.f, (float)s.b };
    static const Grip g[3][3] = { { Grip::LT, Grip::T, Grip::RT }, { Grip::L, Grip::None, Grip::R }, { Grip::LB, Grip::B, Grip::RB } };
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i)
            if (g[j][i] != Grip::None && std::hypot(x - xs[i], y - ys[j]) <= reach) return g[j][i];
    return Grip::None;
}

void Overlay::MouseDown(int x, int y) {
    cursor_ = { x, y };
    const float fx = (float)x, fy = (float)y;
    for (Toolbar* b : { &propsBar_, &ocrBar_, &actionBar_, &modeBar_ }) {   // topmost first
        if (b->OnMouseDown(fx, fy)) {
            barCapture_ = b;
            barMoving_ = false;
            barPress_ = { x, y };
            const D2D1_RECT_F& o = b == &modeBar_ ? modeBar_.bounds : actionBar_.bounds;   // sub bars move with the action bar
            barOrigin_ = D2D1::Point2F(o.left, o.top);
            if (b != &modeBar_ && !actionPinned_) {   // first drag: keep the sub bar on the side it is on now
                const Toolbar* sub = propsBar_.visible ? &propsBar_ : ocrBar_.visible ? &ocrBar_ : nullptr;
                actionPinBelow_ = !sub || sub->bounds.top >= actionBar_.bounds.top;
            }
            Invalidate();
            return;
        }
    }
    auto startDrag = [&] {
        ocr_.Close();
        freeSel_ = false;
        freeGeo_ = nullptr;
        anchor_ = { x, y };
        st_ = St::Dragging;
        if (mode_ == SnipMode::Freeform) {
            free_.clear();
            free_.push_back({ x, y });
            sel_ = {};
        } else {
            sel_ = RectFromPoints(x, y, x, y);
        }
        LayoutBars();
        Invalidate();
    };
    auto startAdjust = [&](Grip g) {
        ocr_.Close();
        grip_ = g;
        st_ = St::Adjusting;
        anchor_ = { x, y };
        selStart_ = sel_;
        LayoutBars();
        Invalidate();
    };
    if (st_ == St::Choosing) {
        if (mode_ == SnipMode::Window) {
            UpdateHover(x, y);
            if (!hover_.empty()) {
                sel_ = hover_;
                EnterSelected(true);
            }
        } else if (mode_ == SnipMode::Rect || mode_ == SnipMode::Freeform) {
            startDrag();
        }
    } else if (st_ == St::Selected) {
        const D2D1_POINT_2F p = D2D1::Point2F(fx, fy);
        const bool shift = GetKeyState(VK_SHIFT) < 0;
        const bool toolOn = canvas_.tool() != Tool::None;
        const bool annotating = toolOn || canvas_.EditingText();
        if (const int line = ocr_.Hit(p); line >= 0) {   // a recognised line: copy just that one
            CopyText(ocr_.lines[(size_t)line].text);
            return;
        }
        // With a tool active only the handle dots resize the selection, so drawing can start anywhere inside.
        const Grip g = freeSel_ ? Grip::None : annotating ? HitDots(sel_, x, y, 7 * uiScale_) : HitGrip(sel_, x, y, (int)(6 * uiScale_));
        if (g != Grip::None && g != Grip::Move) {
            canvas_.CommitText();
            startAdjust(g);
        } else if (!sel_.contains(x, y) && canvas_.Empty() && !canvas_.WouldHit(p) && mode_ != SnipMode::Fullscreen) {
            // Nothing drawn yet: a press outside picks a new region, even with a tool active.
            if (mode_ == SnipMode::Rect || mode_ == SnipMode::Freeform) {
                startDrag();
            } else if (mode_ == SnipMode::Window) {
                st_ = St::Choosing;
                hover_ = {};
                UpdateHover(x, y);
                if (!hover_.empty()) {
                    sel_ = hover_;
                    EnterSelected(true);
                }
            }
        } else if (annotating || canvas_.WouldHit(p)) {
            if (canvas_.MouseDown(p, shift)) canvasCapture_ = true;
            Invalidate();
        } else if (g == Grip::Move) {
            canvas_.Deselect();
            startAdjust(g);
        } else {
            canvas_.Deselect();
        }
    }
}

// A bar press: below the slop it is still a click, past it the bar (group) follows the pointer.
void Overlay::DragBar(int x, int y) {
    const float dx = (float)(x - barPress_.x), dy = (float)(y - barPress_.y);
    if (!barMoving_ && std::hypot(dx, dy) >= 4 * barCapture_->scale) {   // past the slop: a drag, not a click
        barMoving_ = true;
        for (Toolbar* b : { &modeBar_, &actionBar_, &propsBar_, &ocrBar_ }) b->OnMouseLeave();
        SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
    }
    if (barMoving_) {
        const D2D1_POINT_2F p = D2D1::Point2F(barOrigin_.x + dx, barOrigin_.y + dy);
        if (barCapture_ == &modeBar_) {
            modePinned_ = true;
            modePin_ = p;
        } else {
            actionPinned_ = true;
            actionPin_ = p;
        }
        LayoutBars();
        Invalidate();
    }
}

void Overlay::MouseMove(int x, int y) {
    cursor_ = { x, y };
    const float fx = (float)x, fy = (float)y;
    bool redraw = false;
    if (canvasCapture_) {
        canvas_.MouseMove(D2D1::Point2F(fx, fy), GetKeyState(VK_SHIFT) < 0);
        return;
    }
    if (barCapture_) {
        DragBar(x, y);
        return;
    }
    if (st_ == St::Dragging || st_ == St::Adjusting) {   // a drag passing under a bar must not light it up
        redraw |= modeBar_.OnMouseLeave();
    } else if (!barCapture_) {
        bool h = modeBar_.OnMouseMove(fx, fy);
        h |= actionBar_.OnMouseMove(fx, fy);
        h |= propsBar_.OnMouseMove(fx, fy);
        h |= ocrBar_.OnMouseMove(fx, fy);
        if (h) {
            ArmTipTimer();
            redraw = true;
        }
    }
    if (st_ == St::Selected && ocr_.active && ocr_.MouseMove(D2D1::Point2F(fx, fy))) redraw = true;
    if (st_ == St::Selected)
        canvas_.Hover(D2D1::Point2F(fx, fy), !barCapture_ && !modeBar_.Contains(fx, fy) && !actionBar_.Contains(fx, fy) &&
                                                 !propsBar_.Contains(fx, fy) && !ocrBar_.Contains(fx, fy));
    const RectI bounds{ 0, 0, frame_.w, frame_.h };
    switch (st_) {
    case St::Choosing:
        UpdateHover(x, y);
        redraw |= hasFrame_ && TheApp().cfg.magnifier;   // the magnifier follows the cursor
        break;
    case St::Dragging:
        if (mode_ == SnipMode::Freeform) {
            POINT p{ std::clamp(x, 0, frame_.w - 1), std::clamp(y, 0, frame_.h - 1) };
            if (free_.empty() || free_.back().x != p.x || free_.back().y != p.y) free_.push_back(p);
        } else {
            sel_ = Intersect(RectFromPoints(anchor_.x, anchor_.y, x, y), bounds);
        }
        redraw = true;
        break;
    case St::Adjusting:
        sel_ = DragGrip(selStart_, grip_, x - anchor_.x, y - anchor_.y, bounds);
        redraw = true;
        break;
    default:
        break;
    }
    if (redraw) Invalidate();
}

void Overlay::MouseUp(int x, int y) {
    cursor_ = { x, y };
    if (canvasCapture_) {
        canvasCapture_ = false;
        canvas_.MouseUp(D2D1::Point2F((float)x, (float)y), GetKeyState(VK_SHIFT) < 0);
        RefreshBars();
        Invalidate();
        ArmCopy();
        return;
    }
    if (barCapture_) {
        DragBar(x, y);   // the release point may be the first to pass the slop, or the final drag position
        int id = 0;
        barCapture_->OnMouseUp((float)x, (float)y, id);
        if (barMoving_) id = 0;
        barCapture_ = nullptr;
        barMoving_ = false;
        Invalidate();
        if (id) OnBarClick(id);
        return;
    }
    if (st_ == St::Dragging) {
        if (mode_ == SnipMode::Freeform) {
            RectI box = Intersect(BoundsOfPoints(free_), { 0, 0, frame_.w, frame_.h });
            BuildFreeGeometry();
            if (freeGeo_ && box.w() >= 4 && box.h() >= 4) {
                sel_ = box;
                freeSel_ = true;
                EnterSelected(true);
            } else {
                BackToChoosing();
            }
        } else if (sel_.w() < 4 && sel_.h() < 4) {
            BackToChoosing();
        } else {
            EnterSelected(true);
        }
    } else if (st_ == St::Adjusting) {
        st_ = St::Selected;
        canvas_.bounds = ToF(sel_);
        RefreshBars();
        Invalidate();
        SelChanged();
    }
}

void Overlay::DoubleClick(int x, int y) {
    const float fx = (float)x, fy = (float)y;
    const bool onBar = actionBar_.Contains(fx, fy) || propsBar_.Contains(fx, fy) || ocrBar_.Contains(fx, fy) || modeBar_.Contains(fx, fy);
    const bool plain = canvas_.tool() == Tool::None && !canvas_.EditingText() && !canvas_.WouldHit(D2D1::Point2F(fx, fy));
    if (st_ == St::Selected && plain && !onBar && sel_.contains(x, y)) Finish(Done::Copy);
    else MouseDown(x, y);   // with a tool active the second click of a pair is an ordinary press
}

void Overlay::RightClick(int, int) {
    if (st_ == St::Choosing) {
        Cancel();
    } else if (canvas_.EditingText()) {
        canvas_.CommitText();
    } else if (canvas_.tool() != Tool::None) {
        canvas_.SetTool(Tool::None);
    } else if (canvas_.selected() >= 0) {
        canvas_.Deselect();
    } else {
        BackToChoosing();
    }
}

void Overlay::Wheel(int x, int y, float notches, bool fine) {
    if (st_ == St::Selected) canvas_.Wheel(D2D1::Point2F((float)x, (float)y), notches, fine);
}

void Overlay::Char(wchar_t ch) {
    if (st_ == St::Selected) canvas_.Char(ch);
}

void Overlay::KeyDown(UINT vk, bool ctrl, bool shift) {
    const bool selected = st_ == St::Selected;
    if (selected && ocr_.active) {
        if (vk == VK_ESCAPE) {   // leaves the text view first
            ocr_.Close();
            RefreshBars();
            Invalidate();
            return;
        }
        if (vk == 'C' && ctrl && !ocr_.lines.empty()) {
            CopyText(ocr_.AllText());
            return;
        }
    }
    if (selected && canvas_.KeyDown(vk, ctrl, shift)) return;
    switch (vk) {
    case VK_ESCAPE:
        Leave();
        break;
    case VK_RETURN:
        if (selected) Finish(Done::Copy);
        break;
    case 'C':
        if (ctrl && selected) Finish(Done::Copy);
        else if (!ctrl && MagnifierOn()) CopyColor();
        break;
    case VK_SHIFT:
        if (MagnifierOn()) {
            hexColor_ = !hexColor_;
            Invalidate();
        }
        break;
    case 'S':
        if (ctrl && selected) Finish(Done::SaveAs);
        break;
    case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN:
        if (selected && !freeSel_) {
            int step = shift ? 10 : 1;
            int dx = vk == VK_LEFT ? -step : vk == VK_RIGHT ? step : 0;
            int dy = vk == VK_UP ? -step : vk == VK_DOWN ? step : 0;
            sel_ = DragGrip(sel_, Grip::Move, dx, dy, { 0, 0, frame_.w, frame_.h });
            canvas_.bounds = ToF(sel_);
            ocr_.Close();
            RefreshBars();
            Invalidate();
            SelChanged();
        }
        break;
    }
}

void Overlay::OnBarClick(int id) {
    if (id >= kIdModeBase && id < kIdModeBase + 4) {
        SetMode((SnipMode)(id - kIdModeBase));
        Config& cfg = TheApp().cfg;   // only an explicit choice is remembered
        if (cfg.mode != id - kIdModeBase) {
            cfg.mode = id - kIdModeBase;
            cfg.Save();
        }
        return;
    }
    if (HandleBarClick(id, canvas_)) return;   // the canvas reports the change through onChange
    switch (id) {
    case kIdClose:
    case kIdCancel: Leave(); break;
    case kIdDelay: ShowDelayMenu(); break;
    case kIdPicker: {
        Config& cfg = TheApp().cfg;
        cfg.magnifier = !cfg.magnifier;
        cfg.Save();
        if (auto* it = modeBar_.Find(kIdPicker)) it->toggled = cfg.magnifier;
        Invalidate();
        break;
    }
    case kIdOcr:
        if (ocr_.active) {
            ocr_.Close();
            RefreshBars();
            Invalidate();
        } else {
            StartOcr();
        }
        break;
    case kIdOcrCopyAll: CopyText(ocr_.AllText()); break;
    case kIdSave: Finish(Done::SaveAs); break;
    case kIdAddList: Finish(Done::List); break;
    case kIdList:
        Leave();
        TheApp().list.Show();
        break;
    case kIdCopy: Finish(Done::Copy); break;
    }
}

// ---------------------------------------------------------------- output

bool Overlay::Compose(Image& out, bool finalize) {
    if (sel_.empty() || !frameBmp_) return false;
    if (finalize) {
        canvas_.CommitText();
        canvas_.Deselect();
    }
    const D2D1_RECT_F full = D2D1::RectF(0, 0, (float)frame_.w, (float)frame_.h);
    return RenderToImage(sel_.w(), sel_.h(), freeSel_, [&](ID2D1DeviceContext* dc) {
        dc->SetTransform(D2D1::Matrix3x2F::Translation((float)-sel_.l, (float)-sel_.t));
        const bool mask = freeSel_ && freeGeo_;
        if (mask) dc->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), freeGeo_.get()), nullptr);
        dc->DrawBitmap(frameBmp_.get(), &full, 1.f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, &full);
        UiRes r;
        r.Init(dc, uiScale_);
        canvas_.DrawShapes(r);
        if (mask) dc->PopLayer();
    }, out);
}

void Overlay::StartOcr() {
    if (st_ != St::Selected) return;
    canvas_.SetTool(Tool::None);
    Image img;
    if (!Compose(img)) return;
    ocr_.Begin(img, D2D1::Point2F((float)sel_.l, (float)sel_.t), hwnd_, canvas_.doc.cur);
    RefreshBars();
    Invalidate();
}

void Overlay::CopyText(const std::wstring& text) {
    if (text.empty()) return;
    Cancel();
    SetClipboardText(TheApp().hwnd, text);
}

void Overlay::Finish(Done d) {
    if (st_ != St::Selected && st_ != St::Adjusting) return;
    auto img = std::make_shared<Image>();
    const bool ok = Compose(*img);
    Cancel();   // hide before the slower clipboard / file work
    if (!ok) return;
    TheApp().OnCaptured(img, d == Done::SaveAs);
    if (d == Done::List) TheApp().list.Add(img);
}

void Overlay::ArmCopy() {
    if (active_) SetTimer(hwnd_, kCopyTimer, 200, nullptr);   // after a burst of changes (typing, wheel, key repeat)
}

void Overlay::CopyNow() {
    KillTimer(hwnd_, kCopyTimer);
    // Mid-stroke or mid-typing the picture is not settled; the change that ends it arms the timer again.
    if (!active_ || !hasFrame_ || st_ != St::Selected || canvasCapture_ || canvas_.EditingText()) return;
    const DocState& d = canvas_.doc.cur;
    if (lastCopy_ && copiedGen_ == selGen_ && d.shapes == copiedDoc_.shapes) return;
    auto img = std::make_shared<Image>();
    if (!Compose(*img, false) || !TheApp().clip.Set(TheApp().hwnd, img)) return;
    lastCopy_ = img;
    copiedGen_ = selGen_;
    copiedDoc_ = d;
}

void Overlay::Leave() {
    if (!active_) return;
    if (st_ == St::Selected && !canvasCapture_) {
        canvas_.CommitText();   // typed text counts
        CopyNow();
    }
    std::shared_ptr<Image> img = lastCopy_;
    Cancel();
    if (img) TheApp().AutoSave(img);
}

bool Overlay::Dump(const std::wstring& path) {
    if (!active_ || !hasFrame_ || !frameBmp_) return false;
    Image img;
    if (!RenderToImage(frame_.w, frame_.h, false, [&](ID2D1DeviceContext* dc) { DrawScene(dc); }, img)) return false;
    return SaveImageFile(img, path);
}

// ---------------------------------------------------------------- drawing

void Overlay::Paint(bool vsync) {
    if (!active_) return;
    EnsureDevice();
    if (hasFrame_ && !frameBmp_) UploadFrame();
    auto* dc = target_.Begin();
    if (!dc) return;
    DrawScene(dc);
    if (!target_.End(vsync)) {
        G().RecreateDevice();
        EnsureDevice();
        Invalidate();
    }
}

void Overlay::DrawScene(ID2D1DeviceContext* dc) {
    UiRes r;
    r.Init(dc, uiScale_);
    const float s = uiScale_;
    const D2D1_RECT_F full = D2D1::RectF(0, 0, (float)frame_.w, (float)frame_.h);
    auto drawFrame = [&] {
        if (hasFrame_ && frameBmp_) dc->DrawBitmap(frameBmp_.get(), &full, 1.f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, &full);
    };
    // Before the frame arrives the target stays transparent: the live desktop is the picture.
    if (hasFrame_) drawFrame();
    else dc->Clear(D2D1::ColorF(0, 0, 0, 0));

    const D2D1_COLOR_F accent = Rgb(kAccent);
    const D2D1_COLOR_F dim = D2D1::ColorF(0, 0, 0, 0.45f);
    const RectI hl = st_ == St::Choosing ? hover_ : sel_;
    const float bw = std::max(1.f, std::floor(s + 0.25f));
    const bool lasso = mode_ == SnipMode::Freeform && st_ == St::Dragging;
    const bool freeShown = !lasso && freeSel_ && freeGeo_ && st_ != St::Choosing && hasFrame_;

    if (freeShown) {
        dc->FillRectangle(full, r.Color(dim));
        dc->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), freeGeo_.get()), nullptr);
        drawFrame();
        canvas_.DrawShapes(r);
        dc->PopLayer();
        dc->DrawGeometry(freeGeo_.get(), r.Color(accent), 1.5f * s);
    } else if (lasso || hl.empty()) {
        dc->FillRectangle(full, r.Color(dim));
        for (size_t i = 1; lasso && i < free_.size(); ++i)
            dc->DrawLine(D2D1::Point2F(free_[i - 1].x + 0.5f, free_[i - 1].y + 0.5f), D2D1::Point2F(free_[i].x + 0.5f, free_[i].y + 0.5f),
                         r.Color(accent), 2.f * s, RoundStroke());
    } else {
        // Dim everything except the highlighted rectangle.
        const D2D1_RECT_F f = ToF(hl);
        dc->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
        dc->FillRectangle(D2D1::RectF(0, 0, full.right, f.top), r.Color(dim));
        dc->FillRectangle(D2D1::RectF(0, f.bottom, full.right, full.bottom), r.Color(dim));
        dc->FillRectangle(D2D1::RectF(0, f.top, f.left, f.bottom), r.Color(dim));
        dc->FillRectangle(D2D1::RectF(f.right, f.top, full.right, f.bottom), r.Color(dim));
        dc->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        if (hasFrame_ && st_ != St::Choosing && st_ != St::Dragging) {
            dc->PushAxisAlignedClip(f, D2D1_ANTIALIAS_MODE_ALIASED);
            canvas_.DrawShapes(r);
            dc->PopAxisAlignedClip();
        }
        const float o = bw / 2;
        dc->DrawRectangle(D2D1::RectF(f.left - o, f.top - o, f.right + o, f.bottom + o), r.Color(accent), bw);
        if (st_ == St::Selected || st_ == St::Adjusting) {
            const float hr = 3.5f * s;
            const float xs[3] = { f.left, (f.left + f.right) / 2, f.right }, ys[3] = { f.top, (f.top + f.bottom) / 2, f.bottom };
            for (int j = 0; j < 3; ++j)
                for (int i = 0; i < 3; ++i) {
                    if (i == 1 && j == 1) continue;
                    auto e = D2D1::Ellipse(D2D1::Point2F(xs[i], ys[j]), hr, hr);
                    dc->FillEllipse(e, r.Color(Rgb(0xFFFFFF)));
                    dc->DrawEllipse(e, r.Color(accent), std::max(1.f, s));
                }
        }
    }
    if (!lasso && !hl.empty()) {
        // Size badge above the top-left corner (inside when there is no room).
        std::wstring txt = Format(L"%d × %d", hl.w(), hl.h());
        D2D1_SIZE_F ts = MeasureText(txt, 12.f * s);
        const float w = ts.width + 14 * s, h = 22 * s;
        const RectI mon = MonitorAt(hl.l, hl.t);
        float x = std::clamp((float)hl.l, (float)mon.l + 2, std::max((float)mon.l + 2, (float)mon.r - w - 2));
        float y = hl.t - h - 6 * s;
        if (y < mon.t + 2) y = hl.t + 6 * s;
        D2D1_RECT_F br = D2D1::RectF(std::round(x), std::round(y), std::round(x) + w, std::round(y) + h);
        dc->FillRoundedRectangle(D2D1::RoundedRect(br, 4 * s, 4 * s), r.Color(Rgb(kPanel, 0.92f)));
        DrawLabel(r, txt, br, 12.f * s, Rgb(0xFFFFFF, 0.95f));
    }
    if (st_ == St::Selected) canvas_.DrawUi(r);
    if (st_ == St::Selected && ocr_.active) {
        dc->PushAxisAlignedClip(ToF(sel_), D2D1_ANTIALIAS_MODE_ALIASED);
        ocr_.Draw(r, 1.f);
        dc->PopAxisAlignedClip();
    }
    // Bottom to top; MouseDown and UpdateCursor hit-test in the reverse order so an overlapped button is never live.
    modeBar_.Draw(r);
    actionBar_.Draw(r);
    ocrBar_.Draw(r);
    propsBar_.Draw(r);
    if (MagnifierOn()) DrawMagnifier(r);
}

// ---------------------------------------------------------------- magnifier / colour picker

bool Overlay::MagnifierOn() const {
    if (!TheApp().cfg.magnifier || !active_ || !hasFrame_ || !frameBmp_ || barCapture_) return false;
    if (st_ == St::Selected || (st_ == St::Adjusting && grip_ == Grip::Move)) return false;
    return !modeBar_.Contains((float)cursor_.x, (float)cursor_.y);
}

uint32_t Overlay::PixelAt(int x, int y) const {
    if (!frame_.bits || x < 0 || y < 0 || x >= frame_.w || y >= frame_.h) return 0;
    const uint8_t* p = frame_.bits + (size_t)y * frame_.stride + (size_t)x * 4;
    return ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
}

std::wstring Overlay::ColorText(uint32_t rgb) const {
    if (hexColor_) return Format(L"#%06X", rgb);
    return Format(L"RGB(%u, %u, %u)", (rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}

void Overlay::CopyColor() {
    const std::wstring text = ColorText(PixelAt(std::clamp((int)cursor_.x, 0, frame_.w - 1), std::clamp((int)cursor_.y, 0, frame_.h - 1)));
    Cancel();
    SetClipboardText(TheApp().hwnd, text);
}

void Overlay::DrawMagnifier(UiRes& r) {
    auto* dc = r.dc;
    const int cx = std::clamp((int)cursor_.x, 0, frame_.w - 1), cy = std::clamp((int)cursor_.y, 0, frame_.h - 1);
    const float s = ScaleAt(cx, cy);
    const int N = 17, half = N / 2;
    const float cell = std::round(8 * s), box = N * cell, pad = std::round(6 * s), line = std::round(19 * s);
    const float w = box + 2 * pad, h = box + pad * 2 + line * 3;
    const RectI mon = MonitorAt(cx, cy);
    float x = cx + 20 * s, y = cy + 20 * s;
    if (x + w > mon.r - 4) x = cx - 20 * s - w;
    if (y + h > mon.b - 4) y = cy - 20 * s - h;
    x = std::round(std::max(x, mon.l + 4.f));
    y = std::round(std::max(y, mon.t + 4.f));
    DrawPanel(r, D2D1::RectF(x, y, x + w, y + h), 6 * s);

    const D2D1_RECT_F dst = D2D1::RectF(x + pad, y + pad, x + pad + box, y + pad + box);
    dc->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    dc->FillRectangle(dst, r.Color(Rgb(0x000000)));
    const RectI src{ cx - half, cy - half, cx + half + 1, cy + half + 1 };
    const RectI vis = Intersect(src, { 0, 0, frame_.w, frame_.h });
    const D2D1_RECT_F d2 = D2D1::RectF(dst.left + (vis.l - src.l) * cell, dst.top + (vis.t - src.t) * cell, dst.left + (vis.r - src.l) * cell,
                                       dst.top + (vis.b - src.t) * cell);
    const D2D1_RECT_F s2 = ToF(vis);
    dc->DrawBitmap(frameBmp_.get(), &d2, 1.f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, &s2);
    // Crosshair bands along the centre row and column, and a frame around the centre pixel.
    const float mx = dst.left + half * cell, my = dst.top + half * cell;
    const D2D1_COLOR_F band = Rgb(kAccent, 0.38f);
    dc->FillRectangle(D2D1::RectF(dst.left, my, mx, my + cell), r.Color(band));
    dc->FillRectangle(D2D1::RectF(mx + cell, my, dst.right, my + cell), r.Color(band));
    dc->FillRectangle(D2D1::RectF(mx, dst.top, mx + cell, my), r.Color(band));
    dc->FillRectangle(D2D1::RectF(mx, my + cell, mx + cell, dst.bottom), r.Color(band));
    const float t = std::max(1.f, std::floor(s));
    dc->DrawRectangle(D2D1::RectF(mx - t * 1.5f, my - t * 1.5f, mx + cell + t * 1.5f, my + cell + t * 1.5f), r.Color(Rgb(0x000000)), t);
    dc->DrawRectangle(D2D1::RectF(mx - t / 2, my - t / 2, mx + cell + t / 2, my + cell + t / 2), r.Color(Rgb(0xFFFFFF)), t);
    dc->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    const uint32_t rgb = PixelAt(cx, cy);
    float ty = dst.bottom + pad * 0.5f;
    const float sw = std::round(12 * s);
    const D2D1_RECT_F chip = D2D1::RectF(dst.left, ty + (line - sw) / 2, dst.left + sw, ty + (line - sw) / 2 + sw);
    dc->FillRectangle(chip, r.Color(Rgb(rgb)));
    dc->DrawRectangle(chip, r.Color(Rgb(0xFFFFFF, 0.5f)), 1.f);
    DrawLabel(r, ColorText(rgb), D2D1::RectF(chip.right + 6 * s, ty, dst.right, ty + line), 12.5f * s, Rgb(0xFFFFFF), -1, 600);
    ty += line;
    DrawLabel(r, Format(L"%d, %d", cx + frame_.x, cy + frame_.y), D2D1::RectF(dst.left, ty, dst.right, ty + line), 12 * s, Rgb(0xFFFFFF, 0.8f), -1);
    ty += line;
    DrawLabel(r, T(S::PickerHint), D2D1::RectF(dst.left, ty, dst.right, ty + line), 10.5f * s, Rgb(0xFFFFFF, 0.55f), -1);
}

void Overlay::ShowDelayMenu() {
    const TbItem* it = modeBar_.Find(kIdDelay);
    if (!it) return;
    HMENU menu = CreatePopupMenu();
    for (int sec : { 3, 5, 10 }) AppendMenuW(menu, MF_STRING, (UINT_PTR)sec, Format(T(S::DelayIn), sec).c_str());
    const UINT sec = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, (int)it->rc.left + frame_.x, (int)it->rc.bottom + frame_.y + 4, 0, hwnd_, nullptr);
    DestroyMenu(menu);
    if (!sec || !active_) return;
    const int mode = (int)mode_;
    Cancel();
    TheApp().StartDelayed((int)sec, mode);
}
