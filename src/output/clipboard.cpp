#include "common.h"
#include "output/output.h"
#include "list/list_logic.h"

// 32bpp bottom-up DIB. Transparent pixels are flattened onto white; alpha byte is always 255.
static HGLOBAL MakeDib(const Image& img) {
    const size_t stride = (size_t)img.w * 4;
    const size_t size = sizeof(BITMAPINFOHEADER) + stride * img.h;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!h) return nullptr;
    auto* p = (uint8_t*)GlobalLock(h);
    if (!p) {
        GlobalFree(h);
        return nullptr;
    }
    BITMAPINFOHEADER bh{};
    bh.biSize = sizeof bh;
    bh.biWidth = img.w;
    bh.biHeight = img.h;
    bh.biPlanes = 1;
    bh.biBitCount = 32;
    bh.biCompression = BI_RGB;
    bh.biSizeImage = (DWORD)(stride * img.h);
    memcpy(p, &bh, sizeof bh);
    uint8_t* dst = p + sizeof bh;
    for (int y = 0; y < img.h; ++y) {
        const uint8_t* s = img.px.data() + (size_t)(img.h - 1 - y) * stride;
        uint8_t* d = dst + (size_t)y * stride;
        if (!img.alpha) {
            memcpy(d, s, stride);
        } else {
            for (int x = 0; x < img.w; ++x, s += 4, d += 4) {
                unsigned inv = 255u - s[3];
                d[0] = (uint8_t)std::min(255u, s[0] + inv);
                d[1] = (uint8_t)std::min(255u, s[1] + inv);
                d[2] = (uint8_t)std::min(255u, s[2] + inv);
                d[3] = 255;
            }
        }
    }
    GlobalUnlock(h);
    return h;
}

static std::vector<uint8_t> EncodePngBytes(std::shared_ptr<Image> img) {
    std::vector<uint8_t> out;
    bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    com_ptr<IStream> stream;
    if (SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, stream.put())) && EncodeImage(*img, stream.get(), false)) {
        HGLOBAL hg = nullptr;
        STATSTG st{};
        if (SUCCEEDED(GetHGlobalFromStream(stream.get(), &hg)) && SUCCEEDED(stream->Stat(&st, STATFLAG_NONAME))) {
            if (auto* p = (const uint8_t*)GlobalLock(hg)) {
                out.assign(p, p + (size_t)st.cbSize.QuadPart);
                GlobalUnlock(hg);
            }
        }
    }
    stream = nullptr;
    if (com) CoUninitialize();
    return out;
}

// Dropping the last reference to a std::async future waits for its task. The previous PNG encode may still be
// running when a new image replaces it, so let a throwaway thread do that waiting instead of the UI thread.
static void Retire(std::shared_future<std::vector<uint8_t>>& f) {
    if (f.valid()) std::thread([old = std::move(f)] {}).detach();
    f = {};
}

bool ClipboardOut::Set(HWND owner, std::shared_ptr<Image> img) {
    if (!img || img->empty()) return false;
    if (!fmtPng_) fmtPng_ = RegisterClipboardFormatW(L"PNG");
    HGLOBAL dib = MakeDib(*img);
    if (!dib) return false;
    bool opened = false;
    for (int i = 0; i < 10 && !(opened = OpenClipboard(owner) != FALSE); ++i) Sleep(10);
    if (!opened) {
        GlobalFree(dib);
        return false;
    }
    EmptyClipboard();   // triggers WM_DESTROYCLIPBOARD for our previous content
    img_ = img;
    Retire(png_);
    png_ = std::async(std::launch::async, EncodePngBytes, img).share();
    bool ok = SetClipboardData(CF_DIB, dib) != nullptr;
    if (!ok) GlobalFree(dib);
    SetClipboardData(fmtPng_, nullptr);   // delayed rendering
    CloseClipboard();
    return ok;
}

void ClipboardOut::OnRenderFormat(UINT fmt) {
    if (!img_ || fmt != fmtPng_ || !png_.valid()) return;
    const std::vector<uint8_t>& bytes = png_.get();
    if (bytes.empty()) return;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes.size());
    if (!h) return;
    if (void* p = GlobalLock(h)) {
        memcpy(p, bytes.data(), bytes.size());
        GlobalUnlock(h);
        if (!SetClipboardData(fmtPng_, h)) GlobalFree(h);
    } else {
        GlobalFree(h);
    }
}

void ClipboardOut::OnRenderAll(HWND owner) {
    if (!img_) return;
    if (!OpenClipboard(owner)) return;
    if (GetClipboardOwner() == owner) OnRenderFormat(fmtPng_);
    CloseClipboard();
}

void ClipboardOut::OnDestroy() {
    img_.reset();
    Retire(png_);
}

// ---------------------------------------------------------------- reading

static bool DecodeBytes(const uint8_t* p, size_t n, Image& out) {
    com_ptr<IStream> stream;
    stream.attach(SHCreateMemStream(p, (UINT)n));
    return stream && DecodeImageStream(stream.get(), out);
}

bool ReadClipboardImage(HWND owner, Image& out) {
    const UINT fmtPng = RegisterClipboardFormatW(L"PNG");
    bool opened = false;
    for (int i = 0; i < 10 && !(opened = OpenClipboard(owner) != FALSE); ++i) Sleep(10);
    if (!opened) return false;
    bool ok = false;
    if (HANDLE h = GetClipboardData(fmtPng)) {
        if (auto* p = (const uint8_t*)GlobalLock(h)) {
            ok = DecodeBytes(p, GlobalSize(h), out);
            GlobalUnlock(h);
        }
    }
    if (!ok) {
        if (HANDLE h = GetClipboardData(CF_DIB)) {
            const size_t n = GlobalSize(h);
            if (auto* p = (const uint8_t*)GlobalLock(h)) {
                if (n > sizeof(BITMAPINFOHEADER)) {
                    // Wrap the packed DIB in a BMP file header so WIC can decode it.
                    const auto* bih = (const BITMAPINFOHEADER*)p;
                    DWORD off = bih->biSize;
                    if (bih->biSize == sizeof(BITMAPINFOHEADER) && bih->biCompression == BI_BITFIELDS) off += 12;
                    DWORD colors = bih->biClrUsed;
                    if (!colors && bih->biBitCount <= 8) colors = 1u << bih->biBitCount;
                    off += colors * 4;
                    BITMAPFILEHEADER fh{};
                    fh.bfType = 0x4D42;
                    fh.bfSize = (DWORD)(sizeof fh + n);
                    fh.bfOffBits = (DWORD)sizeof fh + off;
                    std::vector<uint8_t> bmp(sizeof fh + n);
                    memcpy(bmp.data(), &fh, sizeof fh);
                    memcpy(bmp.data() + sizeof fh, p, n);
                    ok = DecodeBytes(bmp.data(), bmp.size(), out);
                }
                GlobalUnlock(h);
            }
        }
    }
    if (!ok) {
        if (HANDLE h = GetClipboardData(CF_HDROP)) {
            wchar_t path[MAX_PATH * 4];
            if (DragQueryFileW((HDROP)h, 0, path, (UINT)std::size(path))) ok = LoadImageFile(path, out);
        }
    }
    CloseClipboard();
    return ok;
}

bool SetClipboardText(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool ok = false;
    if (h) {
        memcpy(GlobalLock(h), text.c_str(), bytes);
        GlobalUnlock(h);
        ok = SetClipboardData(CF_UNICODETEXT, h) != nullptr;
        if (!ok) GlobalFree(h);
    }
    CloseClipboard();
    return ok;
}

static HGLOBAL ToGlobal(const void* p, size_t n) {
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n);
    void* d = h ? GlobalLock(h) : nullptr;
    if (!d) {
        if (h) GlobalFree(h);
        return nullptr;
    }
    memcpy(d, p, n);
    GlobalUnlock(h);
    return h;
}

bool SetClipboardFiles(HWND owner, const std::vector<std::wstring>& paths) {
    const std::vector<uint8_t> drop = BuildDropFiles(paths);
    if (drop.empty()) return false;
    HGLOBAL h = ToGlobal(drop.data(), drop.size());
    if (!h) return false;
    bool opened = false;
    for (int i = 0; i < 10 && !(opened = OpenClipboard(owner) != FALSE); ++i) Sleep(10);
    if (!opened) {
        GlobalFree(h);
        return false;
    }
    EmptyClipboard();
    const bool ok = SetClipboardData(CF_HDROP, h) != nullptr;
    if (!ok) GlobalFree(h);
    const DWORD copy = 1;   // DROPEFFECT_COPY: Explorer copies the files instead of moving them
    if (HGLOBAL e = ToGlobal(&copy, sizeof copy); e && !SetClipboardData(RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT), e)) GlobalFree(e);
    CloseClipboard();
    return ok;
}
