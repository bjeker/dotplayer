// Decodes cover art with Windows Imaging Component and keeps a limited cache.
#pragma once
#include <windows.h>
#include <d2d1.h>
#include <wincodec.h>
#include <cstdint>
#include <list>
#include <map>
#include <string>
#include "library.h"

struct Cover {
    ID2D1Bitmap* image = nullptr;  // up to 600px, or nullptr if there is no usable art
    ID2D1Bitmap* blur = nullptr;   // 12px copy, stretched for the background glow
    D2D1_COLOR_F tint{};           // the most vivid color in the picture
    bool hasTint = false;
};

class Images {
public:
    bool initialize();
    ~Images();
    const Cover& get(const Art& art, ID2D1RenderTarget* target);
    void clear();

private:
    Cover load(const Art& art, ID2D1RenderTarget* target);
    static void release(Cover& cover);

    IWICImagingFactory* factory_ = nullptr;
    std::map<std::wstring, Cover> cache_;
    std::list<std::wstring> order_;  // oldest first
    Cover none_;
};
