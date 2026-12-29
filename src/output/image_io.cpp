#include "common.h"
#include "i18n.h"
#include "output/output.h"

static com_ptr<IWICImagingFactory> WicFactory() {
    com_ptr<IWICImagingFactory> f;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(f.put()));
    return f;
}

bool EncodeImage(const Image& img, IStream* stream, bool jpeg) {
    if (img.empty()) return false;
    auto wic = WicFactory();
    if (!wic) return false;
    com_ptr<IWICBitmapEncoder> enc;
    if (FAILED(wic->CreateEncoder(jpeg ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng, nullptr, enc.put()))) return false;
    if (FAILED(enc->Initialize(stream, WICBitmapEncoderNoCache))) return false;
    com_ptr<IWICBitmapFrameEncode> frame;
    com_ptr<IPropertyBag2> bag;
    if (FAILED(enc->CreateNewFrame(frame.put(), bag.put()))) return false;
    if (jpeg && bag) {
        PROPBAG2 opt{};
        opt.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
        VARIANT v;
        VariantInit(&v);
        v.vt = VT_R4;
        v.fltVal = 0.92f;
        bag->Write(1, &opt, &v);
    }
    if (FAILED(frame->Initialize(bag.get()))) return false;
    if (FAILED(frame->SetSize((UINT)img.w, (UINT)img.h))) return false;

    const bool withAlpha = img.alpha && !jpeg;
    WICPixelFormatGUID fmt = withAlpha ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat24bppBGR;
    if (FAILED(frame->SetPixelFormat(&fmt))) return false;
    const bool rgb24 = IsEqualGUID(fmt, GUID_WICPixelFormat24bppBGR);
    if (!rgb24 && !IsEqualGUID(fmt, GUID_WICPixelFormat32bppBGRA)) return false;

    const UINT bpp = rgb24 ? 3u : 4u;
    const UINT stride = ((UINT)img.w * bpp + 3u) & ~3u;
    std::vector<uint8_t> buf((size_t)stride * img.h);
    for (int y = 0; y < img.h; ++y) {
        const uint8_t* s = img.px.data() + (size_t)y * img.w * 4;
        uint8_t* d = buf.data() + (size_t)y * stride;
        if (rgb24) {
            // Opaque output: transparent areas (JPEG of a free-form snip) go on white.
            for (int x = 0; x < img.w; ++x, s += 4, d += 3) {
                unsigned inv = img.alpha ? 255u - s[3] : 0u;
                d[0] = (uint8_t)std::min(255u, s[0] + inv);
                d[1] = (uint8_t)std::min(255u, s[1] + inv);
                d[2] = (uint8_t)std::min(255u, s[2] + inv);
            }
        } else {
            for (int x = 0; x < img.w; ++x, s += 4, d += 4) {   // un-premultiply
                unsigned a = s[3];
                if (a == 0) { d[0] = d[1] = d[2] = d[3] = 0; continue; }
                d[0] = (uint8_t)std::min(255u, (s[0] * 255u + a / 2) / a);
                d[1] = (uint8_t)std::min(255u, (s[1] * 255u + a / 2) / a);
                d[2] = (uint8_t)std::min(255u, (s[2] * 255u + a / 2) / a);
                d[3] = (uint8_t)a;
            }
        }
    }
    if (FAILED(frame->WritePixels((UINT)img.h, stride, (UINT)buf.size(), buf.data()))) return false;
    if (FAILED(frame->Commit())) return false;
    return SUCCEEDED(enc->Commit());
}

static bool IsJpegPath(const std::wstring& path) {
    size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) return false;
    std::wstring ext = path.substr(dot);
    return !_wcsicmp(ext.c_str(), L".jpg") || !_wcsicmp(ext.c_str(), L".jpeg");
}

bool SaveImageFile(const Image& img, const std::wstring& path) {
    auto wic = WicFactory();
    if (!wic) return false;
    com_ptr<IWICStream> stream;
    if (FAILED(wic->CreateStream(stream.put()))) return false;
    if (FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) return false;
    return EncodeImage(img, stream.get(), IsJpegPath(path));
}

static bool DecodeFrom(IWICImagingFactory* wic, IWICBitmapDecoder* dec, Image& out) {
    com_ptr<IWICBitmapFrameDecode> frame;
    if (FAILED(dec->GetFrame(0, frame.put()))) return false;
    com_ptr<IWICFormatConverter> conv;
    if (FAILED(wic->CreateFormatConverter(conv.put()))) return false;
    if (FAILED(conv->Initialize(frame.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                WICBitmapPaletteTypeCustom)))
        return false;
    UINT w = 0, h = 0;
    conv->GetSize(&w, &h);
    if (!w || !h || w > 32768 || h > 32768) return false;
    out.w = (int)w;
    out.h = (int)h;
    out.px.resize((size_t)w * h * 4);
    if (FAILED(conv->CopyPixels(nullptr, w * 4, (UINT)out.px.size(), out.px.data()))) return false;
    out.alpha = false;
    for (size_t i = 3; i < out.px.size(); i += 4)
        if (out.px[i] != 255) { out.alpha = true; break; }
    return true;
}

bool DecodeImageStream(IStream* stream, Image& out) {
    auto wic = WicFactory();
    if (!wic) return false;
    com_ptr<IWICBitmapDecoder> dec;
    if (FAILED(wic->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, dec.put()))) return false;
    return DecodeFrom(wic.get(), dec.get(), out);
}

bool LoadImageFile(const std::wstring& path, Image& out) {
    auto wic = WicFactory();
    if (!wic) return false;
    com_ptr<IWICBitmapDecoder> dec;
    if (FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, dec.put())))
        return false;
    return DecodeFrom(wic.get(), dec.get(), out);
}

bool ScaleToFit(const Image& src, int maxW, int maxH, Image& out) {
    if (src.empty()) return false;
    const double z = std::min({ 1.0, (double)maxW / src.w, (double)maxH / src.h });
    const int w = std::max(1, (int)std::lround(src.w * z)), h = std::max(1, (int)std::lround(src.h * z));
    auto wic = WicFactory();
    if (!wic) return false;
    com_ptr<IWICBitmap> bmp;
    if (FAILED(wic->CreateBitmapFromMemory((UINT)src.w, (UINT)src.h, GUID_WICPixelFormat32bppPBGRA, (UINT)src.w * 4, (UINT)src.px.size(),
                                           const_cast<BYTE*>(src.px.data()), bmp.put())))
        return false;
    com_ptr<IWICBitmapScaler> scaler;
    if (FAILED(wic->CreateBitmapScaler(scaler.put())) || FAILED(scaler->Initialize(bmp.get(), (UINT)w, (UINT)h, WICBitmapInterpolationModeFant)))
        return false;
    out.w = w;
    out.h = h;
    out.alpha = src.alpha;
    out.px.resize((size_t)w * h * 4);
    return SUCCEEDED(scaler->CopyPixels(nullptr, (UINT)w * 4, (UINT)out.px.size(), out.px.data()));
}

std::wstring ScreenshotDir(const std::wstring& configured) {
    std::wstring dir = configured;
    if (dir.empty()) {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Screenshots, KF_FLAG_CREATE, nullptr, &p))) dir = p;
        CoTaskMemFree(p);
        if (dir.empty()) {
            p = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, KF_FLAG_CREATE, nullptr, &p))) dir = std::wstring(p) + L"\\Screenshots";
            CoTaskMemFree(p);
        }
    }
    if (!dir.empty()) SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    return dir;
}

std::wstring TimestampName(const wchar_t* ext) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    return Format(L"Screenshot %04d-%02d-%02d %02d%02d%02d%03d.%s", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
                  t.wMilliseconds, ext);
}

bool ShowSaveDialog(HWND owner, std::wstring& path, bool jpeg) {
    com_ptr<IFileSaveDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dlg.put())))) return false;
    const COMDLG_FILTERSPEC types[] = { { L"PNG", L"*.png" }, { L"JPEG", L"*.jpg;*.jpeg" } };
    dlg->SetFileTypes(2, types);
    dlg->SetFileTypeIndex(jpeg ? 2 : 1);
    dlg->SetDefaultExtension(jpeg ? L"jpg" : L"png");
    dlg->SetFileName(TimestampName(jpeg ? L"jpg" : L"png").c_str());
    if (FAILED(dlg->Show(owner))) return false;
    com_ptr<IShellItem> item;
    if (FAILED(dlg->GetResult(item.put()))) return false;
    PWSTR p = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) return false;
    path = p;
    CoTaskMemFree(p);
    return true;
}

bool ShowOpenDialog(HWND owner, std::wstring& path) {
    com_ptr<IFileOpenDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dlg.put())))) return false;
    const COMDLG_FILTERSPEC types[] = { { T(S::FilterImages), L"*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp;*.tif;*.tiff" }, { T(S::FilterAll), L"*.*" } };
    dlg->SetFileTypes(2, types);
    if (FAILED(dlg->Show(owner))) return false;
    com_ptr<IShellItem> item;
    if (FAILED(dlg->GetResult(item.put()))) return false;
    PWSTR p = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) return false;
    path = p;
    CoTaskMemFree(p);
    return true;
}

void SaveImageAsync(std::shared_ptr<Image> img, const std::wstring& path) {
    std::thread([img, path] {
        bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        if (!SaveImageFile(*img, path)) Log(L"save failed: %s", path.c_str());
        if (com) CoUninitialize();
    }).detach();
}
