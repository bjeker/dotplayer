#include "library.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <set>
#include "tags.h"
#include "text.h"
#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {

constexpr size_t kMaxSongs = 50000;
constexpr uintmax_t kMaxImageBytes = 15 * 1024 * 1024;

bool isAudio(const std::string& extension) {
    return extension == ".flac" || extension == ".wav" || extension == ".mp3";
}
bool isImage(const std::string& extension) {
    return extension == ".jpg" || extension == ".jpeg" || extension == ".png";
}
// Symlinks and junctions could lead anywhere, so they are not followed.
// (Cloud-storage placeholders are also "reparse points" on Windows, and are fine.)
bool isLink(const fs::directory_entry& entry) {
#ifdef _WIN32
    WIN32_FIND_DATAW data;
    const HANDLE found = FindFirstFileW(entry.path().c_str(), &data);
    if (found == INVALID_HANDLE_VALUE) return true;
    FindClose(found);
    return (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
           (data.dwReserved0 == IO_REPARSE_TAG_SYMLINK || data.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT);
#else
    return entry.is_symlink();
#endif
}
bool isPreferredCover(const std::string& name) {
    for (const char* prefix : {"cover", "folder", "front", "album"}) {
        if (name.rfind(prefix, 0) == 0) return true;
    }
    return false;
}

Song makeSong(const fs::path& path) {
    const Tags tags = readTags(path);
    Song song;
    song.path = path;
    song.folder = toUtf8String(path.parent_path());
    const std::string baseName = toUtf8String(path.stem());

    // "03 - Name.flac" gives track 3 and title "Name" when there are no tags.
    size_t start = 0;
    while (start < baseName.size() && std::isdigit(static_cast<unsigned char>(baseName[start]))) start++;
    const size_t digits = start;
    while (start < baseName.size() && std::string(" ._-").find(baseName[start]) != std::string::npos) start++;
    const bool numbered = digits > 0 && start > digits && start < baseName.size();

    song.title = !tags.title.empty() ? tags.title : numbered ? baseName.substr(start) : baseName;
    song.artist = !tags.artist.empty() ? tags.artist : !tags.albumArtist.empty() ? tags.albumArtist : "Unknown artist";
    song.albumArtist = tags.albumArtist;
    song.album = !tags.album.empty() ? tags.album : toUtf8String(path.parent_path().filename());
    if (song.album.empty()) song.album = "Loose tracks";
    song.number = std::atoi(tags.track.c_str());
    if (!song.number) song.number = std::atoi(baseName.c_str());
    song.disc = std::max(1, std::atoi(tags.disc.c_str()));
    song.hasPicture = !tags.picture.empty();
    return song;
}

void groupAlbums(Library& library, const std::map<std::string, fs::path>& folderCovers) {
    std::map<std::string, Album> byKey;
    for (size_t i = 0; i < library.songs.size(); i++) {
        const Song& song = library.songs[i];
        const std::string key = lowerAscii(song.album + "|" + (song.albumArtist.empty() ? song.folder : song.albumArtist));
        Album& album = byKey[key];
        album.key = key;
        album.name = song.album;
        album.songs.push_back(int(i));
    }
    for (auto& [key, album] : byKey) library.albums.push_back(std::move(album));
    std::stable_sort(library.albums.begin(), library.albums.end(),
                     [](const Album& a, const Album& b) { return lowerAscii(a.name) < lowerAscii(b.name); });

    for (Album& album : library.albums) {
        std::stable_sort(album.songs.begin(), album.songs.end(), [&](int a, int b) {
            const Song &x = library.songs[size_t(a)], &y = library.songs[size_t(b)];
            if (x.disc != y.disc) return x.disc < y.disc;
            if (x.number != y.number) return x.number < y.number;
            return lowerAscii(x.title) < lowerAscii(y.title);
        });
        std::set<std::string> artists;
        for (int index : album.songs) artists.insert(library.songs[size_t(index)].artist);
        const Song& first = library.songs[size_t(album.songs.front())];
        album.artist = !first.albumArtist.empty() ? first.albumArtist
                       : artists.size() > 1       ? "Various artists"
                                                  : *artists.begin();

        for (int index : album.songs) {
            const Song& song = library.songs[size_t(index)];
            if (song.hasPicture) {
                album.art = {song.path, true};
                break;
            }
        }
        const auto cover = folderCovers.find(first.folder);
        if (album.art.path.empty() && cover != folderCovers.end()) album.art = {cover->second, false};
        for (int index : album.songs) {
            Song& song = library.songs[size_t(index)];
            song.art = song.hasPicture ? Art{song.path, true} : album.art;
        }
    }
}

void groupArtists(Library& library) {
    std::map<std::string, Artist> byName;
    // Songs in album order, so "Play artist" plays albums in order.
    for (size_t a = 0; a < library.albums.size(); a++) {
        for (int index : library.albums[a].songs) {
            const Song& song = library.songs[size_t(index)];
            Artist& artist = byName[lowerAscii(song.artist)];
            if (artist.name.empty()) artist.name = song.artist;
            artist.songs.push_back(index);
            if (artist.albums.empty() || artist.albums.back() != int(a)) artist.albums.push_back(int(a));
        }
    }
    for (auto& [key, artist] : byName) library.artists.push_back(std::move(artist));
}

}  // namespace

Library scanLibrary(const fs::path& root, std::atomic<int>& progress, const std::atomic<bool>& cancel) {
    Library library;
    std::map<std::string, fs::path> folderCovers;
    std::vector<fs::path> audio;

    std::error_code error;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end;
    for (; !error && it != end && audio.size() < kMaxSongs && !cancel; it.increment(error)) {
        try {
            if (it.depth() >= 12) it.disable_recursion_pending();
            if (isLink(*it)) {
                it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file()) continue;
            const fs::path& path = it->path();
            const std::string name = lowerAscii(toUtf8String(path.filename()));
            const std::string extension = lowerAscii(toUtf8String(path.extension()));
            if (isAudio(extension) && name.rfind("._", 0) != 0) {
                audio.push_back(path);
            } else if (isImage(extension) && it->file_size() <= kMaxImageBytes) {
                const std::string folder = toUtf8String(path.parent_path());
                if (isPreferredCover(name) || !folderCovers.count(folder)) folderCovers[folder] = path;
            }
        } catch (const std::exception&) {
            // Unreadable names or permissions: skip the file.
        }
    }
    std::sort(audio.begin(), audio.end());

    for (const fs::path& path : audio) {
        if (cancel) return {};
        try {
            library.songs.push_back(makeSong(path));
            library.songsWithArt += library.songs.back().hasPicture;
        } catch (const std::exception&) {
        }
        progress++;
    }
    groupAlbums(library, folderCovers);
    groupArtists(library);
    return library;
}
