// Playback: the current track, the one queued for a gapless start, and the output.
#pragma once
#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include "analyser.h"
#include "output.h"
#include "track.h"

struct Status {
    bool loaded = false, playing = false, ended = false, exclusive = false, bitPerfect = false;
    double position = 0, duration = 0;
    unsigned rate = 0;
    int bits = 0, track = -1;
    unsigned changes = 0;  // counts gapless moves to the queued track
    std::string type, device, problem;
};

class Engine {
public:
    Engine();
    ~Engine();

    // Returns an empty string on success, otherwise the reason it failed.
    std::string open(const std::filesystem::path& file, int id);
    // Sets the song to follow without a gap. An empty path clears it.
    void queue(const std::filesystem::path& file, int id);
    void play();
    void pause();
    void seek(double seconds);
    Status status();
    std::string levels() const { return analyser_.snapshot(); }

private:
    void fill(int32_t* samples, uint32_t frames);  // audio thread
    bool openOutput(int sourceBits);
    bool canFollow(const TrackInfo& next) const;
    void seekTo(double seconds);

    std::mutex control_;  // one command at a time
    std::mutex tracks_;   // guards the track pointers, which the audio thread swaps
    std::unique_ptr<Track> current_, next_, finished_;
    std::unique_ptr<Output> output_;
    Analyser analyser_;
    unsigned channels_ = 0, rate_ = 0;
    int deviceBits_ = 0;
    int silentBuffers_ = 0;
    std::atomic<uint64_t> position_{0};
    std::atomic<unsigned> changes_{0};
    std::atomic<bool> ended_{false};
};
