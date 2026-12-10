#include "common.h"
#include "ocr/ocr.h"
#include "ocr/ocr_text.h"
#include "i18n.h"

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Security.Cryptography.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.System.UserProfile.h>

using namespace ui;

namespace {
uint32_t g_serial = 0;

namespace wocr = winrt::Windows::Media::Ocr;
namespace wimg = winrt::Windows::Graphics::Imaging;

bool StartsWith(const std::wstring& s, const wchar_t* p) { return s.rfind(p, 0) == 0; }
bool IsCjkTag(const std::wstring& tag) { return StartsWith(tag, L"zh") || StartsWith(tag, L"ja") || StartsWith(tag, L"ko"); }

void Collect(const wocr::OcrResult& res, float scale, D2D1_POINT_2F origin, std::vector<OcrLine>& out) {
    for (const auto& line : res.Lines()) {
        OcrLine l;
        l.text = ocrtext::Tidy(std::wstring(line.Text()));
        bool first = true;
        for (const auto& word : line.Words()) {
            const auto b = word.BoundingRect();
            const D2D1_RECT_F wr = D2D1::RectF(b.X, b.Y, b.X + b.Width, b.Y + b.Height);
            if (first) l.box = wr;
            else l.box = D2D1::RectF(std::min(l.box.left, wr.left), std::min(l.box.top, wr.top), std::max(l.box.right, wr.right), std::max(l.box.bottom, wr.bottom));
            first = false;
        }
        if (first || l.text.empty()) continue;
        l.box = D2D1::RectF(origin.x + l.box.left / scale, origin.y + l.box.top / scale, origin.x + l.box.right / scale, origin.y + l.box.bottom / scale);
        out.push_back(std::move(l));
    }
}

// Reading order: top to bottom, and left to right within a row of side-by-side lines.
void SortLines(std::vector<OcrLine>& v) {
    auto cy = [](const OcrLine& l) { return (l.box.top + l.box.bottom) / 2; };
    std::sort(v.begin(), v.end(), [&](const OcrLine& a, const OcrLine& b) { return cy(a) < cy(b); });
    int row = 0;
    for (size_t i = 0; i < v.size();) {
        size_t j = i + 1;
        const float h = v[i].box.bottom - v[i].box.top;
        while (j < v.size() && cy(v[j]) - cy(v[i]) < 0.5f * std::min(h, v[j].box.bottom - v[j].box.top)) ++j;
        std::sort(v.begin() + (ptrdiff_t)i, v.begin() + (ptrdiff_t)j, [](const OcrLine& a, const OcrLine& b) { return a.box.left < b.box.left; });
        for (size_t k = i; k < j; ++k) v[k].row = row;
        ++row;
        i = j;
    }
}

// Runs on the worker thread. img is opaque BGRA, `scale` image pixels per document pixel.
void Recognize(const Image& img, float scale, D2D1_POINT_2F origin, OcrOutput& out) {
    using winrt::Windows::Security::Cryptography::CryptographicBuffer;
    if ((uint32_t)std::max(img.w, img.h) > wocr::OcrEngine::MaxImageDimension()) {
        out.error = T(S::OcrTooBig);
        return;
    }
    // Engines: the user's own language, plus a CJK one (it also reads Latin text, the reverse is not true).
    wocr::OcrEngine profile = wocr::OcrEngine::TryCreateFromUserProfileLanguages();
    wocr::OcrEngine cjk{ nullptr };
    bool haveChinese = false;
    std::wstring tags;
    int best = 99;
    for (const auto& lang : wocr::OcrEngine::AvailableRecognizerLanguages()) {
        const std::wstring tag(lang.LanguageTag());
        tags += tag + L" ";
        if (StartsWith(tag, L"zh")) haveChinese = true;
        const int rank = StartsWith(tag, L"zh-Hans") || tag == L"zh-CN" ? 0 : StartsWith(tag, L"zh") ? 1 : StartsWith(tag, L"ja") ? 2 : StartsWith(tag, L"ko") ? 3 : 99;
        if (rank < best) {
            if (auto e = wocr::OcrEngine::TryCreateFromLanguage(lang)) {
                cjk = e;
                best = rank;
            }
        }
    }
    Log(L"ocr: recognisers [%s] profile=%s", tags.c_str(), profile ? std::wstring(profile.RecognizerLanguage().LanguageTag()).c_str() : L"none");
    if (!haveChinese) {
        for (const auto& l : winrt::Windows::System::UserProfile::GlobalizationPreferences::Languages())
            if (StartsWith(std::wstring(l), L"zh")) out.missingChinese = true;
    }
    if (!profile && !cjk) {
        out.error = T(S::OcrNoLanguage);
        return;
    }
    const auto buf = CryptographicBuffer::CreateFromByteArray({ img.px.data(), img.px.data() + img.px.size() });
    const auto bmp = wimg::SoftwareBitmap::CreateCopyFromBuffer(buf, wimg::BitmapPixelFormat::Bgra8, img.w, img.h, wimg::BitmapAlphaMode::Premultiplied);

    const bool profileIsCjk = profile && IsCjkTag(std::wstring(profile.RecognizerLanguage().LanguageTag()));
    if (profileIsCjk || !cjk) {
        Collect(profile.RecognizeAsync(bmp).get(), scale, origin, out.lines);
        return;
    }
    std::vector<OcrLine> a;
    Collect(cjk.RecognizeAsync(bmp).get(), scale, origin, a);
    // Keep the CJK reading only when it really found CJK text: on Latin text that engine is the weaker one
    // (and it turns "." into a full-width comma), with the odd stray ideograph.
    size_t chars = 0;
    int cjkLetters = 0;
    for (auto& l : a) {
        chars += l.text.size();
        cjkLetters += ocrtext::CountCjkLetters(l.text);
    }
    if (!profile || (cjkLetters >= 2 && cjkLetters * 20 >= (int)chars)) {
        out.lines = std::move(a);
        return;
    }
    Collect(profile.RecognizeAsync(bmp).get(), scale, origin, out.lines);   // pure Latin text reads better with its own engine
    if (out.lines.empty()) out.lines = std::move(a);
}

// Opaque copy for the recogniser, enlarged when small: screen text is near the engine's lower size limit.
std::shared_ptr<Image> Prepare(const Image& src, int& k) {
    k = (std::max(src.w, src.h) * 2 <= 4800 && (int64_t)src.w * src.h <= 4'000'000) ? 2 : 1;
    auto out = std::make_shared<Image>();
    const bool ok = RenderToImage(src.w * k, src.h * k, false, [&](ID2D1DeviceContext* dc) {
        dc->Clear(D2D1::ColorF(1, 1, 1, 1));
        auto bmp = BitmapFromPixels(dc, src.px.data(), src.w, src.h, src.w * 4, src.alpha);
        if (!bmp) return;
        const D2D1_RECT_F d = D2D1::RectF(0, 0, (float)src.w * k, (float)src.h * k);
        dc->DrawBitmap(bmp.get(), &d, 1.f, k > 1 ? D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC : D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    }, *out);
    return ok ? out : nullptr;
}
}   // namespace

void OcrView::Begin(const Image& img, D2D1_POINT_2F origin, HWND notify, const DocState& basis) {
    Close();
    active = true;
    busy = true;
    status = T(S::OcrRunning);
    basis_ = basis;
    serial_ = ++g_serial;
    int k = 1;
    std::shared_ptr<Image> in = img.empty() ? nullptr : Prepare(img, k);
    if (!in) {
        busy = false;
        status = T(S::OcrFailed);
        return;
    }
    const uint32_t serial = serial_;
    std::thread([in, k, origin, notify, serial] {
        auto* out = new OcrOutput;
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            Recognize(*in, (float)k, origin, *out);
            SortLines(out->lines);
        } catch (const winrt::hresult_error& e) {
            out->lines.clear();
            out->error = Format(T(S::OcrFailedWith), std::wstring(e.message()).c_str());
        } catch (...) {
            out->lines.clear();
            out->error = T(S::OcrFailed);
        }
        if (!PostMessageW(notify, WM_OCR_DONE, serial, (LPARAM)out)) delete out;
    }).detach();
}

bool OcrView::OnDone(WPARAM serial, LPARAM result) {
    std::unique_ptr<OcrOutput> out((OcrOutput*)result);
    if (!out || !active || (uint32_t)serial != serial_) return false;
    busy = false;
    hover = -1;
    lines = std::move(out->lines);
    if (!out->error.empty()) status = out->error;
    else if (lines.empty()) status = out->missingChinese ? T(S::OcrNoTextNoZh) : T(S::OcrNoText);
    else status.clear();
    return true;
}

void OcrView::Close() {
    active = busy = false;
    lines.clear();
    status.clear();
    hover = -1;
    basis_ = {};
    serial_ = ++g_serial;   // a result still on its way is dropped
}

bool OcrView::Matches(const DocState& d) const { return d.shapes == basis_.shapes && !memcmp(&d.canvas, &basis_.canvas, sizeof d.canvas); }

int OcrView::Hit(D2D1_POINT_2F p) const {
    if (!active) return -1;
    for (size_t i = 0; i < lines.size(); ++i) {
        const auto& b = lines[i].box;
        if (p.x >= b.left - 2 && p.x <= b.right + 2 && p.y >= b.top - 2 && p.y <= b.bottom + 2) return (int)i;
    }
    return -1;
}

bool OcrView::MouseMove(D2D1_POINT_2F p) {
    const int h = Hit(p);
    if (h == hover) return false;
    hover = h;
    return true;
}

std::wstring OcrView::AllText() const {
    std::wstring t;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i) t += lines[i].row == lines[i - 1].row ? L"\t" : L"\r\n";
        t += lines[i].text;
    }
    return t;
}

void OcrView::Draw(UiRes& r, float zoom) const {
    if (!active) return;
    const float px = 1.f / zoom;
    for (size_t i = 0; i < lines.size(); ++i) {
        const auto& b = lines[i].box;
        const D2D1_RECT_F rc = D2D1::RectF(b.left - 2 * px, b.top - 2 * px, b.right + 2 * px, b.bottom + 2 * px);
        const bool hot = (int)i == hover;
        r.dc->FillRectangle(rc, r.Color(Rgb(kAccent, hot ? 0.42f : 0.2f)));
        if (hot) r.dc->DrawRectangle(rc, r.Color(Rgb(kAccent)), 1.5f * px * r.scale);
    }
}

void OcrView::SyncBar(Toolbar& bar, int copyAllId) const {
    bar.items.clear();
    if (!active) return;
    TbItem it;
    if (status.empty()) {
        it.id = copyAllId;
        it.label = T(S::OcrCopyAll);
        it.tip = T(S::OcrCopyAllTip);
    } else {
        it.label = status;
        it.enabled = false;
    }
    bar.items.push_back(it);
}
