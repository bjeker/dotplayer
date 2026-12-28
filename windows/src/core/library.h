// The songs in the chosen folder, grouped into albums and artists.
#pragma once
#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

// Where a cover comes from. An empty path means "draw a placeholder".
struct Art {
    std::filesystem::path path;
    bool embedded = false;  // inside an audio file, rather than an image file
};

struct Song {
    std::filesystem::path path;
    std::string title, artist, albumArtist, album, folder;
    int number = 0, disc = 1;
    bool hasPicture = false;
    Art art;
};

struct Album {
    std::string key, name, artist;
    std::vector<int> songs;  // indexes into Library::songs
    Art art;
};

struct Artist {
    std::string name;
    std::vector<int> songs, albums;
};

struct Library {
    std::vector<Song> songs;
    std::vector<Album> albums;
    std::vector<Artist> artists;
    int songsWithArt = 0;
};

// Reads every song under `root`. `progress` counts songs read; `cancel` stops early.
Library scanLibrary(const std::filesystem::path& root, std::atomic<int>& progress, const std::atomic<bool>& cancel);
