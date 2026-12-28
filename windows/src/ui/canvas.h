// A small drawing surface over Direct2D and DirectWrite. Units are 1/96 inch.
#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <string>
#include <vector>

struct Color {
    float r, g, b, a;
};
constexpr Color rgb(unsigned hex, float alpha = 1) {
    return {((hex >> 16) & 255) / 255.f, ((hex >> 8) & 255) / 255.f, (hex & 255) / 255.f, alpha};
}

namespace theme {
constexpr Color bg = rgb(0x0f0f0e), card = rgb(0x1b1a18), ink = rgb(0xf1eee6), mute = rgb(0x9b978d),
                line = rgb(0xf1eee6, 0.15f), dot = rgb(0xf1eee6, 0.11f), accent = rgb(0xd97757),
                red = rgb(0xd71921);
}

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool contains(float px, float py) const { return px >= x && px < right() && py >= y && py < bottom(); }
    Rect inset(float by) const { return {x + by, y + by, w - 2 * by, h - 2 * by}; }
};

enum class Font { Body, Bold, Small, Label, Serif, SerifLarge };
enum class Align { Left, Center, Right };

std::wstring widen(const std::string& utf8);

class Canvas {
public:
    bool initialize(HWND window);
    ~Canvas();

    void begin(float width, float height, float dpi);
    bool end();  // false if the graphics device was lost and bitmaps must be remade

    void rounded(Rect r, float radius, Color fill);
    void outline(Rect r, float radius, Color color, float width = 1);
    void circle(float x, float y, float radius, Color fill);
    void polygon(const std::vector<D2D1_POINT_2F>& points, Color fill);
    void text(const std::string& value, Rect r, Font font, Color color, Align align = Align::Left, bool wrap = false);
    float textWidth(const std::string& value, Font font);
    void bitmap(ID2D1Bitmap* image, Rect r, float radius, float opacity = 1);
    // Dot-matrix lettering, `height` tall. Returns the width drawn.
    float dotText(const std::string& value, float x, float y, float height, Color color);
    static float dotTextWidth(const std::string& value, float height);
    void pushClip(Rect r);
    void popClip();

    ID2D1RenderTarget* target() const { return target_; }

private:
    void release();
    IDWriteTextFormat* format(Font font) const { return formats_[static_cast<int>(font)]; }
    ID2D1SolidColorBrush* brush(Color color);

    HWND window_ = nullptr;
    ID2D1Factory* factory_ = nullptr;
    IDWriteFactory* write_ = nullptr;
    ID2D1HwndRenderTarget* target_ = nullptr;
    ID2D1SolidColorBrush* brush_ = nullptr;
    IDWriteTextFormat* formats_[6] = {};
};
