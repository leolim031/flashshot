#include "common.h"
#include "canvas/render.h"

using namespace ui;

const wchar_t* const kAnnotFont = L"Segoe UI";

com_ptr<IDWriteTextLayout> MakeTextLayout(const std::wstring& text, float fontSize, float wrapWidth) {
    com_ptr<IDWriteTextLayout> layout;
    auto* f = TextFormat(kAnnotFont, fontSize, 600);
    if (!f) return nullptr;
    const float w = wrapWidth > 0 ? wrapWidth : 100000.f;
    if (FAILED(G().dw->CreateTextLayout(text.c_str(), (UINT32)text.size(), f, w, 100000.f, layout.put()))) return nullptr;
    layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    // Emergency break: a long URL or an unbroken CJK run still wraps inside the box.
    layout->SetWordWrapping(wrapWidth > 0 ? DWRITE_WORD_WRAPPING_EMERGENCY_BREAK : DWRITE_WORD_WRAPPING_NO_WRAP);
    return layout;
}

com_ptr<IDWriteTextLayout> ShapeTextLayout(const Shape& s, const std::wstring& text, D2D1_POINT_2F* origin) {
    const D2D1_RECT_F box = geo::Box(s);
    // Auto-width text gets its own measured width so centre / right line up the lines among themselves.
    auto layout = MakeTextLayout(text, s.fontSize, s.boxW > 0 ? s.boxW : std::max(1.f, box.right - box.left));
    if (!layout) return nullptr;
    if (s.boxW <= 0) layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    static const DWRITE_TEXT_ALIGNMENT h[3] = { DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_TEXT_ALIGNMENT_TRAILING };
    layout->SetTextAlignment(h[std::min<int>(s.alignH, 2)]);
    if (origin) {
        DWRITE_TEXT_METRICS m{};
        layout->GetMetrics(&m);
        *origin = D2D1::Point2F(box.left, box.top + geo::TextOffsetY(s, m.height));
    }
    return layout;
}

namespace {
// Strokes the outline of every glyph run of a layout. Lives on the stack for one Draw call.
class OutlineRenderer final : public IDWriteTextRenderer {
public:
    OutlineRenderer(ID2D1DeviceContext* dc, ID2D1Brush* brush, float width) : dc_(dc), brush_(brush), width_(width) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (id == __uuidof(IUnknown) || id == __uuidof(IDWritePixelSnapping) || id == __uuidof(IDWriteTextRenderer)) {
            *out = this;
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* disabled) override {
        *disabled = TRUE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* m) override {
        dc_->GetTransform(reinterpret_cast<D2D1_MATRIX_3X2_F*>(m));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* ppd) override {
        float x = 96, y = 96;
        dc_->GetDpi(&x, &y);
        *ppd = x / 96.f;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE, const DWRITE_GLYPH_RUN* run,
                                           const DWRITE_GLYPH_RUN_DESCRIPTION*, IUnknown*) override {
        com_ptr<ID2D1PathGeometry> g;
        com_ptr<ID2D1GeometrySink> sink;
        if (!run->glyphCount || FAILED(G().d2d->CreatePathGeometry(g.put())) || FAILED(g->Open(sink.put()))) return S_OK;
        const HRESULT hr = run->fontFace->GetGlyphRunOutline(run->fontEmSize, run->glyphIndices, run->glyphAdvances, run->glyphOffsets,
                                                             run->glyphCount, run->isSideways, run->bidiLevel % 2, sink.get());
        if (FAILED(hr) || FAILED(sink->Close())) return S_OK;
        D2D1_MATRIX_3X2_F old;
        dc_->GetTransform(&old);
        dc_->SetTransform(D2D1::Matrix3x2F::Translation(x, y) * old);
        dc_->DrawGeometry(g.get(), brush_, width_, RoundStroke());
        dc_->SetTransform(old);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) override { return S_OK; }

private:
    ID2D1DeviceContext* dc_;
    ID2D1Brush* brush_;
    float width_;
};
}   // namespace

// Smooth freehand path: quadratic segments through the midpoints of the recorded polyline.
com_ptr<ID2D1PathGeometry> StrokeGeometry(const std::vector<D2D1_POINT_2F>& pts) {
    com_ptr<ID2D1PathGeometry> g;
    com_ptr<ID2D1GeometrySink> sink;
    if (pts.size() < 2 || FAILED(G().d2d->CreatePathGeometry(g.put())) || FAILED(g->Open(sink.put()))) return nullptr;
    sink->BeginFigure(pts[0], D2D1_FIGURE_BEGIN_HOLLOW);
    for (size_t i = 1; i + 1 < pts.size(); ++i) {
        D2D1_POINT_2F mid = D2D1::Point2F((pts[i].x + pts[i + 1].x) / 2, (pts[i].y + pts[i + 1].y) / 2);
        sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(pts[i], mid));
    }
    sink->AddLine(pts.back());
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close())) return nullptr;
    return g;
}

void ShapeRenderer::SetSource(const uint8_t* bits, int w, int h, int stride, D2D1_POINT_2F origin) {
    bits_ = bits;
    w_ = w;
    h_ = h;
    stride_ = stride;
    origin_ = origin;
    srcBmp_ = nullptr;
    mosaic_.clear();
}

void ShapeRenderer::ClearSource() { SetSource(nullptr, 0, 0, 0, {}); }

void ShapeRenderer::CheckDevice() {
    if (gen_ == G().generation) return;
    gen_ = G().generation;
    srcBmp_ = nullptr;
    mosaic_.clear();
    images_.clear();
}

ID2D1Bitmap1* ShapeRenderer::SourceBitmap(ID2D1DeviceContext* dc) {
    if (!srcBmp_ && bits_) srcBmp_ = BitmapFromPixels(dc, bits_, w_, h_, stride_, false);
    return srcBmp_.get();
}

ID2D1Bitmap1* ShapeRenderer::MosaicBitmap(ID2D1DeviceContext* dc, int block, int& sw, int& sh) {
    auto it = mosaic_.find(block);
    if (it == mosaic_.end()) {
        Small sm;
        sm.w = (w_ + block - 1) / block;
        sm.h = (h_ + block - 1) / block;
        std::vector<uint8_t> px((size_t)sm.w * sm.h * 4);
        for (int cy = 0; cy < sm.h; ++cy) {
            const int y0 = cy * block, y1 = std::min(h_, y0 + block);
            for (int cx = 0; cx < sm.w; ++cx) {
                const int x0 = cx * block, x1 = std::min(w_, x0 + block);
                unsigned b = 0, g = 0, r = 0;
                for (int y = y0; y < y1; ++y) {
                    const uint8_t* p = bits_ + (size_t)y * stride_ + (size_t)x0 * 4;
                    for (int x = x0; x < x1; ++x, p += 4) {
                        b += p[0];
                        g += p[1];
                        r += p[2];
                    }
                }
                const unsigned n = (unsigned)((x1 - x0) * (y1 - y0));
                uint8_t* d = px.data() + ((size_t)cy * sm.w + cx) * 4;
                d[0] = (uint8_t)(b / n);
                d[1] = (uint8_t)(g / n);
                d[2] = (uint8_t)(r / n);
                d[3] = 255;
            }
        }
        sm.bmp = BitmapFromPixels(dc, px.data(), sm.w, sm.h, sm.w * 4, false);
        it = mosaic_.emplace(block, std::move(sm)).first;
    }
    sw = it->second.w;
    sh = it->second.h;
    return it->second.bmp.get();
}

ID2D1Bitmap1* ShapeRenderer::ImageBitmap(ID2D1DeviceContext* dc, const std::shared_ptr<Image>& img) {
    if (!img || img->empty()) return nullptr;
    auto it = images_.find(img.get());
    if (it != images_.end() && !it->second.owner.expired()) return it->second.bmp.get();
    for (auto i = images_.begin(); i != images_.end();) i = i->second.owner.expired() ? images_.erase(i) : std::next(i);
    Cached c;
    c.owner = img;
    c.bmp = BitmapFromPixels(dc, img->px.data(), img->w, img->h, img->w * 4, img->alpha);
    return (images_[img.get()] = std::move(c)).bmp.get();
}

// Paints the pixelated / blurred source over the current clip.
void ShapeRenderer::FillMosaic(UiRes& r, const Shape& s) {
    if (!bits_) return;
    auto* dc = r.dc;
    dc->PushAxisAlignedClip(D2D1::RectF(origin_.x, origin_.y, origin_.x + w_, origin_.y + h_), D2D1_ANTIALIAS_MODE_ALIASED);
    if (s.blur) {
        com_ptr<ID2D1Effect> fx;
        if (auto* src = SourceBitmap(dc); src && SUCCEEDED(dc->CreateEffect(CLSID_D2D1GaussianBlur, fx.put()))) {
            fx->SetInput(0, src);
            fx->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, std::max(1.f, s.block * 0.55f));
            fx->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
            dc->DrawImage(fx.get(), &origin_);
        }
    } else {
        const int block = std::max(2, (int)std::lround(s.block));
        int sw = 0, sh = 0;
        if (auto* tiny = MosaicBitmap(dc, block, sw, sh)) {
            D2D1_RECT_F dst = D2D1::RectF(origin_.x, origin_.y, origin_.x + (float)sw * block, origin_.y + (float)sh * block);
            dc->DrawBitmap(tiny, &dst, 1.f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, nullptr);
        }
    }
    dc->PopAxisAlignedClip();
}

void ShapeRenderer::Draw(UiRes& r, const Shape& s) {
    if (s.pts.empty()) return;
    CheckDevice();
    auto* dc = r.dc;
    const D2D1_COLOR_F col = Rgb(s.rgb);
    switch (s.kind) {
    case ShapeKind::Pen:
    case ShapeKind::Highlight: {
        // Highlighter: one translucent pass per stroke, so it stays visible on dark and light backgrounds alike.
        const D2D1_COLOR_F c = s.kind == ShapeKind::Highlight ? Rgb(s.rgb, 0.42f) : col;
        if (s.pts.size() == 1) {
            dc->FillEllipse(D2D1::Ellipse(s.pts[0], s.width / 2, s.width / 2), r.Color(c));
        } else if (auto g = StrokeGeometry(s.pts)) {
            dc->DrawGeometry(g.get(), r.Color(c), s.width, RoundStroke());
        }
        break;
    }
    case ShapeKind::Rect:
        if (s.pts.size() >= 2) dc->DrawRectangle(geo::RectOf(s.pts[0], s.pts[1]), r.Color(col), s.width);
        break;
    case ShapeKind::Ellipse:
        if (s.pts.size() >= 2) {
            const D2D1_RECT_F b = geo::RectOf(s.pts[0], s.pts[1]);
            dc->DrawEllipse(D2D1::Ellipse(D2D1::Point2F((b.left + b.right) / 2, (b.top + b.bottom) / 2), (b.right - b.left) / 2,
                                          (b.bottom - b.top) / 2),
                            r.Color(col), s.width);
        }
        break;
    case ShapeKind::Line:
        if (s.pts.size() >= 2) dc->DrawLine(s.pts[0], s.pts[1], r.Color(col), s.width, RoundStroke());
        break;
    case ShapeKind::Check:
        if (s.pts.size() >= 2) {
            const auto c = geo::CheckPoints(s);
            dc->DrawLine(c[0], c[1], r.Color(col), s.width, RoundStroke());
            dc->DrawLine(c[1], c[2], r.Color(col), s.width, RoundStroke());
        }
        break;
    case ShapeKind::Cross:
        if (s.pts.size() >= 2) {
            const D2D1_POINT_2F a = s.pts[0], b = s.pts[1];
            dc->DrawLine(a, b, r.Color(col), s.width, RoundStroke());
            dc->DrawLine(D2D1::Point2F(a.x, b.y), D2D1::Point2F(b.x, a.y), r.Color(col), s.width, RoundStroke());
        }
        break;
    case ShapeKind::Arrow:
        if (s.pts.size() >= 2) {
            const D2D1_POINT_2F a = s.pts[0], b = s.pts[1];
            const float len = geo::Dist(a, b);
            if (len < 0.5f) break;
            const float ux = (b.x - a.x) / len, uy = (b.y - a.y) / len;
            const float head = std::min(len, std::max(12.f, s.width * 4.4f)), half = head * 0.42f;
            const D2D1_POINT_2F base = D2D1::Point2F(b.x - ux * head, b.y - uy * head);
            if (len > head) dc->DrawLine(a, D2D1::Point2F(base.x + ux, base.y + uy), r.Color(col), s.width, RoundStroke());
            com_ptr<ID2D1PathGeometry> g;
            com_ptr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(G().d2d->CreatePathGeometry(g.put())) && SUCCEEDED(g->Open(sink.put()))) {
                sink->BeginFigure(b, D2D1_FIGURE_BEGIN_FILLED);
                sink->AddLine(D2D1::Point2F(base.x - uy * half, base.y + ux * half));
                sink->AddLine(D2D1::Point2F(base.x + uy * half, base.y - ux * half));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close();
                dc->FillGeometry(g.get(), r.Color(col));
            }
        }
        break;
    case ShapeKind::Text: {
        D2D1_POINT_2F at{};
        if (!s.text.empty())
            if (auto layout = ShapeTextLayout(s, s.text, &at)) {
                // Outline of the whole text first, then the fill on top, so a stroke never covers a neighbouring glyph.
                // The stroke is centred on the glyph edge: twice the visible width, the inner half hidden by the fill.
                const float o = geo::TextOutlineWidth(s);
                D2D1_DRAW_TEXT_OPTIONS opt = D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT;
                if (o > 0) {
                    OutlineRenderer outline(dc, r.Color(Rgb(s.outlineRgb)), o * 2);
                    layout->Draw(nullptr, &outline, at.x, at.y);
                    opt = (D2D1_DRAW_TEXT_OPTIONS)(opt | D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);   // keep the fill aligned with the unsnapped outline
                }
                dc->DrawTextLayout(at, layout.get(), r.Color(col), opt);
            }
        break;
    }
    case ShapeKind::Number: {
        const float rad = s.width / 2;
        dc->FillEllipse(D2D1::Ellipse(s.pts[0], rad, rad), r.Color(col));
        const float lum = 0.299f * col.r + 0.587f * col.g + 0.114f * col.b;
        DrawLabel(r, std::to_wstring(s.number), geo::Box(s), s.width * (s.number >= 10 ? 0.46f : 0.56f),
                  lum > 0.62f ? Rgb(0x000000) : Rgb(0xFFFFFF), 0, 700);
        break;
    }
    case ShapeKind::MosaicRect:
        if (s.pts.size() >= 2) {
            dc->PushAxisAlignedClip(geo::RectOf(s.pts[0], s.pts[1]), D2D1_ANTIALIAS_MODE_ALIASED);
            FillMosaic(r, s);
            dc->PopAxisAlignedClip();
        }
        break;
    case ShapeKind::MosaicPen: {
        com_ptr<ID2D1Geometry> mask;
        if (s.pts.size() == 1) {
            com_ptr<ID2D1EllipseGeometry> e;
            G().d2d->CreateEllipseGeometry(D2D1::Ellipse(s.pts[0], s.width / 2, s.width / 2), e.put());
            mask = e;
        } else if (auto path = StrokeGeometry(s.pts)) {
            com_ptr<ID2D1PathGeometry> wide;
            com_ptr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(G().d2d->CreatePathGeometry(wide.put())) && SUCCEEDED(wide->Open(sink.put()))) {
                path->Widen(s.width, RoundStroke(), nullptr, sink.get());
                if (SUCCEEDED(sink->Close())) mask = wide;
            }
        }
        if (mask) {
            dc->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), mask.get(), D2D1_ANTIALIAS_MODE_ALIASED), nullptr);
            FillMosaic(r, s);
            dc->PopLayer();
        }
        break;
    }
    case ShapeKind::Image:
        if (s.pts.size() >= 2)
            if (auto* bmp = ImageBitmap(dc, s.image)) {
                const D2D1_RECT_F dst = geo::RectOf(s.pts[0], s.pts[1]);
                dc->DrawBitmap(bmp, &dst, 1.f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr);
            }
        break;
    }
}

void ShapeRenderer::DrawAll(UiRes& r, const DocState& d) {
    for (auto& s : d.shapes) Draw(r, *s);
}
