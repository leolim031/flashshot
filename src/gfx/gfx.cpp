#include "common.h"
#include "gfx/gfx.h"

Gfx& G() {
    static Gfx g;
    return g;
}

bool Gfx::Init() {
    D2D1_FACTORY_OPTIONS opt{};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &opt, d2d.put_void()))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.put()))) return false;
    return RecreateDevice();
}

bool Gfx::RecreateDevice() {
    d3d = nullptr;
    dxgi = nullptr;
    dev = nullptr;
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION,
                                   d3d.put(), nullptr, nullptr);
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION,
                               d3d.put(), nullptr, nullptr);
    }
    if (FAILED(hr)) return false;
    auto dxgiDev = d3d.try_as<IDXGIDevice1>();
    if (!dxgiDev) return false;
    dxgiDev->SetMaximumFrameLatency(1);
    com_ptr<IDXGIAdapter> adapter;
    if (FAILED(dxgiDev->GetAdapter(adapter.put()))) return false;
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(dxgi.put())))) return false;
    if (FAILED(d2d->CreateDevice(dxgiDev.get(), dev.put()))) return false;
    ++generation;
    return true;
}

com_ptr<ID2D1DeviceContext> Gfx::NewContext() const {
    com_ptr<ID2D1DeviceContext> dc;
    if (!dev || FAILED(dev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, dc.put()))) return nullptr;
    dc->SetDpi(96.f, 96.f);
    dc->SetUnitMode(D2D1_UNIT_MODE_PIXELS);
    return dc;
}

bool WindowTarget::Create(HWND hwnd, int w, int h, bool transparent) {
    hwnd_ = hwnd;
    transparent_ = transparent;
    dvisual_ = nullptr;
    dtarget_ = nullptr;
    dcomp_ = nullptr;
    w_ = std::max(w, 1);
    h_ = std::max(h, 1);
    sc_ = nullptr;
    dc_ = nullptr;
    bmp_ = nullptr;
    Gfx& g = G();
    gen_ = g.generation;
    DXGI_SWAP_CHAIN_DESC1 d{};
    d.Width = (UINT)w_;
    d.Height = (UINT)h_;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 2;
    d.Scaling = DXGI_SCALING_NONE;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    if (transparent) {
        d.Scaling = DXGI_SCALING_STRETCH;
        d.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        if (FAILED(g.dxgi->CreateSwapChainForComposition(g.d3d.get(), &d, nullptr, sc_.put()))) return false;
        auto dxgiDev = g.d3d.try_as<IDXGIDevice>();
        if (!dxgiDev || FAILED(DCompositionCreateDevice(dxgiDev.get(), IID_PPV_ARGS(dcomp_.put())))) return false;
        if (FAILED(dcomp_->CreateTargetForHwnd(hwnd, TRUE, dtarget_.put()))) return false;
        if (FAILED(dcomp_->CreateVisual(dvisual_.put()))) return false;
        dvisual_->SetContent(sc_.get());
        dtarget_->SetRoot(dvisual_.get());
        dcomp_->Commit();
    } else {
        if (FAILED(g.dxgi->CreateSwapChainForHwnd(g.d3d.get(), hwnd, &d, nullptr, nullptr, sc_.put()))) return false;
        g.dxgi->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
    }
    dc_ = g.NewContext();
    if (!dc_) return false;
    return MakeTarget();
}

bool WindowTarget::MakeTarget() {
    com_ptr<IDXGISurface> surf;
    if (FAILED(sc_->GetBuffer(0, IID_PPV_ARGS(surf.put())))) return false;
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                         D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, transparent_ ? D2D1_ALPHA_MODE_PREMULTIPLIED : D2D1_ALPHA_MODE_IGNORE),
                                         96.f, 96.f);
    bmp_ = nullptr;
    return SUCCEEDED(dc_->CreateBitmapFromDxgiSurface(surf.get(), &props, bmp_.put()));
}

bool WindowTarget::Resize(int w, int h) {
    w = std::max(w, 1);
    h = std::max(h, 1);
    if (!sc_ || !dc_) return false;
    if (w == w_ && h == h_ && bmp_) return true;
    dc_->SetTarget(nullptr);
    bmp_ = nullptr;
    if (FAILED(sc_->ResizeBuffers(0, (UINT)w, (UINT)h, DXGI_FORMAT_UNKNOWN, 0))) return false;
    w_ = w;
    h_ = h;
    return MakeTarget();
}

ID2D1DeviceContext* WindowTarget::Begin() {
    if (!dc_ || !bmp_) return nullptr;
    dc_->SetTarget(bmp_.get());
    dc_->BeginDraw();
    dc_->SetTransform(D2D1::Matrix3x2F::Identity());
    return dc_.get();
}

bool WindowTarget::End(bool vsync) {
    HRESULT hr = dc_->EndDraw();
    if (FAILED(hr)) return false;
    hr = sc_->Present(vsync ? 1 : 0, 0);
    return hr != DXGI_ERROR_DEVICE_REMOVED && hr != DXGI_ERROR_DEVICE_RESET;
}

com_ptr<ID2D1Bitmap1> BitmapFromPixels(ID2D1DeviceContext* dc, const uint8_t* bits, int w, int h, int stride, bool alpha) {
    com_ptr<ID2D1Bitmap1> bmp;
    auto props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, alpha ? D2D1_ALPHA_MODE_PREMULTIPLIED : D2D1_ALPHA_MODE_IGNORE), 96.f, 96.f);
    dc->CreateBitmap(D2D1::SizeU((UINT32)w, (UINT32)h), bits, (UINT32)stride, &props, bmp.put());
    return bmp;
}

bool RenderToImage(int w, int h, bool alpha, const std::function<void(ID2D1DeviceContext*)>& draw, Image& out) {
    if (w <= 0 || h <= 0) return false;
    auto dc = G().NewContext();
    if (!dc) return false;
    auto fmt = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    com_ptr<ID2D1Bitmap1> target, cpu;
    auto tp = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, fmt, 96.f, 96.f);
    if (FAILED(dc->CreateBitmap(D2D1::SizeU((UINT32)w, (UINT32)h), nullptr, 0, &tp, target.put()))) return false;
    dc->SetTarget(target.get());
    dc->BeginDraw();
    dc->SetTransform(D2D1::Matrix3x2F::Identity());
    dc->Clear(alpha ? D2D1::ColorF(0, 0, 0, 0) : D2D1::ColorF(0, 0, 0, 1));
    draw(dc.get());
    if (FAILED(dc->EndDraw())) return false;
    dc->SetTarget(nullptr);
    auto cp = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, fmt, 96.f, 96.f);
    if (FAILED(dc->CreateBitmap(D2D1::SizeU((UINT32)w, (UINT32)h), nullptr, 0, &cp, cpu.put()))) return false;
    if (FAILED(cpu->CopyFromBitmap(nullptr, target.get(), nullptr))) return false;
    D2D1_MAPPED_RECT m{};
    if (FAILED(cpu->Map(D2D1_MAP_OPTIONS_READ, &m))) return false;
    out.w = w;
    out.h = h;
    out.alpha = alpha;
    out.px.resize((size_t)w * h * 4);
    for (int y = 0; y < h; ++y) memcpy(out.px.data() + (size_t)y * w * 4, m.bits + (size_t)y * m.pitch, (size_t)w * 4);
    cpu->Unmap();
    return true;
}
