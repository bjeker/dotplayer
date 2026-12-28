#include "engine.h"
#include <algorithm>

Engine::Engine() : output_(makeOutput()) {}

Engine::~Engine() {
    std::lock_guard<std::mutex> lock(control_);
    output_->close();  // stops the audio thread before the tracks are destroyed
}

std::string Engine::open(const std::filesystem::path& file, int id) {
    std::lock_guard<std::mutex> lock(control_);
    auto track = Track::open(file, id);
    output_->close();
    {
        std::lock_guard<std::mutex> tracks(tracks_);
        current_.reset();
        next_.reset();
        finished_.reset();
    }
    if (!track) return "This format is not supported (use FLAC, WAV or MP3)";

    const TrackInfo info = track->info();
    channels_ = info.channels;
    rate_ = info.rate;
    position_ = 0;
    silentBuffers_ = 0;
    ended_ = false;
    current_ = std::move(track);

    if (!openOutput(info.bits)) {
        current_.reset();
        return "Could not open the audio device";
    }
    output_->start();
    return "";
}

bool Engine::openOutput(int sourceBits) {
    auto source = [this](int32_t* samples, uint32_t frames) { fill(samples, frames); };
    if (!output_->open(rate_, channels_, sourceBits, source)) return false;
    deviceBits_ = output_->validBits();
    return true;
}

// The device can carry straight on only if it would not need to be reopened.
bool Engine::canFollow(const TrackInfo& next) const {
    return next.rate == rate_ && next.channels == channels_ && next.bits <= deviceBits_;
}

void Engine::queue(const std::filesystem::path& file, int id) {
    std::lock_guard<std::mutex> lock(control_);
    bool loaded;
    {
        std::lock_guard<std::mutex> tracks(tracks_);  // the audio thread swaps current_
        loaded = current_ != nullptr;
    }
    std::unique_ptr<Track> track;
    if (!file.empty() && loaded) track = Track::open(file, id);  // slow work outside tracks_
    if (track && !canFollow(track->info())) track.reset();
    std::unique_ptr<Track> discard;
    {
        std::lock_guard<std::mutex> tracks(tracks_);
        discard = std::move(next_);
        next_ = std::move(track);
    }
}

void Engine::fill(int32_t* samples, uint32_t frames) {
    std::lock_guard<std::mutex> lock(tracks_);
    uint32_t done = 0;
    while (current_ && done < frames) {
        const uint64_t got = current_->read(samples + size_t(done) * channels_, frames - done);
        done += uint32_t(got);
        position_ += got;
        if (done == frames) break;
        if (!next_) break;
        // Gapless: the next song starts in the very same buffer.
        finished_ = std::move(current_);
        current_ = std::move(next_);
        position_ = 0;
        ++changes_;
    }
    std::fill(samples + size_t(done) * channels_, samples + size_t(frames) * channels_, 0);
    analyser_.capture(samples, frames, channels_);
    // Report the end only after the last real buffer has had time to play.
    silentBuffers_ = done ? 0 : silentBuffers_ + 1;
    if (silentBuffers_ >= 2) ended_ = true;
}

void Engine::play() {
    std::lock_guard<std::mutex> lock(control_);
    if (!current_) return;
    // After the device was unplugged or changed, open the current default again.
    if (output_->failed() && !openOutput(current_->info().bits)) return;
    if (ended_) {
        output_->stop();
        seekTo(0);
    }
    output_->start();
}

void Engine::pause() {
    std::lock_guard<std::mutex> lock(control_);
    output_->stop();
}

void Engine::seek(double seconds) {
    std::lock_guard<std::mutex> lock(control_);
    if (!current_) return;
    const bool wasPlaying = output_->running();
    output_->stop();
    seekTo(seconds);
    if (wasPlaying) output_->start();
}

// The audio thread must be stopped.
void Engine::seekTo(double seconds) {
    const uint64_t length = current_->info().frames;
    uint64_t frame = seconds > 0 && seconds < 1e7 ? uint64_t(seconds * rate_) : 0;
    if (length) frame = std::min(frame, length);
    if (current_->seek(frame)) {
        position_ = frame;
        silentBuffers_ = 0;
        ended_ = false;
    }
}

Status Engine::status() {
    std::lock_guard<std::mutex> lock(control_);
    std::unique_ptr<Track> discard;  // declared first: closed after tracks_ is released
    std::lock_guard<std::mutex> tracks(tracks_);
    discard = std::move(finished_);
    Status status;
    if (!current_) return status;
    const TrackInfo& info = current_->info();
    status.loaded = true;
    status.ended = ended_;
    status.playing = !ended_ && output_->running();
    status.exclusive = output_->exclusive();
    status.bitPerfect = status.exclusive && info.lossless;
    status.position = double(position_) / info.rate;
    status.duration = double(info.frames) / info.rate;
    status.rate = info.rate;
    status.bits = info.bits;
    status.track = current_->id();
    status.changes = changes_;
    status.type = info.type;
    status.device = output_->deviceName();
    if (output_->failed()) status.problem = "Audio device stopped. Press play to retry.";
    return status;
}
