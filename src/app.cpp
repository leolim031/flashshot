#include "common.h"
#include "app.h"
#include "settings.h"
#include "i18n.h"
#include <sstream>

namespace {
const wchar_t* kMainClass = L"FS_Main";
enum : UINT { WM_TRAY = WM_APP + 1, WM_RUNQUEUE = WM_APP + 2 };
enum : int { kHkCapture = 1, kHkEditor = 2 };
enum : UINT { kMenuCapture = 100, kMenuEditor = 101, kMenuSettings = 102, kMenuAutostart = 103, kMenuList = 104, kMenuDelay = 110 /* + seconds */, kMenuExit = 199 };
enum : UINT_PTR { kDelayTimer = 1, kHotkeyRetryTimer = 2 };
const wchar_t* kCountClass = L"FS_Countdown";
int g_count = 0;

// Countdown badge for delayed captures: a small click-through square with the seconds left.
LRESULT CALLBACK CountProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(0x1F, 0x1F, 0x1F));
        FillRect(dc, &rc, bg);
        DeleteObject(bg);
        HFONT font = CreateFontW(-(rc.bottom * 56 / 100), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        HGDIOBJ old = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        const std::wstring t = std::to_wstring(g_count);
        DrawTextW(dc, t.c_str(), -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, old);
        DeleteObject(font);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

void PumpFor(int ms) {
    const double end = NowMs() + ms;
    MSG m;
    while (NowMs() < end) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        Sleep(1);
    }
}

std::wstring Stats(std::vector<double> v) {
    if (v.empty()) return L"n/a";
    std::sort(v.begin(), v.end());
    return Format(L"median %.2f  min %.2f  max %.2f", v[v.size() / 2], v.front(), v.back());
}
}

App& TheApp() {
    static App app;
    return app;
}

bool App::Init(HINSTANCE hinst, bool interactive) {
    inst = hinst;
    cfg.Load();
    // Interface language: the stored choice; on the first normal start ask once and remember. Test launches (with
    // arguments) never ask and never store, they follow the Windows display language.
    if (cfg.lang < 0 && interactive) {
        cfg.lang = (int)PickLanguage(inst);
        cfg.Save();
    }
    i18n::SetLang(cfg.lang >= 0 ? i18n::FromConfig(cfg.lang) : i18n::SystemDefault());
    if (!G().Init()) {
        MessageBoxW(nullptr, T(S::InitFailed), L"Flashshot", MB_ICONERROR);
        return false;
    }
    WNDCLASSEXW wc{ sizeof wc };
    wc.lpfnWndProc = WndProcS;
    wc.hInstance = inst;
    wc.lpszClassName = kMainClass;
    RegisterClassExW(&wc);
    hwnd = CreateWindowExW(0, kMainClass, L"Flashshot", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    if (!hwnd) return false;
    cap.Init();
    if (!overlay.Create(inst)) return false;
    overlay.Warmup({ GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                     GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                     GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN) });
    wmTaskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
    icon_ = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    iconBig_ = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    editor.Init(inst);
    list.Init(inst);
    AddTray();
    RegisterHotkeys();
    if (interactive) CheckPrtScConflict();
    return true;
}

int App::Run() {
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (HWND dlg = SettingsWindow(); dlg && IsDialogMessageW(dlg, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return (int)m.wParam;
}

void App::UnregisterHotkeys() {
    KillTimer(hwnd, kHotkeyRetryTimer);
    UnregisterHotKey(hwnd, kHkCapture);
    UnregisterHotKey(hwnd, kHkEditor);
    hkCaptureOk_ = hkEditorOk_ = false;
}

// Registers whatever is still missing. A key held by someone else (Windows keeps PrtSc for a moment after
// its own "PrtSc opens Snipping Tool" setting is switched off) is retried until it becomes free.
int App::TryRegisterHotkeys() {
    if (!hkCaptureOk_) hkCaptureOk_ = cfg.hkCapture.vk && RegisterHotKey(hwnd, kHkCapture, cfg.hkCapture.mods | MOD_NOREPEAT, cfg.hkCapture.vk);
    if (!hkEditorOk_) hkEditorOk_ = cfg.hkEditor.vk && RegisterHotKey(hwnd, kHkEditor, cfg.hkEditor.mods | MOD_NOREPEAT, cfg.hkEditor.vk);
    const bool missing = (cfg.hkCapture.vk && !hkCaptureOk_) || (cfg.hkEditor.vk && !hkEditorOk_);
    if (missing) SetTimer(hwnd, kHotkeyRetryTimer, 1500, nullptr);
    else KillTimer(hwnd, kHotkeyRetryTimer);
    return (hkCaptureOk_ ? 1 : 0) | (hkEditorOk_ ? 2 : 0);
}

int App::RegisterHotkeys() {
    UnregisterHotkeys();
    const int r = TryRegisterHotkeys();
    Log(L"hotkeys: capture=%d editor=%d", r & 1, (r >> 1) & 1);
    return r;
}

void App::SetLanguage(Lang l, bool save) {
    i18n::SetLang(l);
    if (save) {
        cfg.lang = (int)l;
        cfg.Save();
    }
    overlay.Retitle();
    editor.Retitle();
    list.Retitle();
}

void App::CheckPrtScConflict() {
    if (cfg.hkCapture.vk != VK_SNAPSHOT || cfg.prtScPrompted) return;
    const wchar_t* key = L"Control Panel\\Keyboard";
    const wchar_t* name = L"PrintScreenKeyForSnippingEnabled";
    DWORD v = 0, sz = sizeof v;
    const bool systemOwns = RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD, nullptr, &v, &sz) == ERROR_SUCCESS && v != 0;
    if (!systemOwns && hkCaptureOk_) return;
    cfg.prtScPrompted = true;
    cfg.Save();
    int r = MessageBoxW(nullptr, T(S::PrtScPrompt), L"Flashshot", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND);
    if (r != IDYES) return;
    DWORD zero = 0;
    if (RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_DWORD, &zero, sizeof zero) == ERROR_SUCCESS) {
        RegisterHotkeys();
        MessageBoxW(nullptr, T(S::PrtScDone), L"Flashshot", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
    }
}

// ---------------------------------------------------------------- tray

void App::AddTray() {
    NOTIFYICONDATAW n{ sizeof n };
    n.hWnd = hwnd;
    n.uID = 1;
    n.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    n.uCallbackMessage = WM_TRAY;
    n.hIcon = icon_;
    wcscpy_s(n.szTip, L"Flashshot");
    Shell_NotifyIconW(NIM_ADD, &n);
    n.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &n);
}

void App::RemoveTray() {
    NOTIFYICONDATAW n{ sizeof n };
    n.hWnd = hwnd;
    n.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &n);
}

void App::ShowTrayMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kMenuCapture, (std::wstring(T(S::MenuCapture)) + L"\t" + HotkeyName(cfg.hkCapture)).c_str());
    HMENU delay = CreatePopupMenu();
    for (int sec : { 3, 5, 10 }) AppendMenuW(delay, MF_STRING, kMenuDelay + sec, Format(T(S::MenuDelaySec), sec).c_str());
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)delay, T(S::MenuDelay));
    AppendMenuW(menu, MF_STRING, kMenuEditor, (std::wstring(T(S::MenuEditor)) + L"\t" + HotkeyName(cfg.hkEditor)).c_str());
    AppendMenuW(menu, MF_STRING, kMenuList, (list.Count() ? Format(L"%s (%d)", T(S::List), (int)list.Count()) : std::wstring(T(S::List))).c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuSettings, T(S::MenuSettings));
    AppendMenuW(menu, MF_STRING | (AutostartEnabled() ? MF_CHECKED : 0), kMenuAutostart, T(S::MenuAutostart));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, T(S::MenuExit));
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(hwnd);
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, p.x, p.y, 0, hwnd, nullptr);
    DestroyMenu(menu);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    if (cmd == kMenuCapture) {
        PumpFor(180);   // let the menu fade out so it is not in the shot
        StartCapture(NowMs());
    } else if (cmd > kMenuDelay && cmd <= kMenuDelay + 60) {
        StartDelayed((int)(cmd - kMenuDelay));
    } else if (cmd == kMenuEditor) {
        editor.ShowWithClipboard();
    } else if (cmd == kMenuList) {
        list.Show();
    } else if (cmd == kMenuSettings) {
        ShowSettings(inst);
    } else if (cmd == kMenuAutostart) {
        SetAutostart(!AutostartEnabled());
    } else if (cmd == kMenuExit) {
        DestroyWindow(hwnd);
    }
}

// ---------------------------------------------------------------- capture flow

void App::StartDelayed(int sec, int mode) {
    CancelDelay();
    if (overlay.Active()) overlay.Cancel();
    if (sec <= 0) {
        StartCapture(NowMs(), mode);
        return;
    }
    delayLeft_ = g_count = sec;
    delayMode_ = mode;
    if (!countdown_) {
        WNDCLASSEXW wc{ sizeof wc };
        wc.lpfnWndProc = CountProc;
        wc.hInstance = inst;
        wc.lpszClassName = kCountClass;
        RegisterClassExW(&wc);
        countdown_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, kCountClass, L"",
                                     WS_POPUP, 0, 0, 16, 16, nullptr, nullptr, inst, nullptr);
        if (countdown_) SetLayeredWindowAttributes(countdown_, 0, 235, LWA_ALPHA);
    }
    if (countdown_) {
        POINT cp{};
        GetCursorPos(&cp);
        HMONITOR mon = MonitorFromPoint(cp, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{ sizeof mi };
        GetMonitorInfoW(mon, &mi);
        UINT dx = 96, dy = 96;
        GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy);
        const int sz = MulDiv(88, (int)dx, 96);
        SetWindowRgn(countdown_, CreateRoundRectRgn(0, 0, sz + 1, sz + 1, sz / 4, sz / 4), FALSE);
        SetWindowPos(countdown_, HWND_TOPMOST, (mi.rcMonitor.left + mi.rcMonitor.right - sz) / 2, mi.rcMonitor.top + MulDiv(48, (int)dx, 96), sz, sz,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
        InvalidateRect(countdown_, nullptr, FALSE);
    }
    SetTimer(hwnd, kDelayTimer, 1000, nullptr);
}

void App::CancelDelay() {
    if (delayLeft_ <= 0) return;
    delayLeft_ = 0;
    KillTimer(hwnd, kDelayTimer);
    if (countdown_) ShowWindow(countdown_, SW_HIDE);
}

void App::StartCapture(double t0, int mode) {
    CancelDelay();   // a hotkey during the countdown captures right away
    if (overlay.Active()) return;
    timing = {};
    const RectI screen{ GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                        GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                        GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN) };
    overlay.Prepare(screen, (SnipMode)(mode >= 0 ? mode : cfg.mode), t0, &timing);
    const double tc = NowMs();
    Frame f;
    Backend used = Backend::Gdi;
    if (!cap.Capture((Backend)cfg.backend, f, &used)) {
        Log(L"capture failed");
        overlay.Cancel();
        return;
    }
    timing.capture = NowMs() - tc;
    timing.backend = (int)used;
    overlay.SetFrame(f, t0, &timing);
    Log(L"capture %s %dx%d: visible %.2f (prepare %.2f show %.2f)  grab %.2f upload %.2f redraw %.2f  frozen %.2f  (+activate %.2f)",
        used == Backend::Dxgi ? L"dxgi" : L"gdi", f.w, f.h, timing.visible, timing.prepare, timing.show, timing.capture, timing.upload,
        timing.redraw, timing.frozen, timing.activate);
}

void App::OnCaptured(std::shared_ptr<Image> img, bool saveAs) {
    clip.Set(hwnd, img);
    if (saveAs) {
        std::wstring path;
        if (ShowSaveDialog(nullptr, path, cfg.format == 1)) SaveImageAsync(img, path);
    } else {
        AutoSave(img);
    }
}

void App::AutoSave(std::shared_ptr<Image> img) {
    if (!cfg.autoSave || !img) return;
    std::wstring dir = ScreenshotDir(saveDirOverride_.empty() ? cfg.saveDir : saveDirOverride_);
    if (!dir.empty()) SaveImageAsync(img, dir + L"\\" + TimestampName(cfg.format == 1 ? L"jpg" : L"png"));
}

// ---------------------------------------------------------------- commands (second instance / tests)

void App::QueueCommand(const std::wstring& payload) {
    queue_.push_back(payload);
    PostMessageW(hwnd, WM_RUNQUEUE, 0, 0);
}

void App::Bench(const std::wstring& path, int n) {
    std::wstring out;
    Frame f;
    out += Format(L"virtual desktop %dx%d, %d runs\r\n", GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN), n);
    for (Backend b : { Backend::Gdi, Backend::Dxgi }) {
        std::vector<double> ts;
        int fallback = 0;
        for (int i = 0; i < n; ++i) {
            Backend used;
            double t = NowMs();
            cap.Capture(b, f, &used);
            ts.push_back(NowMs() - t);
            if (used != b) ++fallback;
            PumpFor(20);
        }
        out += Format(L"grab only  %-4s  %s  (fell back %d)\r\n", b == Backend::Gdi ? L"gdi" : L"dxgi", Stats(ts).c_str(), fallback);
    }
    const int saved = cfg.backend;
    for (Backend b : { Backend::Gdi, Backend::Dxgi }) {
        cfg.backend = (int)b;
        std::vector<double> vis, prep, sh, grab, up, rd, frz, act;
        for (int i = 0; i < n; ++i) {
            StartCapture(NowMs(), (int)SnipMode::Rect);
            vis.push_back(timing.visible);
            prep.push_back(timing.prepare);
            sh.push_back(timing.show);
            grab.push_back(timing.capture);
            up.push_back(timing.upload);
            rd.push_back(timing.redraw);
            frz.push_back(timing.frozen);
            act.push_back(timing.activate);
            PumpFor(60);
            overlay.Cancel();
            PumpFor(60);
        }
        out += Format(L"\r\nbackend %s\r\n", b == Backend::Gdi ? L"gdi" : L"dxgi");
        out += L"  VISIBLE (hotkey -> overlay on screen)  " + Stats(vis) + L"\r\n    prepare  " + Stats(prep) + L"\r\n    show     " + Stats(sh) +
               L"\r\n  FROZEN  (hotkey -> frozen frame)       " + Stats(frz) + L"\r\n    grab     " + Stats(grab) + L"\r\n    upload   " + Stats(up) +
               L"\r\n    redraw   " + Stats(rd) + L"\r\n  (activate, afterwards)  " + Stats(act) + L"\r\n";
    }
    cfg.backend = saved;
    std::string u = ToUtf8(out);
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD wr;
        WriteFile(h, u.data(), (DWORD)u.size(), &wr, nullptr);
        CloseHandle(h);
    }
}

void App::RunCommand(const std::wstring& cmd) {
    std::wistringstream ss(cmd);
    std::wstring op;
    ss >> op;
    auto rest = [&] {
        std::wstring r;
        std::getline(ss, r);
        size_t a = r.find_first_not_of(L" \t");
        return a == std::wstring::npos ? std::wstring() : r.substr(a);
    };
    if (op == L"capture") {
        std::wstring m;
        ss >> m;
        int mode = m == L"rect" ? 0 : m == L"window" ? 1 : m == L"full" ? 2 : m == L"free" ? 3 : -1;
        StartCapture(NowMs(), mode);
    } else if (op == L"mouse") {
        std::wstring what;
        int x = 0, y = 0;
        ss >> what >> x >> y;
        if (overlay.Active()) {
            if (what == L"down") overlay.MouseDown(x, y);
            else if (what == L"move") overlay.MouseMove(x, y);
            else if (what == L"up") overlay.MouseUp(x, y);
            else if (what == L"dbl") overlay.DoubleClick(x, y);
            else if (what == L"right") overlay.RightClick(x, y);
        } else if (editor.Visible()) {
            if (what == L"down") editor.MouseDown(x, y);
            else if (what == L"move") editor.MouseMove(x, y);
            else if (what == L"up") editor.MouseUp(x, y);
        }
    } else if (op == L"key") {
        std::wstring spec;
        ss >> spec;
        bool ctrl = false, shift = false;
        for (;;) {
            if (spec.rfind(L"ctrl+", 0) == 0) { ctrl = true; spec = spec.substr(5); }
            else if (spec.rfind(L"shift+", 0) == 0) { shift = true; spec = spec.substr(6); }
            else break;
        }
        UINT vk = 0;
        if (spec == L"esc") vk = VK_ESCAPE;
        else if (spec == L"enter") vk = VK_RETURN;
        else if (spec == L"left") vk = VK_LEFT;
        else if (spec == L"right") vk = VK_RIGHT;
        else if (spec == L"up") vk = VK_UP;
        else if (spec == L"down") vk = VK_DOWN;
        else if (spec == L"del") vk = VK_DELETE;
        else if (spec == L"back") vk = VK_BACK;
        else if (spec == L"shift") vk = VK_SHIFT;
        else if (spec.size() == 1) vk = (UINT)towupper(spec[0]);
        if (!vk) return;
        if (overlay.Active()) overlay.KeyDown(vk, ctrl, shift);
        else if (editor.Visible()) editor.KeyDown(vk, ctrl, shift);
    } else if (op == L"bar") {
        int id = 0;
        ss >> id;
        if (overlay.Active()) overlay.BarClick(id);
        else if (editor.Visible()) editor.BarClick(id);
    } else if (op == L"type") {   // "\n" in the argument stands for Enter
        std::wstring text = rest();
        size_t pos;
        while ((pos = text.find(L"\\n")) != std::wstring::npos) text.replace(pos, 2, L"\r");
        for (wchar_t ch : text) {
            if (overlay.Active()) overlay.Char(ch);
            else if (editor.Visible()) editor.Char(ch);
        }
    } else if (op == L"wheel") {   // wheel <x> <y> <notches> [fine]
        int x = 0, y = 0, fine = 0;
        float n = 0;
        ss >> x >> y >> n >> fine;
        if (overlay.Active()) overlay.Wheel(x, y, n, fine != 0);
        else if (editor.Visible()) editor.Wheel(x, y, n, fine != 0);
    } else if (op == L"delay") {   // delay <seconds> [rect|window|full|free]
        int sec = 0;
        std::wstring m;
        ss >> sec >> m;
        StartDelayed(sec, m == L"rect" ? 0 : m == L"window" ? 1 : m == L"full" ? 2 : m == L"free" ? 3 : -1);
    } else if (op == L"settings") {
        ShowSettings(inst);
    } else if (op == L"editor") {   // editor [replace]: "replace" behaves like the editor hotkey
        editor.ShowWithClipboard(rest() == L"replace");
    } else if (op == L"open") {
        editor.OpenFile(rest());
        editor.Show();
    } else if (op == L"paste") {
        editor.PasteFromClipboard();
    } else if (op == L"copy") {
        editor.CopyToClipboard();
    } else if (op == L"saveto") {
        editor.SaveTo(rest());
    } else if (op == L"close") {
        if (editor.hwnd()) SendMessageW(editor.hwnd(), WM_CLOSE, 0, 0);
    } else if (op == L"list") {   // list dir|show|move|click|copy|clear|remove|dump
        std::wstring what;
        ss >> what;
        if (what == L"dir") list.UseFolder(rest());
        else if (what == L"show") list.Show();
        else if (what == L"copy") list.CopyAll();
        else if (what == L"clear") list.Clear();
        else if (what == L"dump") list.Dump(rest());
        else if (what == L"remove") {
            size_t i = 0;
            if (ss >> i) list.Remove(i);
        } else if (what == L"move" || what == L"click") {
            int x = 0, y = 0;
            ss >> x >> y;
            list.MouseMove(x, y);
            if (what == L"click") {
                list.MouseDown(x, y);
                list.MouseUp(x, y);
            }
        }
    } else if (op == L"dump") {
        if (overlay.Active()) overlay.Dump(rest());
        else editor.Dump(rest());
    } else if (op == L"sticky") {
        int v = 0;
        ss >> v;
        overlay.SetSticky(v != 0);
        editor.testMode = v != 0;
    } else if (op == L"savedir") {
        saveDirOverride_ = rest();
    } else if (op == L"lang") {   // not persisted
        std::wstring v;
        ss >> v;
        SetLanguage(v == L"en" ? Lang::En : Lang::Zh, false);
    } else if (op == L"langpick") {   // shows the first-start dialog; the answer applies to this session only
        SetLanguage(PickLanguage(inst), false);
    } else if (op == L"backend") {   // not persisted
        std::wstring b;
        ss >> b;
        cfg.backend = b == L"gdi" ? 1 : b == L"dxgi" ? 2 : 0;
    } else if (op == L"cmpbackends") {
        // Grabs with GDI then DXGI and reports how many pixels differ (ignoring the unused alpha byte).
        Frame f;
        Backend used = Backend::Gdi;
        cap.debugLog = true;
        cap.Capture(Backend::Gdi, f, &used);
        std::vector<uint8_t> a(f.bits, f.bits + (size_t)f.stride * f.h);
        cap.Capture(Backend::Dxgi, f, &used);
        cap.debugLog = false;
        size_t diff = 0, black = 0;
        const size_t n = (size_t)f.w * f.h;
        for (size_t i = 0; i < n; ++i) {
            const uint8_t* p = a.data() + i * 4;
            const uint8_t* q = f.bits + i * 4;
            if (p[0] != q[0] || p[1] != q[1] || p[2] != q[2]) ++diff;
            if (!q[0] && !q[1] && !q[2]) ++black;
        }
        std::string u = ToUtf8(Format(L"dxgi used=%d  pixels=%zu  differ=%zu  dxgi_black=%zu\r\n", used == Backend::Dxgi ? 1 : 0, n, diff, black));
        HANDLE fh = CreateFileW(rest().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (fh != INVALID_HANDLE_VALUE) {
            DWORD wr;
            WriteFile(fh, u.data(), (DWORD)u.size(), &wr, nullptr);
            CloseHandle(fh);
        }
    } else if (op == L"bench") {
        int n = 20;
        ss >> n;
        Bench(rest(), std::clamp(n, 1, 200));
    } else if (op == L"quit") {
        DestroyWindow(hwnd);
    }
}

// ---------------------------------------------------------------- window procedure

LRESULT CALLBACK App::WndProcS(HWND h, UINT m, WPARAM w, LPARAM l) { return TheApp().WndProc(h, m, w, l); }

LRESULT App::WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_HOTKEY:
        if (w == kHkCapture) StartCapture(NowMs());
        else if (w == kHkEditor && !overlay.Active()) editor.ShowWithClipboard(true);
        return 0;
    case WM_TIMER:
        if (w == kHotkeyRetryTimer) {
            const int before = (hkCaptureOk_ ? 1 : 0) | (hkEditorOk_ ? 2 : 0);
            const int now = TryRegisterHotkeys();
            if (now != before) Log(L"hotkeys (retry): capture=%d editor=%d", now & 1, (now >> 1) & 1);
            return 0;
        }
        if (w == kDelayTimer) {
            if (delayLeft_ > 1) {
                g_count = --delayLeft_;
                if (countdown_) InvalidateRect(countdown_, nullptr, FALSE);
            } else {
                const int mode = delayMode_;
                CancelDelay();
                DwmFlush();   // let the compositor drop the badge before the grab
                DwmFlush();
                StartCapture(NowMs(), mode);
            }
        }
        return 0;
    case WM_TRAY:
        switch (LOWORD(l)) {
        case WM_CONTEXTMENU:
        case NIN_KEYSELECT:
            ShowTrayMenu();
            break;
        case NIN_SELECT:   // left click
            editor.ShowWithClipboard();
            break;
        }
        return 0;
    case WM_COPYDATA: {
        auto* cd = (COPYDATASTRUCT*)l;
        if (cd && cd->lpData && cd->cbData >= sizeof(wchar_t))
            QueueCommand(std::wstring((const wchar_t*)cd->lpData, cd->cbData / sizeof(wchar_t)));
        return TRUE;
    }
    case WM_RUNQUEUE:
        while (!queue_.empty()) {
            std::wstring payload = std::move(queue_.front());
            queue_.erase(queue_.begin());
            std::wstring ev;
            size_t nl = payload.find(L'\n');
            if (nl != std::wstring::npos) {
                ev = payload.substr(0, nl);
                payload = payload.substr(nl + 1);
            }
            RunCommand(payload);
            if (!ev.empty()) {
                if (HANDLE e = OpenEventW(EVENT_MODIFY_STATE, FALSE, ev.c_str())) {
                    SetEvent(e);
                    CloseHandle(e);
                }
            }
            if (!IsWindow(h)) break;
        }
        return 0;
    case WM_RENDERFORMAT:
        clip.OnRenderFormat((UINT)w);
        return 0;
    case WM_RENDERALLFORMATS:
        clip.OnRenderAll(h);
        return 0;
    case WM_DESTROYCLIPBOARD:
        clip.OnDestroy();
        return 0;
    case WM_LIST_THUMB:
        list.OnThumb(l);
        return 0;
    case WM_DISPLAYCHANGE:
        cap.InvalidateOutputs();
        return 0;
    case WM_DESTROY:
        overlay.Cancel();
        CancelDelay();
        list.WaitForSaves();
        if (HWND dlg = SettingsWindow()) DestroyWindow(dlg);
        if (countdown_) DestroyWindow(countdown_);
        RemoveTray();
        if (icon_) DestroyIcon(icon_);
        if (iconBig_) DestroyIcon(iconBig_);
        PostQuitMessage(0);
        return 0;
    }
    if (m == wmTaskbarCreated_ && wmTaskbarCreated_) {
        AddTray();
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
