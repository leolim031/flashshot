#include "common.h"
#include "list/shot_list.h"
#include "app.h"
#include "i18n.h"
#include "output/output.h"
#include "ui/toast.h"

using namespace ui;

namespace {
const wchar_t* kClass = L"FS_List";
enum : int { kIdCopyAll = 1, kIdClear = 2 };
enum : UINT_PTR { kTipTimer = 1 };
const float kTopBand = 64.f;                 // DIPs above the grid: the toolbar
const int kThumbW = 384, kThumbH = 260;      // pixels: a cell at 200 %

bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

void PostThumb(HWND to, ShotList::ThumbMsg&& msg) {
    auto* p = new ShotList::ThumbMsg(std::move(msg));
    if (!PostMessageW(to, WM_LIST_THUMB, 0, (LPARAM)p)) delete p;
}

template <class F>
void EachFile(const std::wstring& pattern, F&& f) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do f(fd);
    while (FindNextFileW(h, &fd));
    FindClose(h);
}
}   // namespace

// ---------------------------------------------------------------- storage

std::wstring ShotList::Folder(const wchar_t* sub) const {
    std::wstring dir = root_;
    if (dir.empty()) {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p))) dir = std::wstring(p) + L"\\Flashshot";
        CoTaskMemFree(p);
        if (dir.empty()) return {};
    }
    dir += L"\\";
    dir += sub;
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    return dir;
}

void ShotList::Init(HINSTANCE inst) {
    inst_ = inst;
    LoadFolder();
}

void ShotList::LoadFolder() {
    items_.clear();
    const std::wstring dir = Folder(L"list");
    if (dir.empty()) return;
    std::vector<std::wstring> names;   // the time stamp in the name gives the order
    EachFile(dir + L"\\*.png", [&](const WIN32_FIND_DATAW& fd) {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) names.push_back(fd.cFileName);
    });
    std::sort(names.begin(), names.end());
    for (auto& n : names) {
        Item it;
        it.id = nextId_++;
        it.path = dir + L"\\" + n;
        items_.push_back(std::move(it));
    }
    PurgeCopies();
}

void ShotList::UseFolder(const std::wstring& dir) {
    WaitForSaves();
    root_ = dir;
    LoadFolder();
    LoadThumbs();
    Changed();
}

void ShotList::Add(std::shared_ptr<Image> img) {
    const std::wstring dir = Folder(L"list");
    if (!img || img->empty() || dir.empty()) {
        ShowToast(T(S::ListAddFailed));
        return;
    }
    Item it;
    it.id = nextId_++;
    it.path = dir + L"\\" + TimestampName(L"png");
    it.loading = true;
    it.saved = std::async(std::launch::async, [img, path = it.path, id = it.id, to = TheApp().hwnd] {
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        ThumbMsg m;
        m.id = id;
        if (ScaleToFit(*img, kThumbW, kThumbH, m.thumb)) PostThumb(to, std::move(m));
        // Written under another name first: an interrupted write never shows up as a broken picture.
        const std::wstring tmp = path + L".tmp";
        const bool ok = SaveImageFile(*img, tmp) && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
        if (!ok) {
            Log(L"list: save failed: %s", path.c_str());
            DeleteFileW(tmp.c_str());
            ThumbMsg f;
            f.id = id;
            f.failed = true;
            PostThumb(to, std::move(f));
        }
        if (com) CoUninitialize();
        return ok;
    }).share();
    items_.push_back(std::move(it));
    Changed();
    ShowToast(Format(T(S::ListAdded), (int)items_.size()));
}

// Thumbnails of files from earlier sessions, read one after another in the background.
void ShotList::LoadThumbs() {
    std::vector<std::pair<uint32_t, std::wstring>> todo;
    for (auto& it : items_) {
        if (it.thumb || it.loading) continue;
        it.loading = true;
        todo.emplace_back(it.id, it.path);
    }
    if (todo.empty()) return;
    std::thread([todo = std::move(todo), to = TheApp().hwnd] {
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        for (auto& [id, path] : todo) {
            Image img;
            ThumbMsg m;
            m.id = id;
            if (LoadImageFile(path, img) && ScaleToFit(img, kThumbW, kThumbH, m.thumb)) PostThumb(to, std::move(m));
        }
        if (com) CoUninitialize();
    }).detach();
}

void ShotList::OnThumb(LPARAM l) {
    std::unique_ptr<ThumbMsg> m((ThumbMsg*)l);
    if (!m) return;
    auto it = std::find_if(items_.begin(), items_.end(), [&](const Item& i) { return i.id == m->id; });
    if (m->failed) {
        if (it != items_.end()) items_.erase(it);
        Changed();
        ShowToast(T(S::ListAddFailed));
        return;
    }
    if (it == items_.end()) return;
    it->thumb = std::make_shared<Image>(std::move(m->thumb));
    it->bmp = nullptr;
    Invalidate();
}

// Deletes the file. When it is still being written, or someone is reading it (our thumbnail loader, or the program
// it was just pasted into: a hard link shares the lock), a background thread finishes the job; otherwise the
// picture would be back in the list after a restart.
void ShotList::Discard(Item& it) {
    auto gone = [](const std::wstring& path) { return DeleteFileW(path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND; };
    const bool writing = it.saved.valid() && it.saved.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
    if (!writing && gone(it.path)) return;
    std::thread([saved = std::move(it.saved), path = it.path, gone] {
        if (saved.valid()) saved.wait();
        for (int i = 0; i < 600; ++i) {   // a minute
            if (gone(path)) return;
            Sleep(100);
        }
        Log(L"list: could not delete %s", path.c_str());
    }).detach();
}

void ShotList::Remove(size_t i) {
    if (i >= items_.size()) return;
    Discard(items_[i]);
    items_.erase(items_.begin() + (ptrdiff_t)i);
    Changed();
}

void ShotList::Clear() {
    for (auto& it : items_) Discard(it);
    items_.clear();
    PurgeCopies();
    Changed();
}

void ShotList::WaitForSaves() {
    for (auto& it : items_)
        if (it.saved.valid()) it.saved.wait();
}

int ShotList::CopyAll() {
    WaitForSaves();
    std::erase_if(items_, [](const Item& i) { return !Exists(i.path); });   // failed to save, or deleted by hand
    Changed();
    if (items_.empty()) return 0;
    PurgeCopies();
    FILETIME now{};
    GetSystemTimePreciseAsFileTime(&now);
    const std::wstring dir = Folder(Format(L"clip\\%08x%08x", now.dwHighDateTime, now.dwLowDateTime).c_str());
    std::vector<std::wstring> files;
    for (auto& it : items_) {
        const std::wstring to = dir + it.path.substr(it.path.find_last_of(L'\\'));
        if (CreateHardLinkW(to.c_str(), it.path.c_str(), nullptr) || CopyFileW(it.path.c_str(), to.c_str(), FALSE)) files.push_back(to);
    }
    const bool ok = SetClipboardFiles(TheApp().hwnd, files);
    ShowToast(ok ? Format(T(S::ListCopied), (int)files.size()) : std::wstring(T(S::CopyFailed)));
    return ok ? (int)files.size() : 0;
}

void ShotList::PurgeCopies() const {
    const std::wstring base = Folder(L"clip");
    if (base.empty()) return;
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    const uint64_t now = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime, day = 24ull * 3600 * 10'000'000;
    std::vector<std::wstring> old;
    EachFile(base + L"\\*", [&](const WIN32_FIND_DATAW& fd) {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || fd.cFileName[0] == L'.') return;
        const uint64_t made = ((uint64_t)fd.ftCreationTime.dwHighDateTime << 32) | fd.ftCreationTime.dwLowDateTime;
        if (made + day < now) old.push_back(base + L"\\" + fd.cFileName);
    });
    for (auto& dir : old) {
        std::vector<std::wstring> files;
        EachFile(dir + L"\\*.png", [&](const WIN32_FIND_DATAW& fd) { files.push_back(dir + L"\\" + fd.cFileName); });
        for (auto& f : files) DeleteFileW(f.c_str());
        RemoveDirectoryW(dir.c_str());
    }
}

// ---------------------------------------------------------------- window

bool ShotList::EnsureWindow() {
    if (hwnd_) return true;
    WNDCLASSEXW wc{ sizeof wc };
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = WndProcS;
    wc.hInstance = inst_;
    wc.lpszClassName = kClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = TheApp().bigIcon();
    wc.hIconSm = TheApp().icon();
    RegisterClassExW(&wc);

    POINT cp{};
    GetCursorPos(&cp);
    const HMONITOR mon = MonitorFromPoint(cp, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{ sizeof mi };
    GetMonitorInfoW(mon, &mi);
    UINT dx = 96, dy = 96;
    GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy);
    const RECT& wa = mi.rcWork;
    const int w = std::min<int>(MulDiv(728, (int)dx, 96), wa.right - wa.left), h = std::min<int>(MulDiv(580, (int)dx, 96), wa.bottom - wa.top);
    hwnd_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP, kClass, L"Flashshot", WS_OVERLAPPEDWINDOW, wa.left + (wa.right - wa.left - w) / 2,
                            wa.top + (wa.bottom - wa.top - h) / 2, w, h, nullptr, nullptr, inst_, this);
    if (!hwnd_) return false;
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    scale_ = std::max(1.f, GetDpiForWindow(hwnd_) / 96.f);
    bar_.Add(kIdCopyAll, Icon::None, L"");
    bar_.AddSeparator();
    bar_.Add(kIdClear, Icon::None, L"");
    bar_.visible = true;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    if (!target_.Create(hwnd_, rc.right, rc.bottom)) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        bar_.items.clear();
        return false;
    }
    return true;
}

void ShotList::Show() {
    if (!EnsureWindow()) return;
    LoadThumbs();
    Changed();
    ShowWindow(hwnd_, IsIconic(hwnd_) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);
}

void ShotList::Retitle() { Changed(); }

// The items or the language changed: title, buttons, grid.
void ShotList::Changed() {
    if (!hwnd_) return;
    const int n = (int)items_.size();
    SetWindowTextW(hwnd_, (n ? Format(L"%s (%d)", T(S::List), n) : std::wstring(T(S::List))).c_str());
    if (auto* it = bar_.Find(kIdCopyAll)) {
        it->label = T(S::ListCopyAll);
        it->tip = T(S::CopyCtrlC);
        it->enabled = n > 0;
    }
    if (auto* it = bar_.Find(kIdClear)) {
        it->label = T(S::ListClear);
        it->enabled = n > 0;
    }
    if (!n) bar_.OnMouseLeave();
    hover_ = -1;   // indices moved; the next mouse move finds the cell again
    hoverRemove_ = false;
    Layout();
    Invalidate();
}

void ShotList::Layout() {
    if (!hwnd_) return;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    bar_.scale = scale_;
    bar_.Layout((rc.right - bar_.Measure().width) / 2, 10 * scale_);
    grid_ = ShotGrid::Make((int)items_.size(), (float)rc.right, (float)rc.bottom, kTopBand * scale_, scale_);
    scroll_ = std::clamp(scroll_, 0.f, grid_.maxScroll);
}

void ShotList::ScrollTo(float y) {
    scroll_ = std::clamp(y, 0.f, grid_.maxScroll);
    POINT p{};
    GetCursorPos(&p);
    ScreenToClient(hwnd_, &p);
    MouseMove(p.x, p.y);   // another cell may be under the pointer now
    Invalidate();
}

LRESULT CALLBACK ShotList::WndProcS(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE) {
        auto* self = (ShotList*)((CREATESTRUCTW*)l)->lpCreateParams;
        self->hwnd_ = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
    }
    auto* self = (ShotList*)GetWindowLongPtrW(h, GWLP_USERDATA);
    return self ? self->WndProc(m, w, l) : DefWindowProcW(h, m, w, l);
}

LRESULT ShotList::WndProc(UINT m, WPARAM w, LPARAM l) {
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
    case WM_GETMINMAXINFO:
        ((MINMAXINFO*)l)->ptMinTrackSize = { (LONG)(300 * scale_), (LONG)(300 * scale_) };
        return 0;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd_, 0 };
        TrackMouseEvent(&tme);
        MouseMove(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    }
    case WM_MOUSELEAVE:
        MouseMove(-1, -1);
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        SetCapture(hwnd_);
        MouseDown(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd_) ReleaseCapture();
        MouseUp(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    case WM_MOUSEWHEEL:
        ScrollTo(scroll_ - GET_WHEEL_DELTA_WPARAM(w) / 120.f * 80 * scale_);
        return 0;
    case WM_KEYDOWN: {
        const float page = (grid_.cellH + grid_.gap) * 2;
        if (w == VK_ESCAPE) SendMessageW(hwnd_, WM_CLOSE, 0, 0);
        else if (w == 'C' && GetKeyState(VK_CONTROL) < 0) CopyAll();
        else if (w == VK_PRIOR) ScrollTo(scroll_ - page);
        else if (w == VK_NEXT) ScrollTo(scroll_ + page);
        else if (w == VK_HOME) ScrollTo(0);
        else if (w == VK_END) ScrollTo(grid_.maxScroll);
        return 0;
    }
    case WM_TIMER:
        KillTimer(hwnd_, w);
        Invalidate();
        return 0;
    case WM_CLOSE:   // hides; the list stays
        ShowWindow(hwnd_, SW_HIDE);
        for (auto& it : items_) it.bmp = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd_, m, w, l);
}

// ---------------------------------------------------------------- input

D2D1_RECT_F ShotList::RemoveBox(int i) const {
    const D2D1_RECT_F c = grid_.Cell(i, scroll_);
    const float d = 24 * scale_, in = 6 * scale_;
    return D2D1::RectF(c.right - in - d, c.top + in, c.right - in, c.top + in + d);
}

int ShotList::HitRemove(float x, float y) const {
    const int i = grid_.Hit(x, y, scroll_);
    if (i < 0) return -1;
    const D2D1_RECT_F b = RemoveBox(i);
    return x >= b.left && x < b.right && y >= b.top && y < b.bottom ? i : -1;
}

void ShotList::MouseMove(int x, int y) {
    const float fx = (float)x, fy = (float)y;
    if (bar_.OnMouseMove(fx, fy)) {
        SetTimer(hwnd_, kTipTimer, 470, nullptr);
        Invalidate();
    }
    const int h = grid_.Hit(fx, fy, scroll_);
    const bool r = HitRemove(fx, fy) >= 0;
    if (h != hover_ || r != hoverRemove_) {
        hover_ = h;
        hoverRemove_ = r;
        Invalidate();
    }
}

void ShotList::MouseDown(int x, int y) {
    pressedId_ = 0;
    if (!bar_.OnMouseDown((float)x, (float)y)) {
        const int i = HitRemove((float)x, (float)y);
        if (i >= 0) pressedId_ = items_[(size_t)i].id;
    }
    Invalidate();
}

void ShotList::MouseUp(int x, int y) {
    const uint32_t held = pressedId_;
    pressedId_ = 0;
    int id = 0;
    if (bar_.OnMouseUp((float)x, (float)y, id)) {
        Invalidate();
        if (id == kIdCopyAll) CopyAll();
        else if (id == kIdClear) Clear();
        return;
    }
    const int i = HitRemove((float)x, (float)y);
    if (held && i >= 0 && items_[(size_t)i].id == held) {
        Remove((size_t)i);
        MouseMove(x, y);   // the next picture slid under the pointer
    }
}

// ---------------------------------------------------------------- drawing

void ShotList::Paint() {
    if (!hwnd_ || !target_.dc()) return;
    if (target_.generation() != G().generation) {
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        target_.Create(hwnd_, rc.right, rc.bottom);
    }
    auto* dc = target_.Begin();
    if (!dc) return;
    DrawScene(dc);
    if (!target_.End(true)) {
        G().RecreateDevice();
        Invalidate();
    }
}

bool ShotList::Dump(const std::wstring& path) {
    if (!hwnd_) return false;
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    Image img;
    if (!RenderToImage(rc.right, rc.bottom, false, [&](ID2D1DeviceContext* dc) { DrawScene(dc); }, img)) return false;
    return SaveImageFile(img, path);
}

void ShotList::DrawScene(ID2D1DeviceContext* dc) {
    UiRes r;
    r.Init(dc, scale_);
    const float s = scale_;
    dc->Clear(Rgb(0x181818));
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const float w = (float)rc.right, h = (float)rc.bottom, top = kTopBand * s;
    if (bmpGen_ != G().generation) {
        for (auto& it : items_) it.bmp = nullptr;
        bmpGen_ = G().generation;
    }
    if (items_.empty()) DrawLabel(r, T(S::ListEmpty), D2D1::RectF(0, top, w, h - top / 2), 15.f * s, Rgb(0xFFFFFF, 0.55f));

    dc->PushAxisAlignedClip(D2D1::RectF(0, top - 4 * s, w, h), D2D1_ANTIALIAS_MODE_ALIASED);
    for (int i = 0; i < (int)items_.size(); ++i) {
        Item& it = items_[(size_t)i];
        const D2D1_RECT_F c = grid_.Cell(i, scroll_);
        if (c.bottom < 0 || c.top > h) continue;
        const auto rr = D2D1::RoundedRect(c, 8 * s, 8 * s);
        dc->FillRoundedRectangle(rr, r.Color(Rgb(i == hover_ ? 0x333333 : 0x262626)));
        if (!it.bmp && it.thumb && !it.thumb->empty())
            it.bmp = BitmapFromPixels(dc, it.thumb->px.data(), it.thumb->w, it.thumb->h, it.thumb->w * 4, it.thumb->alpha);
        if (it.bmp) {
            const float pad = 8 * s, aw = c.right - c.left - 2 * pad, ah = c.bottom - c.top - 2 * pad;
            const float tw = (float)it.thumb->w, th = (float)it.thumb->h;
            const float z = std::min({ s, aw / tw, ah / th });   // small pictures are not blown up
            const float x = std::round((c.left + c.right - tw * z) / 2), y = std::round((c.top + c.bottom - th * z) / 2);
            const D2D1_RECT_F d = D2D1::RectF(x, y, x + std::max(1.f, std::round(tw * z)), y + std::max(1.f, std::round(th * z)));
            if (it.thumb->alpha) dc->FillRectangle(d, r.Color(Rgb(0xFFFFFF)));   // backdrop for transparent pictures
            dc->DrawBitmap(it.bmp.get(), &d, 1.f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
        }
        if (i == hover_) {
            const D2D1_RECT_F b = RemoveBox(i);
            const D2D1_POINT_2F m = D2D1::Point2F((b.left + b.right) / 2, (b.top + b.bottom) / 2);
            const float rad = (b.right - b.left) / 2, ic = 8 * s;
            dc->FillEllipse(D2D1::Ellipse(m, rad, rad), r.Color(hoverRemove_ ? Rgb(0xE5484D) : Rgb(kPanel, 0.92f)));
            DrawIcon(r, Icon::Close, D2D1::RectF(m.x - ic, m.y - ic, m.x + ic, m.y + ic), Rgb(0xFFFFFF, 0.95f));
        }
    }
    dc->PopAxisAlignedClip();
    if (grid_.maxScroll > 0) {
        const float track = h - top - 8 * s, len = std::max(28 * s, track * track / (track + grid_.maxScroll));
        const float y = top + (track - len) * scroll_ / grid_.maxScroll, x = w - 7 * s;
        dc->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + 4 * s, y + len), 2 * s, 2 * s), r.Color(Rgb(0xFFFFFF, 0.28f)));
    }
    bar_.Draw(r);
}
