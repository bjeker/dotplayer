// Portable tests: tags, library, bit-exact gapless playback and the queue.
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <thread>
#include "engine.h"
#include "library.h"
#include "player.h"
#include "settings.h"
#include "tags.h"
#include "text.h"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAILED line " << __LINE__ << ": " #x "\n"; failures++; } } while (0)

static std::string slurp(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

int main(int, char** argv) {
    const std::string root = argv[1], work = argv[2];
    std::atomic<int> progress{0};
    std::atomic<bool> cancel{false};
    const Library library = scanLibrary(root, progress, cancel);
    for (const Song& s : library.songs) std::cout << "  " << s.album << " | " << s.number << " | " << s.title << " | " << s.artist << " | art " << s.hasPicture << "\n";
    CHECK(library.songs.size() == 7);  // the symlinked folder and the ._ file are skipped
    CHECK(library.albums.size() == 3);
    CHECK(library.songsWithArt == 4);

    const Album* gapless = nullptr;
    for (const Album& a : library.albums) {
        if (a.name == "Gapless") gapless = &a;
    }
    CHECK(gapless && gapless->songs.size() == 2 && gapless->art.embedded);
    if (!gapless) return 1;

    // Two 24/96 files must reach the device as one unbroken, unaltered stream.
    const std::string dump = work + "/dump.raw", opens = work + "/opens.log";
    setenv("DOTPLAYER_DUMP", dump.c_str(), 1);
    setenv("DOTPLAYER_OPENS", opens.c_str(), 1);
    {
        Engine engine;
        Player player(engine);
        player.setLibrary(&library);
        player.start(gapless->songs, 0);
        for (int i = 0; i < 400 && !(player.status().ended && player.position() == 1); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            player.update();
        }
        CHECK(player.position() == 1 && player.status().ended);
        CHECK(player.status().bitPerfect);
    }
    const std::string heard = slurp(dump), expected = slurp(work + "/expected.raw");
    CHECK(!expected.empty() && heard.compare(0, expected.size(), expected) == 0);
    CHECK(heard.find_first_not_of('\0', expected.size()) == std::string::npos);
    CHECK(slurp(opens) == "open\n");  // the device was never reopened
    std::cout << "gapless bytes compared: " << expected.size() << "\n";

    unsetenv("DOTPLAYER_DUMP");
    {
        Engine engine;
        Player player(engine);
        player.setLibrary(&library);
        std::vector<int> all;
        for (const Album& a : library.albums) all.insert(all.end(), a.songs.begin(), a.songs.end());
        player.start(all, 2);
        CHECK(player.position() == 2 && player.current() == &library.songs[size_t(all[2])]);
        player.toggleShuffle();
        CHECK(player.position() == 0 && player.current() == &library.songs[size_t(all[2])]);
        player.step(1);
        CHECK(player.position() == 1);
        player.setRepeat(Repeat::One);
        player.toggle();
        CHECK(!player.status().playing);
        player.toggle();
        CHECK(player.status().playing);
        player.seekBy(1e9);
        player.seekBy(-1e9);
        CHECK(player.status().position == 0);
        CHECK(engine.levels().size() == 1536);
    }
    {
        // A queue where no file opens must give up, not loop.
        Library broken;
        broken.songs.resize(3);
        for (Song& s : broken.songs) s.path = root + "/missing.flac";
        Engine engine;
        Player player(engine);
        player.setLibrary(&broken);
        player.start({0, 1, 2}, 0);
        CHECK(!player.error().empty() && !player.status().loaded);
    }
    {
        Settings settings(work + "/s/settings.txt");
        settings.set("folder", "/a=b c");
        CHECK(Settings(work + "/s/settings.txt").get("folder") == "/a=b c");
        settings.forget();
        CHECK(Settings(work + "/s/settings.txt").get("folder").empty());
    }
    std::cout << (failures ? "TESTS FAILED\n" : "all tests passed\n");
    return failures != 0;
}
