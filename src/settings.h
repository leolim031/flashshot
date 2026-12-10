#pragma once
#include "common.h"
#include "config.h"
#include "i18n.h"

void ShowSettings(HINSTANCE inst);   // opens the settings window, or brings the open one forward
HWND SettingsWindow();               // nullptr when closed; the message loop routes dialog keys to it
// First start: asks for the interface language (bilingual dialog). Closing it picks the Windows display language.
Lang PickLanguage(HINSTANCE inst);
std::wstring HotkeyName(const Hotkey& hk);
bool HotkeyAllowed(const Hotkey& hk);   // bare letters / digits / Enter... make no sense as global hotkeys

// "Run at sign-in": HKCU\Software\Microsoft\Windows\CurrentVersion\Run.
bool AutostartEnabled();
bool SetAutostart(bool on);
