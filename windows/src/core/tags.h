// Title, artist, album and cover art from FLAC, MP3 and WAV files.
// Files are untrusted: every size is checked and every loop is limited.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct Tags {
    std::string title, artist, albumArtist, album, track, disc;
    std::vector<uint8_t> picture;  // JPEG or PNG bytes, empty if none
};

Tags readTags(const std::filesystem::path& file);

// True for bytes that start like a JPEG or PNG: the only images the app decodes.
bool isSupportedImage(const std::vector<uint8_t>& data);
