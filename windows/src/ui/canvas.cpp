#include "canvas.h"
#include <algorithm>

std::wstring widen(const std::string& text) {
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring out(size_t(size), L'\0');
    if (size) MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), &out[0], size);
    return out;
}

namespace {

// Loads a function from a DLL in System32 only, so copies planted beside the app are ignored.
template <typename Function>
Function systemFunction(const wchar_t* dll, const char* name) {
    HMODULE module = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module ? reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(module, name))) : nullptr;
}

D2D1_RECT_F toD2D(Rect r) { return D2D1::RectF(r.x, r.y, r.right(), r.bottom()); }
D2D1_COLOR_F toD2D(Color c) { return D2D1::ColorF(c.r, c.g, c.b, c.a); }

// 5x7 glyphs, one number per row, one bit per dot.
struct Glyph {
    char character;
    unsigned char rows[7];
};
constexpr Glyph kGlyphs[] = {
    {'0', {14, 17, 19, 21, 25, 17, 14}}, {'1', {4, 12, 4, 4, 4, 4, 14}},      {'2', {14, 17, 1, 2, 4, 8, 31}},
    {'3', {30, 1, 1, 14, 1, 1, 30}},     {'4', {2, 6, 10, 18, 31, 2, 2}},     {'5', {31, 16, 30, 1, 1, 17, 14}},
    {'6', {6, 8, 16, 30, 17, 17, 14}},   {'7', {31, 1, 2, 4, 8, 8, 8}},       {'8', {14, 17, 17, 14, 17, 17, 14}},
    {'9', {14, 17, 17, 15, 1, 2, 12}},   {':', {0, 4, 0, 0, 0, 4, 0}},        {'A', {14, 17, 17, 31, 17, 17, 17}},
    {'D', {30, 17, 17, 17, 17, 17, 30}}, {'E', {31, 16, 16, 30, 16, 16, 31}}, {'L', {16, 16, 16, 16, 16, 16, 31}},
    {'O', {14, 17, 17, 17, 17, 17, 14}}, {'P', {30, 17, 17, 30, 16, 16, 16}}, {'R', {30, 17, 17, 30, 20, 18, 17}},
    {'T', {31, 4, 4, 4, 4, 4, 4}},       {'Y', {17, 17, 10, 4, 4, 4, 4}},
};

}  // namespace

bool Canvas::initialize(HWND window) {
    window_ = window;
    using CreateD2D = HRESULT(WINAPI*)(D2D1_FACTORY_TYPE, REFIID, const D2D1_FACTORY_OPTIONS*, void**);
    using CreateWrite = HRESULT(WINAPI*)(DWRITE_FACTORY_TYPE, REFIID, IUnknown**);
    const auto createD2D = systemFunction<CreateD2D>(L"d2d1.dll", "D2D1CreateFactory");
    const auto createWrite = systemFunction<CreateWrite>(L"dwrite.dll", "DWriteCreateFactory");
    if (!createD2D || !createWrite) return false;
    if (FAILED(createD2D(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr, (void**)&factory_))) return false;
    if (FAILED(createWrite(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&write_))) return false;

    struct Style {
        const wchar_t* family;
        float size;
        DWRITE_FONT_WEIGHT weight;
    };
    const Style styles[] = {{L"Segoe UI", 15, DWRITE_FONT_WEIGHT_NORMAL}, {L"Segoe UI", 15, DWRITE_FONT_WEIGHT_MEDIUM},
                            {L"Segoe UI", 13, DWRITE_FONT_WEIGHT_NORMAL}, {L"Consolas", 11.5f, DWRITE_FONT_WEIGHT_NORMAL},
                            {L"Georgia", 17, DWRITE_FONT_WEIGHT_NORMAL},  {L"Georgia", 27, DWRITE_FONT_WEIGHT_NORMAL}};
    for (int i = 0; i < 6; i++) {
        if (FAILED(write_->CreateTextFormat(styles[i].family, nullptr, styles[i].weight, DWRITE_FONT_STYLE_NORMAL,
                                            DWRITE_FONT_STRETCH_NORMAL, styles[i].size, L"en-us", &formats_[i]))) {
            return false;
        }
    }
    return true;
}

Canvas::~Canvas() {
    release();
    for (auto* format : formats_) {
        if (format) format->Release();
    }
    if (write_) write_->Release();
    if (factory_) factory_->Release();
}

void Canvas::release() {
    if (brush_) brush_->Release();
    if (target_) target_->Release();
    brush_ = nullptr;
    target_ = nullptr;
}

void Canvas::begin(float width, float height, float dpi) {
    RECT client;
    GetClientRect(window_, &client);
    const D2D1_SIZE_U pixels = D2D1::SizeU(UINT32(client.right), UINT32(client.bottom));
    if (!target_) {
        factory_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(), D2D1::HwndRenderTargetProperties(window_, pixels),
                                         &target_);
        if (!target_) return;
        target_->CreateSolidColorBrush(D2D1::ColorF(0), &brush_);
    }
    target_->Resize(pixels);
    target_->SetDpi(dpi, dpi);
    target_->BeginDraw();
    target_->Clear(toD2D(theme::bg));
    for (float y = 7; y < height; y += 14) {  // the faint dotted paper
        for (float x = 7; x < width; x += 14) target_->FillRectangle(D2D1::RectF(x - .8f, y - .8f, x + .8f, y + .8f), brush(theme::dot));
    }
}

bool Canvas::end() {
    if (!target_) return true;
    if (target_->EndDraw() != HRESULT(D2DERR_RECREATE_TARGET)) return true;
    release();
    return false;
}

ID2D1SolidColorBrush* Canvas::brush(Color color) {
    brush_->SetColor(toD2D(color));
    return brush_;
}

void Canvas::rounded(Rect r, float radius, Color fill) {
    radius = std::min({radius, r.w / 2, r.h / 2});
    target_->FillRoundedRectangle(D2D1::RoundedRect(toD2D(r), radius, radius), brush(fill));
}

void Canvas::outline(Rect r, float radius, Color color, float width) {
    radius = std::min({radius, r.w / 2, r.h / 2});
    target_->DrawRoundedRectangle(D2D1::RoundedRect(toD2D(r.inset(width / 2)), radius, radius), brush(color), width);
}

void Canvas::circle(float x, float y, float radius, Color fill) {
    target_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), radius, radius), brush(fill));
}

void Canvas::polygon(const std::vector<D2D1_POINT_2F>& points, Color fill) {
    if (points.size() < 3) return;
    ID2D1PathGeometry* path = nullptr;
    if (FAILED(factory_->CreatePathGeometry(&path))) return;
    ID2D1GeometrySink* sink = nullptr;
    if (SUCCEEDED(path->Open(&sink))) {
        sink->BeginFigure(points[0], D2D1_FIGURE_BEGIN_FILLED);
        for (size_t i = 1; i < points.size(); i++) sink->AddLine(points[i]);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        sink->Release();
        target_->FillGeometry(path, brush(fill));
    }
    path->Release();
}

void Canvas::text(const std::string& value, Rect r, Font font, Color color, Align align, bool wrap) {
    const std::wstring wide = widen(value);
    IDWriteTextFormat* style = format(font);
    style->SetTextAlignment(align == Align::Center  ? DWRITE_TEXT_ALIGNMENT_CENTER
                            : align == Align::Right ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                    : DWRITE_TEXT_ALIGNMENT_LEADING);
    style->SetParagraphAlignment(wrap ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    style->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    IDWriteInlineObject* dots = nullptr;
    write_->CreateEllipsisTrimmingSign(style, &dots);
    style->SetTrimming(&trimming, dots);
    target_->DrawText(wide.c_str(), UINT32(wide.size()), style, toD2D(r), brush(color), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    if (dots) dots->Release();
}

float Canvas::textWidth(const std::string& value, Font font) {
    const std::wstring wide = widen(value);
    IDWriteTextLayout* layout = nullptr;
    float width = 0;
    format(font)->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    format(font)->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    if (SUCCEEDED(write_->CreateTextLayout(wide.c_str(), UINT32(wide.size()), format(font), 4000, 100, &layout))) {
        DWRITE_TEXT_METRICS metrics{};
        layout->GetMetrics(&metrics);
        width = metrics.widthIncludingTrailingWhitespace;
        layout->Release();
    }
    return width;
}

void Canvas::bitmap(ID2D1Bitmap* image, Rect r, float radius, float opacity) {
    // Crop to a square-filling "cover" fit.
    const D2D1_SIZE_F size = image->GetSize();
    const float scale = std::max(r.w / size.width, r.h / size.height);
    ID2D1BitmapBrush* fill = nullptr;
    if (FAILED(target_->CreateBitmapBrush(image, &fill))) return;
    fill->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale) *
                       D2D1::Matrix3x2F::Translation(r.x + (r.w - size.width * scale) / 2, r.y + (r.h - size.height * scale) / 2));
    fill->SetOpacity(opacity);
    radius = std::min({radius, r.w / 2, r.h / 2});
    target_->FillRoundedRectangle(D2D1::RoundedRect(toD2D(r), radius, radius), fill);
    fill->Release();
}

float Canvas::dotTextWidth(const std::string& value, float height) {
    return value.empty() ? 0 : (float(value.size()) * 6 - 1) * height / 7;
}

float Canvas::dotText(const std::string& value, float x, float y, float height, Color color) {
    const float step = height / 7;
    float left = x;
    for (char character : value) {
        for (const Glyph& glyph : kGlyphs) {
            if (glyph.character != character) continue;
            for (int row = 0; row < 7; row++) {
                for (int column = 0; column < 5; column++) {
                    if (glyph.rows[row] & (16 >> column)) {
                        circle(left + (column + .5f) * step, y + (row + .5f) * step, step * .4f, color);
                    }
                }
            }
        }
        left += 6 * step;
    }
    return dotTextWidth(value, height);
}

void Canvas::pushClip(Rect r) { target_->PushAxisAlignedClip(toD2D(r), D2D1_ANTIALIAS_MODE_ALIASED); }
void Canvas::popClip() { target_->PopAxisAlignedClip(); }
