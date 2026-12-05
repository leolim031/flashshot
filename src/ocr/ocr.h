#pragma once
#include "common.h"
#include "canvas/shape.h"
#include "gfx/gfx.h"
#include "ui/ui.h"

struct OcrLine {
    std::wstring text;
    D2D1_RECT_F box{};   // document coordinates
    int row = 0;         // lines side by side (table cells) share a row
};

struct OcrOutput {
    std::wstring error;          // empty on success
    std::vector<OcrLine> lines;
    bool missingChinese = false; // a Chinese display language is in use but its recogniser is not installed
};

const UINT WM_OCR_DONE = WM_APP + 40;   // wParam: request serial, lParam: OcrOutput* (the receiver deletes it)

// "Extract text" state shared by the capture overlay and the editor. Recognition runs on a worker
// thread (Windows.Media.Ocr); the lines are then highlighted and can be clicked to copy.
class OcrView {
public:
    bool active = false, busy = false;
    std::vector<OcrLine> lines;
    std::wstring status;        // what the result bar says when there is nothing to copy
    int hover = -1;

    // img: the picture to read; origin: document position of its top-left pixel.
    void Begin(const Image& img, D2D1_POINT_2F origin, HWND notify, const DocState& basis);
    bool OnDone(WPARAM serial, LPARAM result);   // true: this view took the result
    void Close();
    bool Matches(const DocState& d) const;       // false: the picture changed since Begin
    int Hit(D2D1_POINT_2F p) const;
    bool MouseMove(D2D1_POINT_2F p);             // true: redraw
    std::wstring AllText() const;
    void Draw(UiRes& r, float zoom) const;       // the context transform maps document coordinates

    // The one-button bar under the main toolbar: status text, or "copy all".
    void SyncBar(Toolbar& bar, int copyAllId) const;

private:
    uint32_t serial_ = 0;
    DocState basis_;
};
