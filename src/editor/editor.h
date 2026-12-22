#pragma once
#include "common.h"
#include "canvas/canvas.h"
#include "gfx/gfx.h"
#include "ocr/ocr.h"
#include "ui/ui.h"

// Standalone annotation window: paste or open a picture, mark it up, copy or save the result.
class Editor {
public:
    void Init(HINSTANCE inst) { inst_ = inst; }
    void Retitle();   // after a language change
    void Show();                    // creates the window on first use
    // Opens with the clipboard image when the editor is empty; `replace` also discards an existing document for it.
    void ShowWithClipboard(bool replace = false);
    bool Visible() const { return hwnd_ && IsWindowVisible(hwnd_); }
    HWND hwnd() const { return hwnd_; }

    void NewDocument(std::shared_ptr<Image> img);
    void PasteImage(std::shared_ptr<Image> img);   // new document when empty, otherwise a movable layer
    bool PasteFromClipboard();
    bool OpenFile(const std::wstring& path);
    bool CopyToClipboard();
    bool SaveTo(const std::wstring& path);

    // Input entry points (client pixels), shared with the IPC test commands.
    void MouseDown(int x, int y);
    void MouseMove(int x, int y);
    void MouseUp(int x, int y);
    void KeyDown(UINT vk, bool ctrl, bool shift);
    void Char(wchar_t ch);
    void Wheel(int x, int y, float notches, bool fine) {
        if (canvas_.Wheel(ToDoc(x, y), notches, fine)) Invalidate();
    }
    void BarClick(int id);
    bool Dump(const std::wstring& path);
    bool testMode = false;          // ignore real mouse / keyboard input

private:
    static LRESULT CALLBACK WndProcS(HWND, UINT, WPARAM, LPARAM);
    LRESULT WndProc(UINT, WPARAM, LPARAM);
    bool EnsureWindow();
    void Paint();
    void DrawScene(ID2D1DeviceContext* dc);
    void Invalidate() {
        if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    }
    void Layout();                  // toolbars + view parameters pushed to the canvas
    void FitView();
    void ZoomAt(float factor, float cx, float cy);
    void OnCanvasChanged();
    void UpdateMosaicSource();
    bool HasDoc() const;
    D2D1_RECT_F CanvasRect() const { return canvas_.doc.cur.canvas; }
    D2D1_POINT_2F ToDoc(int x, int y) const;
    bool Compose(Image& out, bool finalize = true);   // finalize: end text input and drop the shape selection first
    void AutoCopy();                // the picture to the clipboard, if it changed since the last copy
    void Flash(const wchar_t* text);
    void UpdateCursor();
    void SizeWindowToImage(int w, int h);
    int MinWindowWidth() const;     // outer width that shows the widest bar in full, capped to the work area
    bool growing_ = false;          // Layout is widening the window for a wider bar
    void StartOcr();

    HINSTANCE inst_ = nullptr;
    HWND hwnd_ = nullptr;
    WindowTarget target_;
    Canvas canvas_;
    Toolbar mainBar_, propsBar_, ocrBar_;
    OcrView ocr_;
    Toolbar* barCapture_ = nullptr;
    float scale_ = 1.f;             // DPI scale
    float zoom_ = 1.f;
    D2D1_POINT_2F view_{};          // window position of document (0, 0)
    bool fit_ = true;               // view follows the window size until the user zooms or pans
    bool canvasCapture_ = false;
    bool panning_ = false, cropping_ = false, spaceDown_ = false;
    POINT panStart_{};
    D2D1_POINT_2F panView_{};
    D2D1_POINT_2F cropA_{}, cropB_{};
    POINT cursor_{};
    D2D1_RECT_F lastCanvas_{};
    // Auto-copy: every settled change puts the picture on the clipboard (debounced).
    DocState copiedDoc_;
    bool copiedValid_ = false;

    Image flat_;                    // flattened pictures: what mosaic / blur sample from
    std::vector<const Shape*> flatKey_;
    D2D1_RECT_F flatRect_{};
};
