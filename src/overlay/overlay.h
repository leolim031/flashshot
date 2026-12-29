#pragma once
#include "common.h"
#include "canvas/canvas.h"
#include "capture/capture.h"
#include "gfx/gfx.h"
#include "ocr/ocr.h"
#include "overlay/select.h"
#include "ui/ui.h"

// Milliseconds. `visible` and `frozen` are measured from the hotkey.
struct Timing {
    double prepare = 0;    // enumerate windows, lay out, draw the dimmed overlay
    double show = 0;       // make the window visible
    double visible = 0;    // hotkey -> overlay on screen (the perceived latency)
    double capture = 0;    // grab the desktop
    double upload = 0;     // copy the frame to the GPU
    double redraw = 0;     // draw + present with the frozen frame
    double frozen = 0;     // hotkey -> frozen frame on screen
    double activate = 0;   // take keyboard focus (after everything is visible)
    int backend = 0;
};

// Full-desktop frozen-frame window: region selection and in-place annotation.
class Overlay {
public:
    bool Create(HINSTANCE inst);
    void Warmup(const RectI& screen);   // startup: pre-pay first-use costs so the first capture is as fast as the rest
    // Two-step start. Prepare shows the dimmed overlay at once (excluded from capture so it is not in the
    // shot); the caller then grabs the desktop and hands the frame to SetFrame.
    void Prepare(const RectI& screen, SnipMode mode, double t0, Timing* tm);
    void SetFrame(const Frame& f, double t0, Timing* tm);
    void Cancel();
    bool Active() const { return active_; }
    HWND hwnd() const { return hwnd_; }

    // Input entry points, also driven by the IPC test commands. Coordinates are frame pixels.
    void MouseDown(int x, int y);
    void MouseMove(int x, int y);
    void MouseUp(int x, int y);
    void DoubleClick(int x, int y);
    void RightClick(int x, int y);
    void KeyDown(UINT vk, bool ctrl, bool shift);
    void Char(wchar_t ch);
    void Wheel(int x, int y, float notches, bool fine);
    void BarClick(int id) { OnBarClick(id); }
    bool Dump(const std::wstring& path);   // renders the current view to a PNG
    void SetSticky(bool on) { sticky_ = on; }   // tests: stay open when focus is lost
    void Retitle();                 // after a language change

private:
    enum class St { Choosing, Dragging, Selected, Adjusting };
    enum class Done { Copy, SaveAs, List };
    static LRESULT CALLBACK WndProcS(HWND, UINT, WPARAM, LPARAM);
    LRESULT WndProc(UINT, WPARAM, LPARAM);
    void Paint(bool vsync = true);   // vsync off for the first frames: lowest latency
    void DrawScene(ID2D1DeviceContext* dc);
    void Invalidate() { InvalidateRect(hwnd_, nullptr, FALSE); }
    void EnsureDevice();
    void UploadFrame();
    void SetMode(SnipMode m);
    void EnterSelected(bool fresh);   // fresh: a new region was just chosen (starts with the rectangle tool)
    void BackToChoosing();
    void LayoutBars();
    void RefreshBars();           // sync toolbar state with the canvas, then lay out
    void UpdateHover(int x, int y);
    RectI MonitorAt(int x, int y) const;
    RectI MonitorNear(float x, float y) const;   // containing the point, else the closest one
    float ScaleAt(int x, int y) const;
    void BuildFreeGeometry();
    bool Compose(Image& out, bool finalize = true);   // finalize: end text input and drop the shape selection first
    void Finish(Done d);
    void Leave();                 // Esc / close / focus lost: the auto-copied picture is final, save it if auto-save is on
    void SelChanged() { ++selGen_; ArmCopy(); }
    void ArmCopy();
    void CopyNow();               // selection + annotations to the clipboard, if they changed since the last copy
    void OnBarClick(int id);
    void UpdateCursor(int x, int y);
    void ArmTipTimer();
    void DragBar(int x, int y);
    bool MagnifierOn() const;     // loupe + colour readout next to the cursor while choosing a region
    void DrawMagnifier(UiRes& r);
    uint32_t PixelAt(int x, int y) const;
    std::wstring ColorText(uint32_t rgb) const;
    void CopyColor();
    void ShowDelayMenu();
    void StartOcr();
    void CopyText(const std::wstring& text);   // to the clipboard, then close

    HWND hwnd_ = nullptr;
    WindowTarget target_;
    com_ptr<ID2D1Bitmap1> frameBmp_;
    Frame frame_{};
    bool active_ = false;
    bool hasFrame_ = false;       // false between Prepare and SetFrame: the live desktop shows through
    bool shown_ = false;

    SnipMode mode_ = SnipMode::Rect;
    St st_ = St::Choosing;
    RectI sel_{};                 // frame coordinates
    RectI hover_{};               // window-mode highlight
    RectI selStart_{};
    POINT anchor_{};
    POINT cursor_{};
    Grip grip_ = Grip::None;
    bool freeSel_ = false;        // current selection came from the free-form lasso
    std::vector<POINT> free_;
    com_ptr<ID2D1PathGeometry> freeGeo_;

    std::vector<WinInfo> wins_;   // rc in frame coordinates
    std::vector<RectI> mons_;     // frame coordinates
    float uiScale_ = 1.f;
    RectI barMon_{};              // monitor hosting the mode bar
    bool sticky_ = false;
    bool hexColor_ = true;        // colour readout format: #RRGGBB or RGB(r, g, b)
    Toolbar modeBar_, actionBar_, propsBar_, ocrBar_;
    OcrView ocr_;                 // "extract text" results, boxes in frame coordinates
    Canvas canvas_;               // annotations, in frame coordinates
    bool canvasCapture_ = false;  // mouse drag currently owned by the canvas
    Toolbar* barCapture_ = nullptr;
    // A press on a bar that travels a few pixels drags the bar instead of clicking. Once moved, a bar stays
    // where it was put: the mode bar until the overlay closes, the action bar (its sub bar follows it) until
    // a new selection is made.
    bool barMoving_ = false;
    POINT barPress_{};
    D2D1_POINT_2F barOrigin_{};   // top-left of the dragged bar when the press started
    bool modePinned_ = false, actionPinned_ = false;
    bool actionPinBelow_ = true;  // pinned action bar: sub bar below it (else above)
    D2D1_POINT_2F modePin_{}, actionPin_{};   // user-chosen top-left, frame coordinates
    // Auto-copy: once a region is chosen the clipboard follows the picture, so closing in any way keeps it.
    std::shared_ptr<Image> lastCopy_;
    int selGen_ = 0, copiedGen_ = -1;   // selGen_ counts selection changes
    DocState copiedDoc_;
};
