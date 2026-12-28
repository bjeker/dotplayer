#include "track.h"
#include <cctype>
#include <fstream>

std::unique_ptr<Track> Track::open(const std::filesystem::path& file, int id) {
    std::unique_ptr<Track> track(new Track());
    track->id_ = id;

    // First look at the file's own sample format.
    if (!track->start(file, ma_format_unknown)) return nullptr;
    const ma_format native = track->decoder_.outputFormat;
    TrackInfo& info = track->info_;
    info.rate = track->decoder_.outputSampleRate;
    info.channels = track->decoder_.outputChannels;
    info.bits = int(ma_get_bytes_per_sample(native)) * 8;
    track->stop();

    // Files are untrusted: refuse values no sound card could use.
    if (info.channels < 1 || info.channels > 8 || info.rate < 8000 || info.rate > 768000) return nullptr;

    unsigned char header[22] = {0};
    std::ifstream(file, std::ios::binary).read(reinterpret_cast<char*>(header), sizeof header);
    const std::string magic(reinterpret_cast<char*>(header), 4);
    std::string extension = file.extension().string();
    for (char& c : extension) c = char(std::tolower(static_cast<unsigned char>(c)));

    if (magic == "fLaC") {
        info.type = "FLAC";
        info.bits = (((header[20] & 1) << 4) | (header[21] >> 4)) + 1;
        info.lossless = true;
    } else if (magic == "RIFF") {
        info.type = "WAV";
        const int encoding = header[20];  // 2/17 = ADPCM, 6/7 = A-law and u-law
        info.lossless = native != ma_format_f32 && encoding != 2 && encoding != 6 && encoding != 7 && encoding != 17;
    } else {
        info.type = extension == ".mp3" ? "MP3" : "Audio";
        info.lossless = false;
    }

    // Decode to 32-bit integers, which hold 16, 24 and 32-bit sources exactly.
    if (!track->start(file, ma_format_s32)) return nullptr;
    ma_uint64 frames = 0;
    ma_decoder_get_length_in_pcm_frames(&track->decoder_, &frames);
    info.frames = frames;
    return track;
}

Track::~Track() { stop(); }

uint64_t Track::read(int32_t* samples, uint64_t frames) {
    ma_uint64 done = 0;
    ma_decoder_read_pcm_frames(&decoder_, samples, frames, &done);
    return done;
}

bool Track::seek(uint64_t frame) { return ma_decoder_seek_to_pcm_frame(&decoder_, frame) == MA_SUCCESS; }

bool Track::start(const std::filesystem::path& file, ma_format format) {
    const ma_decoder_config config = ma_decoder_config_init(format, 0, 0);
#ifdef _WIN32
    open_ = ma_decoder_init_file_w(file.c_str(), &config, &decoder_) == MA_SUCCESS;
#else
    open_ = ma_decoder_init_file(file.c_str(), &config, &decoder_) == MA_SUCCESS;
#endif
    return open_;
}

void Track::stop() {
    if (open_) ma_decoder_uninit(&decoder_);
    open_ = false;
}
