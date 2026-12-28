// One decoded file.
#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include "miniaudio.h"

struct TrackInfo {
    std::string type;        // "FLAC", "WAV", "MP3"
    unsigned rate = 0;
    unsigned channels = 0;
    int bits = 0;            // bit depth stored in the file
    bool lossless = false;   // integer PCM that can reach the device unchanged
    uint64_t frames = 0;
};

class Track {
public:
    // Returns nullptr if the file cannot be played.
    static std::unique_ptr<Track> open(const std::filesystem::path& file, int id);
    ~Track();
    Track(const Track&) = delete;

    const TrackInfo& info() const { return info_; }
    int id() const { return id_; }
    uint64_t read(int32_t* samples, uint64_t frames);
    bool seek(uint64_t frame);

private:
    Track() = default;
    bool start(const std::filesystem::path& file, ma_format format);
    void stop();

    ma_decoder decoder_{};
    bool open_ = false;
    TrackInfo info_;
    int id_ = -1;
};
