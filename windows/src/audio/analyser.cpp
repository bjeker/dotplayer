#include "analyser.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

void Analyser::capture(const int32_t* samples, uint32_t frames, unsigned channels) {
    uint32_t position = position_.load(std::memory_order_relaxed);
    for (uint32_t i = 0; i < frames; i++) {
        // The first channel is enough for a picture.
        ring_[position++ % kSize].store(int16_t(samples[size_t(i) * channels] >> 16), std::memory_order_relaxed);
    }
    position_.store(position, std::memory_order_relaxed);
}

std::string Analyser::snapshot() const {
    const double pi = std::acos(-1.0);
    const uint32_t start = position_.load(std::memory_order_relaxed);
    std::string out(kSize / 2 + kSize, '\0');
    std::vector<std::complex<double>> bins(kSize);

    for (int i = 0; i < kSize; i++) {
        const double value = ring_[(start + i) % kSize].load(std::memory_order_relaxed) / 32768.0;
        out[kSize / 2 + i] = char(std::clamp(int(128 + value * 128), 0, 255));
        bins[i] = value * (0.42 - 0.5 * std::cos(2 * pi * i / kSize) + 0.08 * std::cos(4 * pi * i / kSize));
    }

    // Radix-2 fast Fourier transform.
    for (int i = 1, j = 0; i < kSize; i++) {
        int bit = kSize >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(bins[i], bins[j]);
    }
    for (int length = 2; length <= kSize; length <<= 1) {
        const std::complex<double> step = std::polar(1.0, -2 * pi / length);
        for (int i = 0; i < kSize; i += length) {
            std::complex<double> twiddle = 1;
            for (int j = 0; j < length / 2; j++, twiddle *= step) {
                const auto even = bins[i + j], odd = bins[i + j + length / 2] * twiddle;
                bins[i + j] = even + odd;
                bins[i + j + length / 2] = even - odd;
            }
        }
    }

    for (int i = 0; i < kSize / 2; i++) {
        const double decibels = 20 * std::log10(std::abs(bins[i]) / kSize + 1e-12);
        out[i] = char(std::clamp(int((decibels + 100) / 70 * 255), 0, 255));  // -100..-30 dB
    }
    return out;
}
