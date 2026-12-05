#pragma once
#include "common.h"

// One frozen image of the whole virtual desktop, physical pixels, BGRX top-down.
// The bits stay valid until the next Capturer::Capture call.
struct Frame {
    int x = 0, y = 0, w = 0, h = 0;
    int stride = 0;
    uint8_t* bits = nullptr;
};

enum class Backend { Auto = 0, Gdi = 1, Dxgi = 2 };

class Capturer {
public:
    ~Capturer();
    void Init();
    void InvalidateOutputs() { dxgiReady_ = false; }
    // Returns false only if every backend failed. `used` reports the backend that produced the frame.
    bool Capture(Backend want, Frame& out, Backend* used = nullptr);
    bool debugLog = false;

private:
    struct Output {
        com_ptr<ID3D11Device> dev;
        com_ptr<ID3D11DeviceContext> ctx;
        com_ptr<IDXGIOutput1> out;
        com_ptr<ID3D11Texture2D> staging;
        DXGI_OUTPUT_DESC desc{};
        UINT stW = 0, stH = 0;
    };
    bool EnsureStore();
    bool InitDxgi();
    bool CaptureGdi();
    bool CaptureDxgi();

    Frame f_{};
    HBITMAP dib_ = nullptr;
    HDC memDC_ = nullptr;
    HGDIOBJ oldBmp_ = nullptr;
    com_ptr<IDXGIFactory1> factory_;
    std::vector<Output> outputs_;
    bool dxgiReady_ = false;
};

struct WinInfo {
    HWND hwnd = nullptr;
    RectI rc;   // screen coordinates, clipped to bounds
};
// Top-level windows in z-order (topmost first), excluding this process.
void EnumTopWindows(std::vector<WinInfo>& out, const RectI& bounds);
void EnumMonitorRects(std::vector<RectI>& out);
