#include "common.h"
#include "config.h"

static const wchar_t* kSec = L"general";

static std::wstring ConfigPath() {
    PWSTR p = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &p))) dir = p;
    CoTaskMemFree(p);
    const std::wstring old = dir + L"\\ScreenshotUltra\\config.ini";   // the name this program had before
    dir += L"\\Flashshot";
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring file = dir + L"\\config.ini";
    CopyFileW(old.c_str(), file.c_str(), TRUE);   // carries settings over once; fails harmlessly when either side says no
    return file;
}

void Config::Load() {
    path = ConfigPath();
    const wchar_t* f = path.c_str();
    auto geti = [&](const wchar_t* k, int d) { return (int)GetPrivateProfileIntW(kSec, k, d, f); };
    hkCapture.mods = (UINT)geti(L"hkCaptureMods", (int)hkCapture.mods);
    hkCapture.vk = (UINT)geti(L"hkCaptureVk", (int)hkCapture.vk);
    hkEditor.mods = (UINT)geti(L"hkEditorMods", (int)hkEditor.mods);
    hkEditor.vk = (UINT)geti(L"hkEditorVk", (int)hkEditor.vk);
    mode = std::clamp(geti(L"mode", mode), 0, 3);
    delaySec = std::clamp(geti(L"delaySec", delaySec), 0, 10);
    autoSave = geti(L"autoSave", autoSave ? 1 : 0) != 0;
    backend = std::clamp(geti(L"backend", backend), 0, 2);
    format = std::clamp(geti(L"format", format), 0, 1);
    magnifier = geti(L"magnifier", 0) != 0;
    prtScPrompted = geti(L"prtScPrompted", 0) != 0;
    lang = geti(L"lang", -1);
    if (lang != 0 && lang != 1) lang = -1;
    wchar_t buf[1024];
    GetPrivateProfileStringW(kSec, L"saveDir", L"", buf, 1024, f);
    saveDir = buf;
}

void Config::Save() const {
    if (path.empty()) return;
    const wchar_t* f = path.c_str();
    if (GetFileAttributesW(f) == INVALID_FILE_ATTRIBUTES) {
        // UTF-16 BOM so the profile API stores Unicode paths correctly.
        HANDLE h = CreateFileW(f, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            const wchar_t bom = 0xFEFF;
            DWORD wr;
            WriteFile(h, &bom, sizeof bom, &wr, nullptr);
            CloseHandle(h);
        }
    }
    auto seti = [&](const wchar_t* k, int v) { WritePrivateProfileStringW(kSec, k, std::to_wstring(v).c_str(), f); };
    seti(L"hkCaptureMods", (int)hkCapture.mods);
    seti(L"hkCaptureVk", (int)hkCapture.vk);
    seti(L"hkEditorMods", (int)hkEditor.mods);
    seti(L"hkEditorVk", (int)hkEditor.vk);
    seti(L"mode", mode);
    seti(L"delaySec", delaySec);
    seti(L"autoSave", autoSave ? 1 : 0);
    seti(L"backend", backend);
    seti(L"format", format);
    seti(L"magnifier", magnifier ? 1 : 0);
    seti(L"prtScPrompted", prtScPrompted ? 1 : 0);
    if (lang >= 0) seti(L"lang", lang);   // never written until the user has picked one
    WritePrivateProfileStringW(kSec, L"saveDir", saveDir.c_str(), f);
}
