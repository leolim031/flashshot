#include "common.h"
#include "editor/editor.h"
#include "app.h"
#include "i18n.h"

using namespace ui;

namespace {
const wchar_t* kClass = L"FS_Editor";
const wchar_t* kTitle = L"Flashshot";
enum : int { kIdOpen = 30, kIdSave = 31, kIdCopy = 32, kIdOcr = 33, kIdOcrCopyAll = 34, kIdAddList = 35, kIdList = 36 };
enum : UINT_PTR { kTipTimer = 1, kFlashTimer = 2, kCopyTimer = 3 };

const wchar_t* OwnTip(int id) {
    switch (id) {
    case kIdOcr: return T(S::Ocr);
    case kIdOpen: return T(S::OpenCtrlO);
    case kIdSave: return T(S::SaveCtrlS);
    case kIdCopy: return T(S::CopyCtrlC);
    case kIdAddList: return T(S::ListAdd);
    case kIdList: return T(S::List);
    default: return nullptr;
    }
}
const float kTopBand = 108.f;  // height reserved for the toolbar and the bar under it, in DIPs
}

// ---------------------------------------------------------------- window

bool Editor::EnsureWindow() {
    if (hwnd_) return true;
    WNDCLASSEXW wc{ sizeof wc };
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = WndProcS;
    wc.hInstance = inst_;
    wc.lpszClassName = kClass;
    wc.hIcon = TheApp().bigIcon();
    wc.hIconSm = TheApp().icon();
    RegisterClassExW(&wc);

    POINT cp{};
    GetCursorPos(&cp);
    MONITORINFO mi{ sizeof mi };
    GetMonitorInfoW(MonitorFromPoint(cp, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT& wa = mi.rcWork;
    const int w = (wa.right - wa.left) * 6 / 10, h = (wa.bottom - wa.top) * 7 / 10;
    hwnd_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP, kClass, kTitle, WS_OVERLAPPEDWINDOW, wa.left + (wa.right - wa.left - w) / 2,
                            wa.top + (wa.bottom - wa.top - h) / 2, w, h, nullptr, nullptr, inst_, this);
    if (!hwnd_) return false;
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    DragAcceptFiles(hwnd_, TRUE);
    scale_ = std::max(1.f, GetDpiForWindow(hwnd_) / 96.f);

    AddToolButtons(mainBar_, true);
    mainBar_.AddSeparator();
    mainBar_.Add(kIdOcr, Icon::Ocr, OwnTip(kIdOcr));
    mainBar_.Add(kIdOpen, Icon::Open, OwnTip(kIdOpen));
    mainBar_.Add(kIdSave, Icon::Save, OwnTip(kIdSave));
    mainBar_.Add(kIdCopy, Icon::Copy, OwnTip(kIdCopy));
    mainBar_.Add(kIdAddList, Icon::AddList, OwnTip(kIdAddList));
    mainBar_.Add(kIdList, Icon::List, OwnTip(kIdList));
    mainBar_.visible = true;
    canvas_.hwnd = hwnd_;
    canvas_.onChange = [this] { OnCanvasChanged(); };

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    if (!target_.Create(hwnd_, rc.right, rc.bottom)) return false;
    Layout();
    return true;
}

void Editor::Show() {
    if (!EnsureWindow()) return;
    if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
    else ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);
    Invalidate();
}

void Editor::ShowWithClipboard(bool replace) {
    if (!EnsureWindow()) return;
    bool loaded = false;
    if (replace) {   // a clipboard without a picture leaves the current document alone
        Image img;
        if ((loaded = ReadClipboardImage(hwnd_, img))) NewDocument(std::make_shared<Image>(std::move(img)));
    } else if (!HasDoc()) {
        loaded = PasteFromClipboard();
    }
    if (loaded && HasDoc()) canvas_.SetTool(Tool::Rect);   // a fresh picture: ready to box things in, like the overlay
    Show();
}

LRESULT CALLBACK Editor::WndProcS(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE) {
        auto* self = (Editor*)((CREATESTRUCTW*)l)->lpCreateParams;
        self->hwnd_ = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
    }
    auto* self = (Editor*)GetWindowLongPtrW(h, GWLP_USERDATA);
    return self ? self->WndProc(m, w, l) : DefWindowProcW(h, m, w, l);
}

LRESULT Editor::WndProc(UINT m, WPARAM w, LPARAM l) {
    if (testMode && ((m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) || m == WM_KEYDOWN || m == WM_KEYUP || m == WM_CHAR || m == WM_SETCURSOR))
        return DefWindowProcW(hwnd_, m, w, l);
    switch (m) {
    case WM_PAINT:
        Paint();
        ValidateRect(hwnd_, nullptr);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        if (w != SIZE_MINIMIZED && target_.dc()) {
            target_.Resize(LOWORD(l), HIWORD(l));
            Layout();
            Invalidate();
        }
        return 0;
    case WM_DPICHANGED: {
        scale_ = std::max(1.f, HIWORD(w) / 96.f);
        const RECT* r = (const RECT*)l;
        SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        Layout();
        Invalidate();
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto* mm = (MINMAXINFO*)l;
        mm->ptMinTrackSize = { std::max((LONG)(560 * scale_), (LONG)MinWindowWidth()), (LONG)(360 * scale_) };
        return 0;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd_, 0 };   // re-armed on every move: it is one-shot
        TrackMouseEvent(&tme);
        MouseMove(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    }
    case WM_MOUSELEAVE:
        canvas_.Hover(ToDoc(cursor_.x, cursor_.y), false);   // the cross preview does not stay behind
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        SetCapture(hwnd_);
        SetFocus(hwnd_);
        MouseDown(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd_) ReleaseCapture();
        MouseUp(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    case WM_MBUTTONDOWN:
        SetCapture(hwnd_);
        panning_ = true;
        panStart_ = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        panView_ = view_;
        return 0;
    case WM_MBUTTONUP:
        if (GetCapture() == hwnd_) ReleaseCapture();
        panning_ = false;
        return 0;
    case WM_RBUTTONUP:
        if (canvas_.EditingText()) canvas_.CommitText();
        else if (canvas_.tool() != Tool::None) canvas_.SetTool(Tool::None);
        else canvas_.Deselect();
        return 0;
    case WM_MOUSEWHEEL: {
        if (!HasDoc()) return 0;
        POINT p{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        ScreenToClient(hwnd_, &p);
        const float d = GET_WHEEL_DELTA_WPARAM(w) / 120.f;
        const WORD keys = GET_KEYSTATE_WPARAM(w);
        if (canvas_.Wheel(ToDoc(p.x, p.y), d, (keys & MK_CONTROL) != 0)) return 0;
        if (keys & MK_CONTROL) {
            ZoomAt(std::pow(1.2f, d), (float)p.x, (float)p.y);
        } else {
            fit_ = false;
            if (keys & MK_SHIFT) view_.x += d * 80 * scale_;
            else view_.y += d * 80 * scale_;
            Layout();
        }
        Invalidate();
        return 0;
    }
    case WM_KEYDOWN:
        if (w == VK_SPACE && !canvas_.EditingText()) {
            spaceDown_ = true;
            UpdateCursor();
            return 0;
        }
        KeyDown((UINT)w, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0);
        return 0;
    case WM_KEYUP:
        if (w == VK_SPACE) {
            spaceDown_ = false;
            UpdateCursor();
        }
        return 0;
    case WM_CHAR:
        Char((wchar_t)w);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            UpdateCursor();
            return TRUE;
        }
        break;
    case WM_DROPFILES: {
        wchar_t path[MAX_PATH * 4];
        if (DragQueryFileW((HDROP)w, 0, path, (UINT)std::size(path))) {
            Image img;
            if (LoadImageFile(path, img)) PasteImage(std::make_shared<Image>(std::move(img)));
            else Flash(T(S::CantOpen));
        }
        DragFinish((HDROP)w);
        SetForegroundWindow(hwnd_);
        return 0;
    }
    case WM_OCR_DONE:
        if (ocr_.OnDone(w, l)) {
            Layout();
            Invalidate();
        }
        return 0;
    case WM_TIMER:
        KillTimer(hwnd_, w);
        if (w == kFlashTimer) SetWindowTextW(hwnd_, kTitle);
        else if (w == kCopyTimer) AutoCopy();
        else Invalidate();
        return 0;
    case WM_CLOSE:
        // Closing hides the window and frees the document; the tray app keeps running.
        if (HasDoc() && !canvasCapture_) {   // a change still waiting for its copy goes out now
            canvas_.CommitText();
            AutoCopy();
        }
        KillTimer(hwnd_, kCopyTimer);
        copiedValid_ = false;
        ShowWindow(hwnd_, SW_HIDE);
        ocr_.Close();
        canvas_.Clear();
        flat_ = {};
        flatKey_.clear();
        fit_ = true;
        Layout();
        return 0;
    }
    return DefWindowProcW(hwnd_, m, w, l);
}

// ---------------------------------------------------------------- document

bool Editor::HasDoc() const {
    const D2D1_RECT_F c = canvas_.doc.cur.canvas;
    return c.right > c.left && c.bottom > c.top;
}

void Editor::SizeWindowToImage(int w, int h) {
    if (!hwnd_ || IsZoomed(hwnd_)) return;
    MONITORINFO mi{ sizeof mi };
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT& wa = mi.rcWork;
    const int maxW = (wa.right - wa.left) * 9 / 10, maxH = (wa.bottom - wa.top) * 9 / 10;
    RECT want{ 0, 0, (LONG)(w + 64 * scale_), (LONG)(h + (kTopBand + 48) * scale_) };
    AdjustWindowRectExForDpi(&want, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(hwnd_));
    const int ww = std::clamp<int>(want.right - want.left, std::min(std::max((int)(760 * scale_), MinWindowWidth()), maxW), maxW);
    const int wh = std::clamp<int>(want.bottom - want.top, (int)(480 * scale_), maxH);
    SetWindowPos(hwnd_, nullptr, wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

int Editor::MinWindowWidth() const {
    if (!hwnd_) return 0;
    float bars = mainBar_.Measure().width;
    if (propsBar_.visible) bars = std::max(bars, propsBar_.Measure().width);
    if (ocrBar_.visible) bars = std::max(bars, ocrBar_.Measure().width);
    RECT want{ 0, 0, (LONG)std::ceil(bars + 24 * scale_), 0 };
    AdjustWindowRectExForDpi(&want, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(hwnd_));
    MONITORINFO mi{ sizeof mi };
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    return std::min<int>(want.right - want.left, mi.rcWork.right - mi.rcWork.left);
}

void Editor::NewDocument(std::shared_ptr<Image> img) {
    if (!img || img->empty() || !EnsureWindow()) return;
    canvas_.Clear();
    Shape base;
    base.kind = ShapeKind::Image;
    base.image = img;
    base.locked = true;
    base.pts = { D2D1::Point2F(0, 0), D2D1::Point2F((float)img->w, (float)img->h) };
    DocState st;
    st.shapes.push_back(std::make_shared<const Shape>(std::move(base)));
    st.canvas = D2D1::RectF(0, 0, (float)img->w, (float)img->h);
    canvas_.doc.Reset(st);
    flatKey_.clear();
    fit_ = true;
    SizeWindowToImage(img->w, img->h);
    copiedDoc_ = canvas_.doc.cur;   // opening a picture is not an edit: nothing to copy yet
    copiedValid_ = true;
    OnCanvasChanged();
}

void Editor::PasteImage(std::shared_ptr<Image> img) {
    if (!img || img->empty() || !EnsureWindow()) return;
    if (!HasDoc()) {
        NewDocument(img);
        return;
    }
    // Drop the new layer at the centre of what is currently visible, kept inside the canvas.
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const D2D1_RECT_F cv = CanvasRect();
    const D2D1_POINT_2F c = ToDoc(rc.right / 2, (int)((rc.bottom + kTopBand * scale_) / 2));
    float x = c.x - img->w / 2.f, y = c.y - img->h / 2.f;
    x = std::clamp(x, cv.left, std::max(cv.left, cv.right - img->w));
    y = std::clamp(y, cv.top, std::max(cv.top, cv.bottom - img->h));
    canvas_.AddImage(img, D2D1::Point2F(std::round(x), std::round(y)));
}

bool Editor::PasteFromClipboard() {
    if (!EnsureWindow()) return false;
    Image img;
    if (!ReadClipboardImage(hwnd_, img)) return false;
    PasteImage(std::make_shared<Image>(std::move(img)));
    return true;
}

bool Editor::OpenFile(const std::wstring& path) {
    Image img;
    if (!LoadImageFile(path, img)) return false;
    NewDocument(std::make_shared<Image>(std::move(img)));
    return true;
}

bool Editor::Compose(Image& out, bool finalize) {
    if (!HasDoc()) return false;
    if (finalize) {
        canvas_.CommitText();
        canvas_.Deselect();
    }
    UpdateMosaicSource();
    const D2D1_RECT_F cv = CanvasRect();
    const int w = (int)std::lround(cv.right - cv.left), h = (int)std::lround(cv.bottom - cv.top);
    const bool ok = RenderToImage(w, h, true, [&](ID2D1DeviceContext* dc) {
        dc->SetTransform(D2D1::Matrix3x2F::Translation(-cv.left, -cv.top));
        UiRes r;
        r.Init(dc, scale_);
        canvas_.DrawShapes(r);
    }, out);
    if (!ok) return false;
    out.alpha = false;
    for (size_t i = 3; i < out.px.size(); i += 4)
        if (out.px[i] != 255) {
            out.alpha = true;
            break;
        }
    return true;
}

bool Editor::CopyToClipboard() {
    auto img = std::make_shared<Image>();
    if (!Compose(*img)) return false;
    const bool ok = TheApp().clip.Set(TheApp().hwnd, img);
    Flash(ok ? T(S::Copied) : T(S::CopyFailed));
    Invalidate();
    return ok;
}

void Editor::AutoCopy() {
    KillTimer(hwnd_, kCopyTimer);
    // Mid-stroke, mid-crop or mid-typing the picture is not settled; the change that ends it arms the timer again.
    if (!HasDoc() || canvasCapture_ || cropping_ || canvas_.EditingText()) return;
    const DocState& d = canvas_.doc.cur;
    if (copiedValid_ && d.shapes == copiedDoc_.shapes && !memcmp(&d.canvas, &copiedDoc_.canvas, sizeof d.canvas)) return;
    auto img = std::make_shared<Image>();
    if (!Compose(*img, false)) return;
    const bool ok = TheApp().clip.Set(TheApp().hwnd, img);
    if (ok) {
        copiedDoc_ = d;
        copiedValid_ = true;
    }
    Flash(ok ? T(S::Copied) : T(S::CopyFailed));
}

bool Editor::SaveTo(const std::wstring& path) {
    auto img = std::make_shared<Image>();
    if (!Compose(*img)) return false;
    SaveImageAsync(img, path);
    Flash(T(S::Saved));
    Invalidate();
    return true;
}

void Editor::Flash(const wchar_t* text) {
    if (!hwnd_) return;
    SetWindowTextW(hwnd_, (std::wstring(kTitle) + L" — " + text).c_str());
    SetTimer(hwnd_, kFlashTimer, 1600, nullptr);
}

// Mosaic and blur sample the pictures underneath, flattened into one bitmap that is rebuilt
// only when the set of picture layers or the canvas changes.
void Editor::UpdateMosaicSource() {
    if (!HasDoc()) return;
    const auto& shapes = canvas_.doc.cur.shapes;
    bool need = canvas_.tool() == Tool::Mosaic;
    std::vector<const Shape*> key;
    for (auto& s : shapes) {
        if (s->kind == ShapeKind::Image) key.push_back(s.get());
        if (s->kind == ShapeKind::MosaicRect || s->kind == ShapeKind::MosaicPen) need = true;
    }
    const D2D1_RECT_F cv = CanvasRect();
    if (!need) return;
    if (key == flatKey_ && !memcmp(&cv, &flatRect_, sizeof cv) && !flat_.empty()) return;
    const int w = (int)std::lround(cv.right - cv.left), h = (int)std::lround(cv.bottom - cv.top);
    Image flat;
    const bool ok = RenderToImage(w, h, false, [&](ID2D1DeviceContext* dc) {
        dc->Clear(D2D1::ColorF(1, 1, 1, 1));
        dc->SetTransform(D2D1::Matrix3x2F::Translation(-cv.left, -cv.top));
        UiRes r;
        r.Init(dc, scale_);
        for (auto& s : shapes)
            if (s->kind == ShapeKind::Image) canvas_.renderer.Draw(r, *s);
    }, flat);
    if (!ok) return;
    flat_ = std::move(flat);
    flatKey_ = std::move(key);
    flatRect_ = cv;
    canvas_.renderer.SetSource(flat_.px.data(), flat_.w, flat_.h, flat_.w * 4, D2D1::Point2F(cv.left, cv.top));
}

// ---------------------------------------------------------------- view

D2D1_POINT_2F Editor::ToDoc(int x, int y) const { return D2D1::Point2F((x - view_.x) / zoom_, (y - view_.y) / zoom_); }

void Editor::FitView() {
    if (!hwnd_ || !HasDoc()) return;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const D2D1_RECT_F cv = CanvasRect();
    const float cw = cv.right - cv.left, ch = cv.bottom - cv.top;
    const float top = kTopBand * scale_, margin = 20 * scale_;
    const float aw = std::max(50.f, rc.right - margin * 2), ah = std::max(50.f, rc.bottom - top - margin);
    zoom_ = std::min({ 1.f, aw / cw, ah / ch });
    view_.x = std::round((rc.right - cw * zoom_) / 2 - cv.left * zoom_);
    view_.y = std::round(top + (ah - ch * zoom_) / 2 - cv.top * zoom_);
}

void Editor::ZoomAt(float factor, float cx, float cy) {
    const float z = std::clamp(zoom_ * factor, 0.05f, 16.f);
    if (z == zoom_) return;
    // Keep the document point under the cursor fixed.
    view_.x = std::round(cx - (cx - view_.x) * (z / zoom_));
    view_.y = std::round(cy - (cy - view_.y) * (z / zoom_));
    zoom_ = z;
    fit_ = false;
    Layout();
}

void Editor::Layout() {
    if (!hwnd_) return;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    if (fit_) FitView();
    canvas_.uiScale = scale_;
    canvas_.zoom = zoom_;
    canvas_.viewOrigin = view_;
    canvas_.bounds = CanvasRect();
    canvas_.guideHome = ToDoc(rc.right / 2, (int)((rc.bottom + kTopBand * scale_) / 2));
    SyncBars(mainBar_, propsBar_, canvas_);
    if (auto* it = mainBar_.Find(kIdOcr)) it->toggled = ocr_.active;
    ocr_.SyncBar(ocrBar_, kIdOcrCopyAll);
    ocrBar_.visible = ocr_.active;
    if (ocr_.active) propsBar_.visible = false;
    const bool doc = HasDoc();
    for (auto& it : mainBar_.items)
        if (!it.separator && it.id != kIdOpen && it.id != kIdList && !(it.id == barid::Undo || it.id == barid::Redo)) it.enabled = doc;
    mainBar_.scale = propsBar_.scale = ocrBar_.scale = scale_;
    const D2D1_SIZE_F sz = mainBar_.Measure();
    mainBar_.Layout((rc.right - sz.width) / 2, 10 * scale_);
    if (propsBar_.visible) {
        const D2D1_SIZE_F ps = propsBar_.Measure();
        propsBar_.Layout((rc.right - ps.width) / 2, mainBar_.bounds.bottom + 6 * scale_);
        mainBar_.tipAbove = false;
    }
    if (ocrBar_.visible) {
        const D2D1_SIZE_F os = ocrBar_.Measure();
        ocrBar_.Layout((rc.right - os.width) / 2, mainBar_.bounds.bottom + 6 * scale_);
    }
    // A bar wider than the window (a small picture, or a tool with a long property bar) widens the window,
    // kept centred where it was and inside the work area, so no button is cut off.
    RECT wr{};
    GetWindowRect(hwnd_, &wr);
    const int need = MinWindowWidth();
    if (!growing_ && !IsZoomed(hwnd_) && !IsIconic(hwnd_) && wr.right - wr.left < need) {
        MONITORINFO mi{ sizeof mi };
        GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
        const RECT& wa = mi.rcWork;
        const int x = std::clamp<int>((wr.left + wr.right - need) / 2, wa.left, std::max<int>(wa.left, wa.right - need));
        growing_ = true;
        SetWindowPos(hwnd_, nullptr, x, wr.top, need, wr.bottom - wr.top, SWP_NOZORDER | SWP_NOACTIVATE);   // re-enters Layout via WM_SIZE
        growing_ = false;
    }
}

void Editor::Retitle() {
    if (!hwnd_) return;
    RetitleBar(mainBar_, OwnTip);
    OnCanvasChanged();
}

void Editor::OnCanvasChanged() {
    // An undo or redo of a crop changes the canvas: follow it with the view.
    if (ocr_.active && (canvas_.tool() != Tool::None || !ocr_.Matches(canvas_.doc.cur))) ocr_.Close();
    const D2D1_RECT_F cv = CanvasRect();
    if (memcmp(&cv, &lastCanvas_, sizeof cv)) {
        lastCanvas_ = cv;
        fit_ = true;
    }
    Layout();
    Invalidate();
    if (HasDoc()) SetTimer(hwnd_, kCopyTimer, 200, nullptr);   // after a burst of changes (typing, wheel, key repeat)
}

void Editor::UpdateCursor() {
    LPCWSTR id = IDC_ARROW;
    const float fx = (float)cursor_.x, fy = (float)cursor_.y;
    if (panning_ || spaceDown_) id = IDC_SIZEALL;
    else if (mainBar_.Contains(fx, fy) || propsBar_.Contains(fx, fy) || ocrBar_.Contains(fx, fy) || barCapture_ || !HasDoc()) id = IDC_ARROW;
    else if (ocr_.Hit(ToDoc(cursor_.x, cursor_.y)) >= 0) id = IDC_HAND;
    else if (canvas_.tool() == Tool::Crop) id = IDC_CROSS;
    else if (LPCWSTR c = canvas_.CursorAt(ToDoc(cursor_.x, cursor_.y))) id = c;
    SetCursor(LoadCursorW(nullptr, id));
}

// ---------------------------------------------------------------- input

void Editor::MouseDown(int x, int y) {
    cursor_ = { x, y };
    const float fx = (float)x, fy = (float)y;
    for (Toolbar* b : { &propsBar_, &ocrBar_, &mainBar_ }) {
        if (b->OnMouseDown(fx, fy)) {
            barCapture_ = b;
            Invalidate();
            return;
        }
    }
    if (!HasDoc()) return;
    if (spaceDown_) {
        panning_ = true;
        panStart_ = { x, y };
        panView_ = view_;
        return;
    }
    const D2D1_POINT_2F p = ToDoc(x, y);
    if (const int line = ocr_.Hit(p); line >= 0) {   // a recognised line: copy just that one
        Flash(SetClipboardText(TheApp().hwnd, ocr_.lines[(size_t)line].text) ? T(S::CopiedLine) : T(S::CopyFailed));
        return;
    }
    if (canvas_.tool() == Tool::Crop && !canvas_.EditingText()) {
        cropping_ = true;
        cropA_ = cropB_ = p;
        Invalidate();
        return;
    }
    if (canvas_.MouseDown(p, GetKeyState(VK_SHIFT) < 0)) canvasCapture_ = true;
    Invalidate();
}

void Editor::MouseMove(int x, int y) {
    cursor_ = { x, y };
    if (panning_) {
        fit_ = false;
        view_ = D2D1::Point2F(panView_.x + (x - panStart_.x), panView_.y + (y - panStart_.y));
        Layout();
        Invalidate();
        return;
    }
    if (canvasCapture_) {
        canvas_.MouseMove(ToDoc(x, y), GetKeyState(VK_SHIFT) < 0);
        return;
    }
    if (cropping_) {
        cropB_ = ToDoc(x, y);
        Invalidate();
        return;
    }
    if (!barCapture_) {
        bool h = mainBar_.OnMouseMove((float)x, (float)y);
        h |= propsBar_.OnMouseMove((float)x, (float)y);
        h |= ocrBar_.OnMouseMove((float)x, (float)y);
        if (h) {
            SetTimer(hwnd_, kTipTimer, 470, nullptr);
            Invalidate();
        }
        if (ocr_.active && ocr_.MouseMove(ToDoc(x, y))) Invalidate();
    }
    const float fx = (float)x, fy = (float)y;
    canvas_.Hover(ToDoc(x, y), HasDoc() && !barCapture_ && !mainBar_.Contains(fx, fy) && !propsBar_.Contains(fx, fy) && !ocrBar_.Contains(fx, fy));
}

void Editor::MouseUp(int x, int y) {
    cursor_ = { x, y };
    if (panning_) {
        panning_ = false;
        return;
    }
    if (barCapture_) {
        int id = 0;
        barCapture_->OnMouseUp((float)x, (float)y, id);
        barCapture_ = nullptr;
        Invalidate();
        if (id) BarClick(id);
        return;
    }
    if (canvasCapture_) {
        canvasCapture_ = false;
        canvas_.MouseUp(ToDoc(x, y), GetKeyState(VK_SHIFT) < 0);
        Layout();
        Invalidate();
        if (HasDoc()) SetTimer(hwnd_, kCopyTimer, 200, nullptr);   // not every drag end reports a change
        return;
    }
    if (cropping_) {
        cropping_ = false;
        cropB_ = ToDoc(x, y);
        const D2D1_RECT_F cv = CanvasRect();
        D2D1_RECT_F r = geo::RectOf(cropA_, cropB_);
        r = D2D1::RectF(std::round(std::max(r.left, cv.left)), std::round(std::max(r.top, cv.top)), std::round(std::min(r.right, cv.right)),
                        std::round(std::min(r.bottom, cv.bottom)));
        if (r.right - r.left >= 8 && r.bottom - r.top >= 8) {
            DocState before = canvas_.doc.cur;
            canvas_.doc.cur.canvas = r;
            canvas_.doc.PushUndo(before);
            canvas_.SetTool(Tool::None);   // reports the change; the view refits to the new canvas
        } else {
            Invalidate();
        }
    }
}

void Editor::KeyDown(UINT vk, bool ctrl, bool shift) {
    if (ocr_.active) {
        if (vk == VK_ESCAPE) {
            ocr_.Close();
            Layout();
            Invalidate();
            return;
        }
        if (ctrl && vk == 'C' && !ocr_.lines.empty()) {
            BarClick(kIdOcrCopyAll);
            return;
        }
    }
    if (canvas_.KeyDown(vk, ctrl, shift)) return;
    if (ctrl) {
        switch (vk) {
        case 'V':
            if (!PasteFromClipboard()) Flash(T(S::NoClipboardImage));
            break;
        case 'C': CopyToClipboard(); break;
        case 'S': BarClick(kIdSave); break;
        case 'O': BarClick(kIdOpen); break;
        case '0':
            fit_ = true;
            Layout();
            Invalidate();
            break;
        case '1': {
            RECT rc{};
            GetClientRect(hwnd_, &rc);
            ZoomAt(1.f / zoom_, rc.right / 2.f, rc.bottom / 2.f);
            Invalidate();
            break;
        }
        }
        return;
    }
    if (vk == VK_ESCAPE && canvas_.tool() != Tool::None) canvas_.SetTool(Tool::None);
}

void Editor::Char(wchar_t ch) { canvas_.Char(ch); }

void Editor::BarClick(int id) {
    if (HandleBarClick(id, canvas_)) return;
    switch (id) {
    case kIdOpen: {
        std::wstring path;
        if (ShowOpenDialog(hwnd_, path) && !OpenFile(path)) Flash(T(S::CantOpen));
        break;
    }
    case kIdSave: {
        std::wstring path;
        if (HasDoc() && ShowSaveDialog(hwnd_, path, TheApp().cfg.format == 1)) SaveTo(path);
        break;
    }
    case kIdCopy:
        CopyToClipboard();
        break;
    case kIdAddList: {
        auto img = std::make_shared<Image>();
        if (Compose(*img)) TheApp().list.Add(img);
        Invalidate();
        break;
    }
    case kIdList: TheApp().list.Show(); break;
    case kIdOcr:
        if (ocr_.active) {
            ocr_.Close();
            Layout();
            Invalidate();
        } else {
            StartOcr();
        }
        break;
    case kIdOcrCopyAll:
        if (!ocr_.lines.empty()) Flash(SetClipboardText(TheApp().hwnd, ocr_.AllText()) ? T(S::CopiedAllText) : T(S::CopyFailed));
        break;
    }
}

void Editor::StartOcr() {
    if (!HasDoc()) return;
    canvas_.SetTool(Tool::None);
    Image img;
    if (!Compose(img)) return;
    const D2D1_RECT_F cv = CanvasRect();
    ocr_.Begin(img, D2D1::Point2F(cv.left, cv.top), hwnd_, canvas_.doc.cur);
    Layout();
    Invalidate();
}

// ---------------------------------------------------------------- drawing

void Editor::Paint() {
    if (!hwnd_ || !target_.dc()) return;
    if (target_.generation() != G().generation) {
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        target_.Create(hwnd_, rc.right, rc.bottom);
    }
    UpdateMosaicSource();
    auto* dc = target_.Begin();
    if (!dc) return;
    DrawScene(dc);
    if (!target_.End(true)) {
        G().RecreateDevice();
        Invalidate();
    }
}

bool Editor::Dump(const std::wstring& path) {
    if (!hwnd_) return false;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    UpdateMosaicSource();
    Image img;
    if (!RenderToImage(rc.right, rc.bottom, false, [&](ID2D1DeviceContext* dc) { DrawScene(dc); }, img)) return false;
    return SaveImageFile(img, path);
}

void Editor::DrawScene(ID2D1DeviceContext* dc) {
    UiRes r;
    r.Init(dc, scale_);
    dc->Clear(Rgb(0x181818));
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    if (HasDoc()) {
        const D2D1_RECT_F cv = CanvasRect();
        dc->SetTransform(D2D1::Matrix3x2F::Scale(zoom_, zoom_) * D2D1::Matrix3x2F::Translation(view_.x, view_.y));
        dc->PushAxisAlignedClip(cv, D2D1_ANTIALIAS_MODE_ALIASED);
        dc->FillRectangle(cv, r.Color(Rgb(0xFFFFFF)));   // backdrop for transparent pictures
        canvas_.DrawShapes(r);
        dc->PopAxisAlignedClip();
        canvas_.DrawUi(r);
        ocr_.Draw(r, zoom_);
        if (cropping_) {
            const D2D1_RECT_F c = geo::RectOf(cropA_, cropB_);
            const D2D1_COLOR_F dim = D2D1::ColorF(0, 0, 0, 0.5f);
            dc->PushAxisAlignedClip(cv, D2D1_ANTIALIAS_MODE_ALIASED);
            dc->FillRectangle(D2D1::RectF(cv.left, cv.top, cv.right, c.top), r.Color(dim));
            dc->FillRectangle(D2D1::RectF(cv.left, c.bottom, cv.right, cv.bottom), r.Color(dim));
            dc->FillRectangle(D2D1::RectF(cv.left, c.top, c.left, c.bottom), r.Color(dim));
            dc->FillRectangle(D2D1::RectF(c.right, c.top, cv.right, c.bottom), r.Color(dim));
            dc->PopAxisAlignedClip();
            dc->DrawRectangle(c, r.Color(Rgb(kAccent)), std::max(1.f, scale_) / zoom_);
        }
        dc->SetTransform(D2D1::Matrix3x2F::Identity());
    } else {
        const D2D1_RECT_F area = D2D1::RectF(0, kTopBand * scale_, (float)rc.right, (float)rc.bottom);
        DrawLabel(r, T(S::EditorHint), area, 15.f * scale_, Rgb(0xFFFFFF, 0.55f));
    }
    mainBar_.Draw(r);
    propsBar_.Draw(r);
    ocrBar_.Draw(r);
}
