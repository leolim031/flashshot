#include "common.h"
#include "app.h"

// Usage:
//   screenshot_ultra.exe                 start the tray app (or do nothing if already running)
//   screenshot_ultra.exe --capture [rect|window|full|free]
//   screenshot_ultra.exe --quit
//   screenshot_ultra.exe --cmd "<command>"   test / automation command, see App::RunCommand
//   screenshot_ultra.exe --log <file>        append diagnostics to a file (new instance only)

static bool Forward(const std::wstring& cmd) {
    HWND h = nullptr;
    for (int i = 0; i < 60 && !(h = FindWindowW(L"SU_Main", nullptr)); ++i) Sleep(50);
    if (!h) return false;
    std::wstring ev = Format(L"Local\\SU_Cmd_%u_%u", GetCurrentProcessId(), GetTickCount());
    HANDLE e = CreateEventW(nullptr, TRUE, FALSE, ev.c_str());
    std::wstring payload = ev + L"\n" + cmd;
    COPYDATASTRUCT cd{ 1, (DWORD)(payload.size() * sizeof(wchar_t)), (void*)payload.data() };
    SendMessageW(h, WM_COPYDATA, 0, (LPARAM)&cd);
    if (e) {
        WaitForSingleObject(e, 60000);
        CloseHandle(e);
    }
    return true;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring cmd, logPath;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--capture") {
            cmd = L"capture";
            if (i + 1 < argc && argv[i + 1][0] != L'-') cmd += std::wstring(L" ") + argv[++i];
        } else if (a == L"--quit") {
            cmd = L"quit";
        } else if (a == L"--cmd" && i + 1 < argc) {
            cmd = argv[++i];
        } else if (a == L"--log" && i + 1 < argc) {
            logPath = argv[++i];
        }
    }
    const bool interactive = argc <= 1;
    LocalFree(argv);

    HANDLE mtx = CreateMutexW(nullptr, TRUE, L"Local\\ScreenshotUltra.Instance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!cmd.empty()) Forward(cmd);
        if (mtx) CloseHandle(mtx);
        return 0;
    }
    if (cmd == L"quit") return 0;

    if (!logPath.empty()) SetLogFile(logPath);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) return 1;
    int rc = 1;
    if (TheApp().Init(inst, interactive)) {
        if (!cmd.empty()) TheApp().QueueCommand(cmd);
        rc = TheApp().Run();
    }
    CoUninitialize();
    if (mtx) {
        ReleaseMutex(mtx);
        CloseHandle(mtx);
    }
    return rc;
}
