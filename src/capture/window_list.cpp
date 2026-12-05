#include "common.h"
#include "capture/capture.h"

namespace {
struct Ctx {
    std::vector<WinInfo>* out;
    RectI bounds;
    DWORD pid;
};

BOOL CALLBACK EnumProc(HWND h, LPARAM lp) {
    auto* c = (Ctx*)lp;
    if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == c->pid) return TRUE;
    BOOL cloaked = FALSE;
    DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
    if (cloaked) return TRUE;
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if ((ex & WS_EX_TRANSPARENT) && (ex & WS_EX_LAYERED)) return TRUE;   // click-through overlays
    wchar_t cls[64] = {};
    GetClassNameW(h, cls, 64);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW")) return TRUE;   // desktop: handled as monitor fallback
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(h, &r);
    RectI rc = Intersect(FromRECT(r), c->bounds);
    if (rc.w() < 8 || rc.h() < 8) return TRUE;
    c->out->push_back({ h, rc });
    return TRUE;
}

BOOL CALLBACK MonProc(HMONITOR, HDC, LPRECT r, LPARAM lp) {
    ((std::vector<RectI>*)lp)->push_back(FromRECT(*r));
    return TRUE;
}
}

void EnumTopWindows(std::vector<WinInfo>& out, const RectI& bounds) {
    out.clear();
    Ctx c{ &out, bounds, GetCurrentProcessId() };
    EnumWindows(EnumProc, (LPARAM)&c);
}

void EnumMonitorRects(std::vector<RectI>& out) {
    out.clear();
    EnumDisplayMonitors(nullptr, nullptr, MonProc, (LPARAM)&out);
}
