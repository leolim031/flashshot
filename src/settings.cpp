#include "common.h"
#include "settings.h"
#include "app.h"
#include <commctrl.h>

namespace {
const wchar_t* kClass = L"FS_Settings";
const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* kRunName = L"Flashshot";
enum : int { kIdHkCapture = 10, kIdHkEditor = 11, kIdAutoSave = 12, kIdDir = 13, kIdBrowse = 14, kIdFormat = 15, kIdAutostart = 16, kIdLang = 17 };
const int kClientW = 460, kClientH = 342;   // DIPs

struct Placed {
    HWND h;
    RECT dip;
};

struct State {
    HWND hwnd = nullptr;
    HWND hkCap = nullptr, hkEd = nullptr, chkSave = nullptr, edDir = nullptr, cbFmt = nullptr, chkAuto = nullptr, cbLang = nullptr;
    Hotkey cap, ed;
    std::wstring dir;
    bool dirChanged = false;
    int capturing = 0;   // control id of the hotkey box waiting for a key
    HFONT font = nullptr;
    std::vector<Placed> ctls;
} g;

bool IsModifierKey(UINT vk) {
    return vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN || vk == VK_LSHIFT || vk == VK_RSHIFT ||
           vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_LMENU || vk == VK_RMENU;
}

UINT CurrentMods() {
    UINT m = 0;
    if (GetKeyState(VK_CONTROL) < 0) m |= MOD_CONTROL;
    if (GetKeyState(VK_SHIFT) < 0) m |= MOD_SHIFT;
    if (GetKeyState(VK_MENU) < 0) m |= MOD_ALT;
    if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) m |= MOD_WIN;
    return m;
}

void RefreshHotkeyText() {
    if (g.hkCap) SetWindowTextW(g.hkCap, g.capturing == kIdHkCapture ? T(S::SetPressKey) : HotkeyName(g.cap).c_str());
    if (g.hkEd) SetWindowTextW(g.hkEd, g.capturing == kIdHkEditor ? T(S::SetPressKey) : HotkeyName(g.ed).c_str());
}

void EndCapture() {
    if (!g.capturing) return;
    g.capturing = 0;
    RefreshHotkeyText();
    TheApp().RegisterHotkeys();
}

void BeginCapture(int id) {
    if (g.capturing) EndCapture();
    g.capturing = id;
    TheApp().UnregisterHotkeys();   // otherwise the current hotkey never reaches this window
    RefreshHotkeyText();
}

// Button that records the next key combination while it is "armed".
LRESULT CALLBACK HotkeyBoxProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) {
    const bool armed = g.capturing == (int)id;
    auto take = [&](UINT vk) {
        Hotkey hk{ CurrentMods(), vk };
        if (!HotkeyAllowed(hk)) return;
        (id == kIdHkCapture ? g.cap : g.ed) = hk;
        EndCapture();
    };
    switch (m) {
    case WM_GETDLGCODE:
        if (armed) return DLGC_WANTALLKEYS;
        break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (armed) {
            const UINT vk = (UINT)w;
            if (vk == VK_ESCAPE && !CurrentMods()) EndCapture();
            else if (!IsModifierKey(vk)) take(vk);
            return 0;
        }
        break;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (armed) {
            if (w == VK_SNAPSHOT) take(VK_SNAPSHOT);   // PrtSc only ever sends key-up
            return 0;
        }
        break;
    case WM_CHAR:
    case WM_SYSCHAR:
        if (armed) return 0;
        break;
    case WM_KILLFOCUS:
        if (armed) EndCapture();
        break;
    case WM_NCDESTROY:
        RemoveWindowSubclass(h, HotkeyBoxProc, id);
        break;
    }
    return DefSubclassProc(h, m, w, l);
}

void ApplyLayout(UINT dpi) {
    if (g.font) DeleteObject(g.font);
    NONCLIENTMETRICSW ncm{ sizeof ncm };
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0, dpi);
    g.font = CreateFontIndirectW(&ncm.lfMessageFont);
    for (auto& c : g.ctls) {
        MoveWindow(c.h, MulDiv(c.dip.left, (int)dpi, 96), MulDiv(c.dip.top, (int)dpi, 96), MulDiv(c.dip.right - c.dip.left, (int)dpi, 96),
                   MulDiv(c.dip.bottom - c.dip.top, (int)dpi, 96), FALSE);
        SendMessageW(c.h, WM_SETFONT, (WPARAM)g.font, FALSE);
    }
    InvalidateRect(g.hwnd, nullptr, TRUE);
}

HWND Add(const wchar_t* cls, const wchar_t* text, DWORD style, int id, int x, int y, int w, int h, DWORD ex = 0) {
    HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g.hwnd, (HMENU)(INT_PTR)id, TheApp().inst, nullptr);
    if (c) g.ctls.push_back({ c, { x, y, x + w, y + h } });
    return c;
}

void BrowseFolder() {
    com_ptr<IFileOpenDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dlg.put())))) return;
    DWORD opt = 0;
    dlg->GetOptions(&opt);
    dlg->SetOptions(opt | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    if (FAILED(dlg->Show(g.hwnd))) return;
    com_ptr<IShellItem> item;
    if (FAILED(dlg->GetResult(item.put()))) return;
    PWSTR p = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) {
        g.dir = p;
        g.dirChanged = true;
        SetWindowTextW(g.edDir, p);
    }
    CoTaskMemFree(p);
}

void Commit() {
    EndCapture();
    App& app = TheApp();
    Config& c = app.cfg;
    const Hotkey oldCap = c.hkCapture, oldEd = c.hkEditor;
    c.hkCapture = g.cap;
    c.hkEditor = g.ed;
    const int ok = app.RegisterHotkeys();
    if (ok != 3) {
        const Hotkey& bad = (ok & 1) ? g.ed : g.cap;
        c.hkCapture = oldCap;
        c.hkEditor = oldEd;
        app.RegisterHotkeys();
        MessageBoxW(g.hwnd, Format(T(S::SetHotkeyFailed), HotkeyName(bad).c_str()).c_str(), L"Flashshot", MB_OK | MB_ICONWARNING);
        return;
    }
    c.autoSave = SendMessageW(g.chkSave, BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (g.dirChanged) c.saveDir = g.dir;
    c.format = (int)SendMessageW(g.cbFmt, CB_GETCURSEL, 0, 0) == 1 ? 1 : 0;
    c.Save();
    const bool autostart = SendMessageW(g.chkAuto, BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (autostart != AutostartEnabled()) SetAutostart(autostart);
    const Lang lang = SendMessageW(g.cbLang, CB_GETCURSEL, 0, 0) == (LRESULT)Lang::En ? Lang::En : Lang::Zh;
    DestroyWindow(g.hwnd);
    if (lang != i18n::Current()) app.SetLanguage(lang, true);   // stored only when the user actually changed it
}

LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case kIdHkCapture:
        case kIdHkEditor:
            if (HIWORD(w) == BN_CLICKED) BeginCapture(LOWORD(w));
            return 0;
        case kIdBrowse: BrowseFolder(); return 0;
        case IDOK: Commit(); return 0;
        case IDCANCEL: DestroyWindow(h); return 0;
        }
        break;
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)w, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_DPICHANGED: {
        const RECT* r = (const RECT*)l;
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        ApplyLayout(HIWORD(w));
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        EndCapture();
        if (g.font) DeleteObject(g.font);
        g = State{};
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
}   // namespace

bool HotkeyAllowed(const Hotkey& hk) {
    if (!hk.vk || IsModifierKey(hk.vk)) return false;
    if (hk.mods & (MOD_CONTROL | MOD_ALT | MOD_WIN)) return true;
    // Without Ctrl / Alt / Win only keys that are not used for typing.
    return hk.vk == VK_SNAPSHOT || hk.vk == VK_PAUSE || hk.vk == VK_SCROLL || (hk.vk >= VK_F1 && hk.vk <= VK_F24);
}

std::wstring HotkeyName(const Hotkey& hk) {
    if (!hk.vk) return T(S::HotkeyNone);
    std::wstring s;
    if (hk.mods & MOD_CONTROL) s += L"Ctrl+";
    if (hk.mods & MOD_SHIFT) s += L"Shift+";
    if (hk.mods & MOD_ALT) s += L"Alt+";
    if (hk.mods & MOD_WIN) s += L"Win+";
    if (hk.vk == VK_SNAPSHOT) return s + L"PrtSc";
    if (hk.vk >= VK_F1 && hk.vk <= VK_F24) return s + Format(L"F%d", (int)(hk.vk - VK_F1 + 1));
    if ((hk.vk >= '0' && hk.vk <= '9') || (hk.vk >= 'A' && hk.vk <= 'Z')) return s + (wchar_t)hk.vk;
    UINT sc = MapVirtualKeyW(hk.vk, MAPVK_VK_TO_VSC);
    switch (hk.vk) {   // extended keys need the flag to get their own name
    case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT:
    case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN:
        sc |= 0x100;
        break;
    }
    wchar_t name[64]{};
    if (sc && GetKeyNameTextW((LONG)(sc << 16), name, 64) > 0) return s + name;
    return s + Format(L"0x%02X", hk.vk);
}

bool AutostartEnabled() {
    wchar_t buf[1024]{};
    DWORD sz = sizeof buf;
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunName, RRF_RT_REG_SZ, nullptr, buf, &sz) == ERROR_SUCCESS && buf[0];
}

bool SetAutostart(bool on) {
    if (!on) {
        const LSTATUS r = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunName);
        return r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND;
    }
    wchar_t exe[1024]{};
    if (!GetModuleFileNameW(nullptr, exe, 1024)) return false;
    const std::wstring v = L"\"" + std::wstring(exe) + L"\"";
    return RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunName, REG_SZ, v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

HWND SettingsWindow() { return g.hwnd; }

namespace {
HRESULT CALLBACK PickerProc(HWND h, UINT n, WPARAM, LPARAM, LONG_PTR) {
    if (n == TDN_CREATED) SetForegroundWindow(h);   // shown before the tray icon exists: nothing else brings it forward
    return S_OK;
}
}

Lang PickLanguage(HINSTANCE inst) {
    enum : int { kZh = 100, kEn = 101 };
    const Lang def = i18n::SystemDefault();
    const TASKDIALOG_BUTTON buttons[] = { { kZh, i18n::LangName(Lang::Zh) }, { kEn, i18n::LangName(Lang::En) } };
    TASKDIALOGCONFIG tc{ sizeof tc };
    tc.hInstance = inst;
    tc.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION;
    tc.pszWindowTitle = L"Flashshot";
    tc.pszMainIcon = MAKEINTRESOURCEW(1);
    tc.pszMainInstruction = L"选择界面语言 / Choose your language";
    tc.pszContent = L"之后可以在设置里更改。\nYou can change this later in Settings.";
    tc.pButtons = buttons;
    tc.cButtons = (UINT)std::size(buttons);
    tc.nDefaultButton = def == Lang::En ? kEn : kZh;
    tc.pfCallback = PickerProc;
    int pressed = 0;
    if (FAILED(TaskDialogIndirect(&tc, &pressed, nullptr, nullptr))) return def;
    return pressed == kEn ? Lang::En : pressed == kZh ? Lang::Zh : def;
}

void ShowSettings(HINSTANCE inst) {
    if (g.hwnd) {
        SetForegroundWindow(g.hwnd);
        return;
    }
    WNDCLASSEXW wc{ sizeof wc };
    wc.lpfnWndProc = Proc;
    wc.hInstance = inst;
    wc.lpszClassName = kClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.hIcon = TheApp().bigIcon();
    wc.hIconSm = TheApp().icon();
    RegisterClassExW(&wc);

    POINT cp{};
    GetCursorPos(&cp);
    HMONITOR mon = MonitorFromPoint(cp, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{ sizeof mi };
    GetMonitorInfoW(mon, &mi);
    UINT dpi = 96, dpiY = 96;
    GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dpi, &dpiY);
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, ex = WS_EX_DLGMODALFRAME;
    RECT wr{ 0, 0, MulDiv(kClientW, (int)dpi, 96), MulDiv(kClientH, (int)dpi, 96) };
    AdjustWindowRectExForDpi(&wr, style, FALSE, ex, dpi);
    const int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    const RECT& wa = mi.rcWork;
    g.hwnd = CreateWindowExW(ex, kClass, T(S::SettingsTitle), style, wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2,
                             ww, wh, nullptr, nullptr, inst, nullptr);
    if (!g.hwnd) return;

    const Config& c = TheApp().cfg;
    g.cap = c.hkCapture;
    g.ed = c.hkEditor;
    g.dir = c.saveDir.empty() ? ScreenshotDir(L"") : c.saveDir;
    g.dirChanged = false;

    Add(L"STATIC", T(S::SetLanguage), SS_LEFT | SS_CENTERIMAGE, -1, 20, 20, 130, 28);
    g.cbLang = Add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, kIdLang, 160, 20, 150, 200);
    Add(L"STATIC", T(S::SetHkCapture), SS_LEFT | SS_CENTERIMAGE, -1, 20, 58, 130, 28);
    g.hkCap = Add(L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, kIdHkCapture, 160, 58, 190, 28);
    Add(L"STATIC", T(S::SetHkEditor), SS_LEFT | SS_CENTERIMAGE, -1, 20, 96, 130, 28);
    g.hkEd = Add(L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, kIdHkEditor, 160, 96, 190, 28);
    g.chkSave = Add(L"BUTTON", T(S::SetAutoSave), BS_AUTOCHECKBOX | WS_TABSTOP, kIdAutoSave, 20, 142, 330, 24);
    g.edDir = Add(L"EDIT", g.dir.c_str(), ES_AUTOHSCROLL | ES_READONLY, kIdDir, 20, 172, 330, 26, WS_EX_CLIENTEDGE);
    Add(L"BUTTON", T(S::SetBrowse), BS_PUSHBUTTON | WS_TABSTOP, kIdBrowse, 358, 171, 82, 28);
    Add(L"STATIC", T(S::SetFormat), SS_LEFT | SS_CENTERIMAGE, -1, 20, 214, 130, 28);
    g.cbFmt = Add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, kIdFormat, 160, 214, 120, 200);
    g.chkAuto = Add(L"BUTTON", T(S::SetAutostart), BS_AUTOCHECKBOX | WS_TABSTOP, kIdAutostart, 20, 254, 330, 24);
    Add(L"BUTTON", T(S::SetOk), BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK, 262, 296, 84, 30);
    Add(L"BUTTON", T(S::SetCancel), BS_PUSHBUTTON | WS_TABSTOP, IDCANCEL, 356, 296, 84, 30);

    SetWindowSubclass(g.hkCap, HotkeyBoxProc, kIdHkCapture, 0);
    SetWindowSubclass(g.hkEd, HotkeyBoxProc, kIdHkEditor, 0);
    SendMessageW(g.cbFmt, CB_ADDSTRING, 0, (LPARAM)L"PNG");
    SendMessageW(g.cbFmt, CB_ADDSTRING, 0, (LPARAM)L"JPG");
    SendMessageW(g.cbFmt, CB_SETCURSEL, (WPARAM)(c.format == 1 ? 1 : 0), 0);
    for (Lang l : { Lang::Zh, Lang::En }) SendMessageW(g.cbLang, CB_ADDSTRING, 0, (LPARAM)i18n::LangName(l));   // index == Lang
    SendMessageW(g.cbLang, CB_SETCURSEL, (WPARAM)i18n::Current(), 0);
    SendMessageW(g.chkSave, BM_SETCHECK, c.autoSave ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g.chkAuto, BM_SETCHECK, AutostartEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);
    RefreshHotkeyText();
    ApplyLayout(GetDpiForWindow(g.hwnd));
    ShowWindow(g.hwnd, SW_SHOW);
    SetForegroundWindow(g.hwnd);
}
