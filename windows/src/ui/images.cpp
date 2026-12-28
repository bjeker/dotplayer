#include "images.h"
#include <algorithm>
#include <fstream>
#include <vector>
#include "tags.h"

namespace {

constexpr size_t kCacheSize = 120;
constexpr UINT kMaxSide = 8000;  // refuse "decompression bomb" dimensions
constexpr uintmax_t kMaxFileBytes = 15 * 1024 * 1024;

template <typename T>
void drop(T*& object) {
    if (object) object->Release();
    object = nullptr;
}

std::vector<uint8_t> imageBytes(const Art& art) {
    if (art.embedded) return readTags(art.path).picture;
    std::error_code error;
    const auto size = std::filesystem::file_size(art.path, error);
    if (error || size == 0 || size > kMaxFileBytes) return {};
    std::vector<uint8_t> data(static_cast<size_t>(size));
    std::ifstream in(art.path, std::ios::binary);
    in.read(reinterpret_cast<char*>(data.data()), std::streamsize(data.size()));
    if (size_t(in.gcount()) != data.size()) return {};
    return data;
}

// Scales the source to fit in `side` pixels and converts it for Direct2D.
IWICFormatConverter* scaled(IWICImagingFactory* factory, IWICBitmapSource* source, UINT width, UINT height, UINT side) {
    const float factor = std::min(1.f, float(side) / float(std::max(width, height)));
    IWICBitmapScaler* scaler = nullptr;
    IWICFormatConverter* converter = nullptr;
    if (SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
        SUCCEEDED(scaler->Initialize(source, std::max(1u, UINT(width * factor)), std::max(1u, UINT(height * factor)),
                                     WICBitmapInterpolationModeFant)) &&
        SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
        FAILED(converter->Initialize(scaler, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                     WICBitmapPaletteTypeCustom))) {
        drop(converter);
    }
    drop(scaler);
    return converter;
}

// The most vivid color of a tiny copy, brightened. Used to tint the visualizer.
void pickTint(IWICBitmapSource* source, Cover& cover) {
    UINT width = 0, height = 0;
    source->GetSize(&width, &height);
    std::vector<BYTE> pixels(size_t(width) * height * 4);
    if (pixels.empty() || FAILED(source->CopyPixels(nullptr, width * 4, UINT(pixels.size()), pixels.data()))) return;
    int best = 0;
    for (size_t i = 0; i + 3 < pixels.size(); i += 4) {
        const int b = pixels[i], g = pixels[i + 1], r = pixels[i + 2];
        const int high = std::max({r, g, b}), chroma = high - std::min({r, g, b});
        if (chroma > 50 && chroma * high > best) {
            best = chroma * high;
            cover.tint = D2D1::ColorF(float(r) / high, float(g) / high, float(b) / high);
            cover.hasTint = true;
        }
    }
}

}  // namespace

bool Images::initialize() {
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
                                      (void**)&factory_));
}

Images::~Images() {
    clear();
    drop(factory_);
}

void Images::release(Cover& cover) {
    drop(cover.image);
    drop(cover.blur);
}

void Images::clear() {
    for (auto& [key, cover] : cache_) release(cover);
    cache_.clear();
    order_.clear();
}

const Cover& Images::get(const Art& art, ID2D1RenderTarget* target) {
    if (art.path.empty()) return none_;
    const std::wstring key = art.path.wstring();
    const auto found = cache_.find(key);
    if (found != cache_.end()) return found->second;
    if (cache_.size() >= kCacheSize) {
        release(cache_[order_.front()]);
        cache_.erase(order_.front());
        order_.pop_front();
    }
    order_.push_back(key);
    return cache_[key] = load(art, target);
}

Cover Images::load(const Art& art, ID2D1RenderTarget* target) {
    Cover cover;
    std::vector<uint8_t> data = imageBytes(art);
    if (!isSupportedImage(data)) return cover;

    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    UINT width = 0, height = 0;
    // Name the decoder by content, so no other installed image codec is ever used.
    const GUID& container = data[0] == 0xFF ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng;
    if (SUCCEEDED(factory_->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromMemory(data.data(), DWORD(data.size()))) &&
        SUCCEEDED(factory_->CreateDecoder(container, nullptr, &decoder)) &&
        SUCCEEDED(decoder->Initialize(stream, WICDecodeMetadataCacheOnDemand)) && SUCCEEDED(decoder->GetFrame(0, &frame)) &&
        SUCCEEDED(frame->GetSize(&width, &height)) && width && height && width <= kMaxSide && height <= kMaxSide) {
        if (IWICFormatConverter* full = scaled(factory_, frame, width, height, 600)) {
            target->CreateBitmapFromWicBitmap(full, nullptr, &cover.image);
            drop(full);
        }
        if (IWICFormatConverter* tiny = scaled(factory_, frame, width, height, 12)) {
            target->CreateBitmapFromWicBitmap(tiny, nullptr, &cover.blur);
            pickTint(tiny, cover);
            drop(tiny);
        }
    }
    drop(frame);
    drop(decoder);
    drop(stream);
    return cover;
}
