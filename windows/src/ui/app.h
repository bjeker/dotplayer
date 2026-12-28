// The interface. Each frame draws the screen and records what can be clicked.
#pragma once
#include <windows.h>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "canvas.h"
#include "engine.h"
#include "images.h"
#include "library.h"
#include "player.h"
#include "settings.h"
#include "volume.h"

enum class Tab { Albums, Songs, Artists };

struct Hit {
    Rect area;
    std::function<void()> click;
    std::function<void(float)> drag;  // sliders: position 0..1, while held
};

class App {
public:
    explicit App(HWND window, std::filesystem::path settingsFile);
    ~App();
    bool initialize();

    void paint();
    void tick();
    void mouseDown(float x, float y);
    void mouseMove(float x, float y);
    void mouseUp();
    void wheel(float delta);
    void key(WPARAM key);
    void character(wchar_t value);
    void mediaKey(int id);
    void libraryReady();

    static constexpr UINT kLibraryReady = WM_APP + 1;

private:
    // start-up and library
    void chooseFolder();
    void openFolder(const std::filesystem::path& folder);
    void forget();
    void saveChoices();
    void stopScan();

    // drawing: library_view.cpp
    void drawLibrary(float width, float height);
    float drawHeader(Rect column, float y);
    float drawTools(Rect column, float y);
    float drawAlbumGrid(Rect column, float y, const std::vector<int>& albums);
    float drawSongRows(Rect column, float y, const std::vector<int>& songs);
    float drawArtists(Rect column, float y);
    float drawAlbumPage(Rect column, float y);
    float drawArtistPage(Rect column, float y);
    void drawMiniPlayer(float width, float height);
    float playButtons(Rect area, const char* label, const std::vector<int>& songs);

    // drawing: now_playing_view.cpp
    void drawNowPlaying(float width, float height);
    void drawVisualizer(Rect area, const Cover& cover);

    // volume (app.cpp)
    bool sharedMode() const { return player_.status().loaded && !player_.status().exclusive; }
    void refreshVolume() { volume_ = readVolume(sharedMode()); }
    void toggleMute() { setMuted(!volume_.muted, sharedMode()), refreshVolume(); }
    void changeVolume(float level) { setVolume(level, sharedMode()), refreshVolume(); }

    // shared pieces
    void drawCover(const Art& art, const std::string& name, Rect area, float radius);
    void drawPill(Rect area, const std::string& label, bool filled, std::function<void()> click);
    float pillWidth(const std::string& label);
    void addHit(Rect area, std::function<void()> click, std::function<void(float)> drag = nullptr);
    void drawIcon(const char* name, float x, float y, float size, Color color);
    bool hovering(Rect area) const { return area.contains(mouseX_, mouseY_); }
    void redraw() { InvalidateRect(window_, nullptr, FALSE); }
    float dpi() const;

    HWND window_;
    Canvas canvas_;
    Images images_;
    Engine engine_;
    Player player_{engine_};
    Settings settings_;
    Library library_;
    Volume volume_;

    // what is on screen
    Tab tab_ = Tab::Albums;
    int openAlbum_ = -1, openArtist_ = -1;
    std::string search_;
    bool searching_ = false, nowPlaying_ = false, visualizer_ = false;
    int visualMode_ = 0;
    float scroll_ = 0, contentHeight_ = 0;
    float mouseX_ = -1, mouseY_ = -1;
    std::vector<Hit> hits_;
    std::function<void(float)> dragging_;
    Rect dragArea_;
    int focus_ = -1;  // keyboard focus, an index into hits_
    std::vector<float> bars_;
    float spin_ = 0;

    // folder scanning
    std::thread scanner_;
    std::mutex resultGuard_;
    std::unique_ptr<Library> result_;  // handed from the scanner to the window
    std::atomic<int> scanned_{0};
    std::atomic<bool> cancelScan_{false};
    bool scanning_ = false;
    std::string status_ = "No folder selected";
};
