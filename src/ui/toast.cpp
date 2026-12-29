#include "common.h"
#include "ui/toast.h"

namespace {
const wchar_t* kClass = L"FS_Toast";
std::wstring g_text;
int g_dpi = 96;

HFONT MakeFont() {
    return CreateFontW(-MulDiv(15, g_dpi, 96), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
}

LRESULT CALLBACK ToastProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        KillTimer(h, w);
        ShowWindow(h, SW_HIDE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(0x1F, 0x1F, 0x1F));
        FillRect(dc, &rc, bg);
        DeleteObject(bg);
        HFONT font = MakeFont();
        HGDIOBJ old = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        DrawTextW(dc, g_text.c_str(), -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, old);
        DeleteObject(font);
        EndPaint(h, &ps);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
}   // namespace

void ShowToast(const std::wstring& text) {
    static HWND hwnd = nullptr;
    if (!hwnd) {
        WNDCLASSEXW wc{ sizeof wc };
        wc.lpfnWndProc = ToastProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kClass;
        RegisterClassExW(&wc);
        hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, kClass, L"", WS_POPUP,
                               0, 0, 16, 16, nullptr, nullptr, wc.hInstance, nullptr);
        if (!hwnd) return;
        SetLayeredWindowAttributes(hwnd, 0, 240, LWA_ALPHA);
        SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE);   // the next capture may start while it is still up
    }
    g_text = text;
    POINT cp{};
    GetCursorPos(&cp);
    HMONITOR mon = MonitorFromPoint(cp, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{ sizeof mi };
    GetMonitorInfoW(mon, &mi);
    UINT dx = 96, dy = 96;
    GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy);
    g_dpi = (int)dx;

    RECT tr{};
    if (HDC dc = GetDC(hwnd)) {
        HFONT font = MakeFont();
        HGDIOBJ old = SelectObject(dc, font);
        DrawTextW(dc, g_text.c_str(), -1, &tr, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, old);
        DeleteObject(font);
        ReleaseDC(hwnd, dc);
    }
    const int w = tr.right + MulDiv(36, g_dpi, 96), h = MulDiv(40, g_dpi, 96), rad = MulDiv(16, g_dpi, 96);
    SetWindowRgn(hwnd, CreateRoundRectRgn(0, 0, w + 1, h + 1, rad, rad), FALSE);
    SetWindowPos(hwnd, HWND_TOPMOST, (mi.rcWork.left + mi.rcWork.right - w) / 2, mi.rcWork.bottom - h - MulDiv(56, g_dpi, 96), w, h,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(hwnd, nullptr, FALSE);
    SetTimer(hwnd, 1, 1500, nullptr);
}
