// Visualizer data. The audio thread only copies samples in; all maths happens elsewhere.
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <string>

class Analyser {
public:
    static constexpr int kSize = 1024;

    // Called on the audio thread. Reads the samples and never changes them.
    void capture(const int32_t* samples, uint32_t frames, unsigned channels);

    // kSize/2 frequency bytes followed by kSize waveform bytes, scaled like the Web Audio API.
    std::string snapshot() const;

private:
    std::array<std::atomic<int16_t>, kSize> ring_{};
    std::atomic<uint32_t> position_{0};
};
