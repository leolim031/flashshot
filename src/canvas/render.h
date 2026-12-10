#pragma once
#include "common.h"
#include "canvas/shape.h"
#include "ui/ui.h"
#include <map>

// Draws shapes with Direct2D and owns the device resources they need.
class ShapeRenderer {
public:
    // Picture underneath the annotations, sampled by mosaic / blur shapes. BGRA or BGRX, top-down.
    // `bits` must stay valid until ClearSource or the next SetSource.
    void SetSource(const uint8_t* bits, int w, int h, int stride, D2D1_POINT_2F origin);
    void ClearSource();
    void Draw(UiRes& r, const Shape& s);
    void DrawAll(UiRes& r, const DocState& d);

private:
    void CheckDevice();
    ID2D1Bitmap1* SourceBitmap(ID2D1DeviceContext* dc);
    ID2D1Bitmap1* MosaicBitmap(ID2D1DeviceContext* dc, int block, int& sw, int& sh);
    ID2D1Bitmap1* ImageBitmap(ID2D1DeviceContext* dc, const std::shared_ptr<Image>& img);
    void FillMosaic(UiRes& r, const Shape& s);

    const uint8_t* bits_ = nullptr;
    int w_ = 0, h_ = 0, stride_ = 0;
    D2D1_POINT_2F origin_{};
    uint32_t gen_ = 0;
    com_ptr<ID2D1Bitmap1> srcBmp_;
    struct Small {
        com_ptr<ID2D1Bitmap1> bmp;
        int w = 0, h = 0;
    };
    std::map<int, Small> mosaic_;
    struct Cached {
        std::weak_ptr<Image> owner;
        com_ptr<ID2D1Bitmap1> bmp;
    };
    std::map<const Image*, Cached> images_;
};

extern const wchar_t* const kAnnotFont;
// wrapWidth > 0: lines wrap at that width (text boxes); otherwise one line per paragraph.
com_ptr<IDWriteTextLayout> MakeTextLayout(const std::wstring& text, float fontSize, float wrapWidth = 0.f);
// Layout of a text shape as it is drawn: wrapped (text box) and aligned within its box. `origin` receives where the
// layout's top-left goes. `text` is usually s.text; editing passes it with a placeholder for the caret line.
com_ptr<IDWriteTextLayout> ShapeTextLayout(const Shape& s, const std::wstring& text, D2D1_POINT_2F* origin);
com_ptr<ID2D1PathGeometry> StrokeGeometry(const std::vector<D2D1_POINT_2F>& pts);
