#pragma once
#include "common.h"

// CPU image: BGRA premultiplied, top-down, stride = w * 4.
struct Image {
    int w = 0, h = 0;
    bool alpha = false;   // false: fully opaque
    std::vector<uint8_t> px;
    bool empty() const { return w <= 0 || h <= 0 || px.empty(); }
};

class Gfx {
public:
    bool Init();
    bool RecreateDevice();
    com_ptr<ID2D1DeviceContext> NewContext() const;

    com_ptr<ID2D1Factory1> d2d;
    com_ptr<IDWriteFactory> dw;
    com_ptr<ID3D11Device> d3d;
    com_ptr<IDXGIFactory2> dxgi;
    com_ptr<ID2D1Device> dev;
    uint32_t generation = 0;   // bumped whenever the device is recreated
};
Gfx& G();

// Flip-model swap chain + D2D context for one window. Units are physical pixels (96 DPI).
class WindowTarget {
public:
    // transparent: per-pixel alpha via DirectComposition (the desktop shows through unpainted areas).
    bool Create(HWND hwnd, int w, int h, bool transparent = false);
    bool Resize(int w, int h);
    ID2D1DeviceContext* Begin();
    bool End(bool vsync = true);   // false: device lost, caller must recreate
    ID2D1DeviceContext* dc() const { return dc_.get(); }
    int width() const { return w_; }
    int height() const { return h_; }
    uint32_t generation() const { return gen_; }

private:
    bool MakeTarget();
    HWND hwnd_ = nullptr;
    int w_ = 0, h_ = 0;
    uint32_t gen_ = 0;
    com_ptr<IDXGISwapChain1> sc_;
    com_ptr<ID2D1DeviceContext> dc_;
    com_ptr<ID2D1Bitmap1> bmp_;
    bool transparent_ = false;
    com_ptr<IDCompositionDevice> dcomp_;
    com_ptr<IDCompositionTarget> dtarget_;
    com_ptr<IDCompositionVisual> dvisual_;
};

com_ptr<ID2D1Bitmap1> BitmapFromPixels(ID2D1DeviceContext* dc, const uint8_t* bits, int w, int h, int stride, bool alpha);
bool RenderToImage(int w, int h, bool alpha, const std::function<void(ID2D1DeviceContext*)>& draw, Image& out);
