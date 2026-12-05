#include "common.h"
#include "capture/capture.h"

Capturer::~Capturer() {
    if (memDC_) {
        if (oldBmp_) SelectObject(memDC_, oldBmp_);
        DeleteDC(memDC_);
    }
    if (dib_) DeleteObject(dib_);
}

void Capturer::Init() {
    EnsureStore();
    InitDxgi();
}

bool Capturer::EnsureStore() {
    int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int w = GetSystemMetrics(SM_CXVIRTUALSCREEN), h = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (w <= 0 || h <= 0) return false;
    if (dib_ && f_.w == w && f_.h == h) {
        f_.x = x;
        f_.y = y;
        return true;
    }
    if (!memDC_) memDC_ = CreateCompatibleDC(nullptr);
    if (dib_) {
        SelectObject(memDC_, oldBmp_);
        DeleteObject(dib_);
        dib_ = nullptr;
    }
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    dib_ = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib_) return false;
    oldBmp_ = SelectObject(memDC_, dib_);
    f_ = { x, y, w, h, w * 4, (uint8_t*)bits };
    return true;
}

bool Capturer::CaptureGdi() {
    HDC screen = GetDC(nullptr);
    BOOL ok = BitBlt(memDC_, 0, 0, f_.w, f_.h, screen, f_.x, f_.y, SRCCOPY);
    ReleaseDC(nullptr, screen);
    GdiFlush();
    return ok != FALSE;
}

bool Capturer::InitDxgi() {
    outputs_.clear();
    factory_ = nullptr;
    dxgiReady_ = false;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory_.put())))) return false;
    for (UINT a = 0;; ++a) {
        com_ptr<IDXGIAdapter1> ad;
        if (FAILED(factory_->EnumAdapters1(a, ad.put()))) break;
        com_ptr<ID3D11Device> dev;
        com_ptr<ID3D11DeviceContext> ctx;
        for (UINT o = 0;; ++o) {
            com_ptr<IDXGIOutput> out;
            if (FAILED(ad->EnumOutputs(o, out.put()))) break;
            DXGI_OUTPUT_DESC d{};
            if (FAILED(out->GetDesc(&d)) || !d.AttachedToDesktop) continue;
            if (!dev) {
                HRESULT hr = D3D11CreateDevice(ad.get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                               nullptr, 0, D3D11_SDK_VERSION, dev.put(), nullptr, ctx.put());
                if (FAILED(hr)) return false;
            }
            Output e;
            e.dev = dev;
            e.ctx = ctx;
            e.out = out.try_as<IDXGIOutput1>();
            e.desc = d;
            if (!e.out) return false;
            outputs_.push_back(std::move(e));
        }
    }
    dxgiReady_ = !outputs_.empty();
    return dxgiReady_;
}

bool Capturer::CaptureDxgi() {
    if (!dxgiReady_ || !factory_ || !factory_->IsCurrent()) {
        if (!InitDxgi()) return false;
    }
    // Every output must be unrotated and lie inside the store, otherwise GDI handles it.
    for (auto& o : outputs_) {
        if (o.desc.Rotation != DXGI_MODE_ROTATION_IDENTITY && o.desc.Rotation != DXGI_MODE_ROTATION_UNSPECIFIED) return false;
    }
    // Phase 1: start duplicating every output, then wait for each to deliver a real desktop frame.
    // A frame with LastPresentTime == 0 carries only a pointer update and its image may be blank.
    // Outputs are polled round-robin so their waits for the next composition overlap.
    const double t0 = NowMs();
    struct Job {
        com_ptr<IDXGIOutputDuplication> dup;
        com_ptr<ID3D11Texture2D> tex;
        D3D11_TEXTURE2D_DESC td{};
        int tries = 0;
    };
    std::vector<Job> jobs(outputs_.size());
    for (size_t i = 0; i < outputs_.size(); ++i)
        if (FAILED(outputs_[i].out->DuplicateOutput(outputs_[i].dev.get(), jobs[i].dup.put()))) return false;
    const double t1 = NowMs();
    size_t pending = jobs.size();
    const double deadline = t1 + 150;
    while (pending) {
        for (auto& j : jobs) {
            if (j.tex) continue;
            DXGI_OUTDUPL_FRAME_INFO info{};
            com_ptr<IDXGIResource> res;
            HRESULT hr = j.dup->AcquireNextFrame(j.tries == 0 ? 0 : 30, &info, res.put());
            ++j.tries;
            if (SUCCEEDED(hr) && info.LastPresentTime.QuadPart != 0) {
                j.tex = res.try_as<ID3D11Texture2D>();
                if (!j.tex) return false;
                --pending;
            } else if (SUCCEEDED(hr)) {
                j.dup->ReleaseFrame();
            } else if (hr != DXGI_ERROR_WAIT_TIMEOUT) {
                return false;
            }
        }
        if (pending && NowMs() > deadline) return false;
    }
    const double t2 = NowMs();

    // Phase 2: queue all GPU copies before the first Map blocks on them.
    for (size_t i = 0; i < jobs.size(); ++i) {
        Output& o = outputs_[i];
        Job& j = jobs[i];
        j.tex->GetDesc(&j.td);
        if (!o.staging || o.stW != j.td.Width || o.stH != j.td.Height) {
            D3D11_TEXTURE2D_DESC sd = j.td;
            sd.Usage = D3D11_USAGE_STAGING;
            sd.BindFlags = 0;
            sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            sd.MiscFlags = 0;
            sd.MipLevels = 1;
            sd.ArraySize = 1;
            sd.SampleDesc = { 1, 0 };
            o.staging = nullptr;
            if (FAILED(o.dev->CreateTexture2D(&sd, nullptr, o.staging.put()))) return false;
            o.stW = j.td.Width;
            o.stH = j.td.Height;
        }
        o.ctx->CopyResource(o.staging.get(), j.tex.get());
        j.tex = nullptr;
        j.dup->ReleaseFrame();
        o.ctx->Flush();
    }

    // Phase 3: read back into the store.
    bool ok = true;
    for (size_t i = 0; i < jobs.size(); ++i) {
        Output& o = outputs_[i];
        const Job& j = jobs[i];
        D3D11_MAPPED_SUBRESOURCE m{};
        if (FAILED(o.ctx->Map(o.staging.get(), 0, D3D11_MAP_READ, 0, &m))) return false;
        const RECT& dr = o.desc.DesktopCoordinates;
        const int dx = dr.left - f_.x, dy = dr.top - f_.y;
        const int cw = std::min<int>((int)j.td.Width, f_.w - dx), ch = std::min<int>((int)j.td.Height, f_.h - dy);
        if (dx >= 0 && dy >= 0 && cw > 0 && ch > 0) {
            const uint8_t* src = (const uint8_t*)m.pData;
            uint8_t* dst = f_.bits + (size_t)dy * f_.stride + (size_t)dx * 4;
            for (int row = 0; row < ch; ++row) memcpy(dst + (size_t)row * f_.stride, src + (size_t)row * m.RowPitch, (size_t)cw * 4);
        } else {
            ok = false;
        }
        o.ctx->Unmap(o.staging.get(), 0);
    }
    if (debugLog) {
        std::wstring tries;
        for (auto& j : jobs) tries += Format(L" %d", j.tries);
        Log(L"dxgi %zu outputs: dup %.2f  acquire %.2f (tries%s)  readback %.2f", jobs.size(), t1 - t0, t2 - t1, tries.c_str(), NowMs() - t2);
    }
    return ok;
}

bool Capturer::Capture(Backend want, Frame& out, Backend* used) {
    if (!EnsureStore()) return false;
    bool ok = false;
    Backend b = Backend::Gdi;
    if (want != Backend::Gdi) {
        ok = CaptureDxgi();
        if (ok) b = Backend::Dxgi;
        else dxgiReady_ = false;
    }
    if (!ok) {
        ok = CaptureGdi();
        b = Backend::Gdi;
    }
    out = f_;
    if (used) *used = b;
    return ok;
}
