#pragma once
#include "common.h"

struct Hotkey {
    UINT mods = 0;   // MOD_CONTROL | MOD_SHIFT | MOD_ALT | MOD_WIN
    UINT vk = 0;
};

struct Config {
    Hotkey hkCapture{ 0, VK_SNAPSHOT };
    Hotkey hkEditor{ MOD_SHIFT, VK_SNAPSHOT };
    int mode = 0;            // SnipMode
    int delaySec = 0;
    bool autoSave = true;
    std::wstring saveDir;    // empty = Pictures\Screenshots
    int backend = 0;         // 0 auto, 1 GDI, 2 DXGI
    int format = 0;          // saved files: 0 PNG, 1 JPG
    bool magnifier = false;  // loupe + colour readout next to the cursor while choosing a region
    bool prtScPrompted = false;
    int lang = -1;           // interface language the user chose (Lang); -1 = not chosen yet, ask on the next normal start

    void Load();
    void Save() const;
    std::wstring path;
};
