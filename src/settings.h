#pragma once
#include "common.h"
#include "config.h"

void ShowSettings(HINSTANCE inst);   // opens the settings window, or brings the open one forward
HWND SettingsWindow();               // nullptr when closed; the message loop routes dialog keys to it
std::wstring HotkeyName(const Hotkey& hk);
bool HotkeyAllowed(const Hotkey& hk);   // bare letters / digits / Enter... make no sense as global hotkeys

// "Run at sign-in": HKCU\Software\Microsoft\Windows\CurrentVersion\Run.
bool AutostartEnabled();
bool SetAutostart(bool on);
