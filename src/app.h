#pragma once
#include "common.h"
#include "config.h"
#include "i18n.h"
#include "editor/editor.h"
#include "capture/capture.h"
#include "gfx/gfx.h"
#include "list/shot_list.h"
#include "output/output.h"
#include "overlay/overlay.h"

class App {
public:
    bool Init(HINSTANCE inst, bool interactive);
    int Run();
    // Payload is "<command>" or "<event name>\n<command>"; the event is signalled once the command has run.
    void QueueCommand(const std::wstring& payload);
    void StartCapture(double t0, int mode = -1);
    void StartDelayed(int sec, int mode = -1);   // countdown badge, then an ordinary capture
    void CancelDelay();
    int RegisterHotkeys();     // bit 0: capture hotkey registered, bit 1: editor hotkey
    void UnregisterHotkeys();
    void OnCaptured(std::shared_ptr<Image> img, bool saveAs);
    void AutoSave(std::shared_ptr<Image> img);   // into the save folder, if auto-save is on
    void SetLanguage(Lang l, bool save);   // switches the interface now; `save` stores it as the user's choice

    HINSTANCE inst = nullptr;
    HWND hwnd = nullptr;
    Config cfg;
    Capturer cap;
    Overlay overlay;
    Editor editor;
    ShotList list;
    ClipboardOut clip;
    Timing timing;
    HICON icon() const { return icon_; }          // small (tray, title bars)
    HICON bigIcon() const { return iconBig_; }    // Alt+Tab, taskbar

private:
    static LRESULT CALLBACK WndProcS(HWND, UINT, WPARAM, LPARAM);
    LRESULT WndProc(HWND, UINT, WPARAM, LPARAM);
    void AddTray();
    void RemoveTray();
    void ShowTrayMenu();
    void CheckPrtScConflict();
    int TryRegisterHotkeys();
    void RunCommand(const std::wstring& cmd);
    void Bench(const std::wstring& path, int n);

    std::vector<std::wstring> queue_;
    UINT wmTaskbarCreated_ = 0;
    HICON icon_ = nullptr, iconBig_ = nullptr;
    bool hkCaptureOk_ = false, hkEditorOk_ = false;
    std::wstring saveDirOverride_;
    HWND countdown_ = nullptr;
    int delayLeft_ = 0, delayMode_ = -1;
};

App& TheApp();
