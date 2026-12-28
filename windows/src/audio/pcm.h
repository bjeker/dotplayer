// Repacking samples into the device's layout. Bits are moved, never changed.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

struct SampleLayout {
    int container;  // bits each sample occupies: 16, 24 or 32
    int valid;      // bits of those that carry audio
};

// Layouts that can hold the source exactly, best first.
inline std::vector<SampleLayout> layoutsFor(int sourceBits) {
    if (sourceBits <= 16) return {{16, 16}, {24, 24}, {32, 24}, {32, 32}};
    if (sourceBits <= 24) return {{24, 24}, {32, 24}, {32, 32}};
    return {{32, 32}};
}

inline void pack(const int32_t* in, uint8_t* out, size_t count, int container) {
    if (container == 32) {
        std::memcpy(out, in, count * 4);
        return;
    }
    const int bytes = container / 8;
    for (size_t i = 0; i < count; i++) {
        const uint32_t sample = uint32_t(in[i]) >> (32 - container);
        for (int b = 0; b < bytes; b++) out[i * bytes + b] = uint8_t(sample >> (8 * b));
    }
}
