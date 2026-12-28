// The sound card. Windows uses WASAPI (output_wasapi.cpp); tests use output_test.cpp.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

// Writes `frames` frames of interleaved, left-aligned 32-bit samples.
using Fill = std::function<void(int32_t* samples, uint32_t frames)>;

struct Output {
    virtual ~Output() = default;
    // Opens the default device at exactly this rate, in a layout that holds `sourceBits`.
    virtual bool open(unsigned rate, unsigned channels, int sourceBits, Fill fill) = 0;
    virtual void start() = 0;
    virtual void stop() = 0;
    virtual void close() = 0;
    virtual bool running() const = 0;
    virtual bool failed() const = 0;
    virtual bool exclusive() const = 0;
    virtual int validBits() const = 0;  // bits of audio each sample can carry
    virtual std::string deviceName() const = 0;
};

std::unique_ptr<Output> makeOutput();
