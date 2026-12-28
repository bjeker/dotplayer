// Actions, input and pieces shared by both screens.
#include "app.h"
#include <shobjidl.h>
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include "text.h"

namespace {

std::filesystem::path askForFolder(HWND owner) {
    std::filesystem::path result;
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, (void**)&dialog))) {
        return result;
    }
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    IShellItem* item = nullptr;
    if (SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResult(&item))) {
        PWSTR path = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            result = path;
            CoTaskMemFree(path);
        }
        item->Release();
    }
    dialog->Release();
    return result;
}

std::string count(size_t n, const char* word) {
    return std::to_string(n) + " " + word + (n == 1 ? "" : "S");
}

}  // namespace

App::App(HWND window, std::filesystem::path settingsFile) : window_(window), settings_(std::move(settingsFile)) {}

App::~App() { stopScan(); }

bool App::initialize() {
    if (!canvas_.initialize(window_) || !images_.initialize()) return false;
    player_.setShuffle(settings_.get("shuffle") == "on");
    const std::string repeat = settings_.get("repeat");
    player_.setRepeat(repeat == "all" ? Repeat::All : repeat == "one" ? Repeat::One : Repeat::Off);
    const std::string mode = settings_.get("visualizer");
    visualMode_ = mode == "1" ? 1 : mode == "2" ? 2 : 0;
    return true;
}

float App::dpi() const {
    using GetDpi = UINT(WINAPI*)(HWND);
    static const auto get = reinterpret_cast<GetDpi>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")));
    return get ? float(get(window_)) : 96.f;
}

void App::saveChoices() {
    settings_.set("shuffle", player_.shuffle() ? "on" : "off");
    settings_.set("repeat", player_.repeat() == Repeat::All ? "all" : player_.repeat() == Repeat::One ? "one" : "off");
    settings_.set("visualizer", std::to_string(visualMode_));
}

void App::chooseFolder() {
    const auto folder = askForFolder(window_);
    if (!folder.empty()) openFolder(folder);
}

void App::stopScan() {
    cancelScan_ = true;
    if (scanner_.joinable()) scanner_.join();
    cancelScan_ = false;
    std::lock_guard<std::mutex> lock(resultGuard_);
    result_.reset();
}

// Reads the folder on a second thread, so the window stays responsive.
void App::openFolder(const std::filesystem::path& folder) {
    std::error_code error;
    if (!std::filesystem::is_directory(folder, error)) {
        status_ = "That folder is not available";
        return;
    }
    stopScan();
    settings_.set("folder", toUtf8String(folder));
    scanned_ = 0;
    scanning_ = true;
    scanner_ = std::thread([this, folder] {
        auto library = std::make_unique<Library>(scanLibrary(folder, scanned_, cancelScan_));
        if (cancelScan_) return;
        {
            std::lock_guard<std::mutex> lock(resultGuard_);
            result_ = std::move(library);
        }
        PostMessageW(window_, kLibraryReady, 0, 0);
    });
}

void App::libraryReady() {
    std::unique_ptr<Library> library;
    {
        std::lock_guard<std::mutex> lock(resultGuard_);
        library = std::move(result_);
    }
    if (!library) return;
    scanning_ = false;
    player_.setLibrary(nullptr);
    images_.clear();
    library_ = std::move(*library);
    player_.setLibrary(&library_);
    openAlbum_ = openArtist_ = -1;
    nowPlaying_ = false;
    scroll_ = 0;
    status_ = library_.songs.empty() ? "No FLAC, WAV or MP3 files found there"
                                     : count(library_.albums.size(), "ALBUM") + " · " + count(library_.songs.size(), "TRACK") +
                                           " · " + std::to_string(library_.songsWithArt) + " WITH COVER ART";
    redraw();
}

void App::forget() {
    settings_.forget();
    status_ = "Saved data erased";
}

void App::tick() {
    const Status before = player_.status();
    player_.update();
    static unsigned ticks = 0;
    if (++ticks % 16 == 0 || before.exclusive != player_.status().exclusive) refreshVolume();
    const Status& now = player_.status();
    const bool moved = int(before.position * 4) != int(now.position * 4) || before.playing != now.playing ||
                       before.track != now.track;
    if (moved || scanning_ || (nowPlaying_ && visualizer_) || ticks % 16 == 0) {
        if (!IsIconic(window_)) redraw();
    }
}

void App::paint() {
    PAINTSTRUCT paintInfo;
    BeginPaint(window_, &paintInfo);
    RECT client;
    GetClientRect(window_, &client);
    const float scale = dpi() / 96.f;
    const float width = client.right / scale, height = client.bottom / scale;
    hits_.clear();
    canvas_.begin(width, height, dpi());
    if (canvas_.target()) {
        if (nowPlaying_ && player_.current()) drawNowPlaying(width, height);
        else drawLibrary(width, height);
        if (focus_ >= 0 && focus_ < int(hits_.size())) canvas_.outline(hits_[size_t(focus_)].area.inset(-3), 14, theme::accent, 2);
        if (!canvas_.end()) {  // graphics device lost: remake the bitmaps
            images_.clear();
            redraw();
        }
    }
    EndPaint(window_, &paintInfo);
}

void App::addHit(Rect area, std::function<void()> click, std::function<void(float)> drag) {
    hits_.push_back({area, std::move(click), std::move(drag)});
}

void App::mouseDown(float x, float y) {
    focus_ = -1;
    searching_ = false;
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {  // topmost first
        if (!it->area.contains(x, y)) continue;
        if (it->drag) {
            dragging_ = it->drag;
            dragArea_ = it->area;
            SetCapture(window_);
            mouseMove(x, y);
        } else if (it->click) {
            const auto action = it->click;  // the action may change the list of hits
            action();
        }
        break;
    }
    redraw();
}

void App::mouseMove(float x, float y) {
    mouseX_ = x;
    mouseY_ = y;
    if (dragging_) dragging_(std::clamp((x - dragArea_.x) / dragArea_.w, 0.f, 1.f));
    redraw();
}

void App::mouseUp() {
    dragging_ = nullptr;
    ReleaseCapture();
}

void App::wheel(float delta) {
    scroll_ -= delta;
    redraw();
}

void App::character(wchar_t value) {
    if (!searching_) return;
    if (value == L'\b') {
        while (!search_.empty() && (search_.back() & 0xC0) == 0x80) search_.pop_back();
        if (!search_.empty()) search_.pop_back();
    } else if (value >= 32 && value != 127 && !(value >= 0xD800 && value <= 0xDFFF) && search_.size() < 80) {
        char utf8[4];
        const int length = WideCharToMultiByte(CP_UTF8, 0, &value, 1, utf8, 4, nullptr, nullptr);
        search_.append(utf8, size_t(length));
    }
    openAlbum_ = openArtist_ = -1;
    scroll_ = 0;
    redraw();
}

void App::key(WPARAM key) {
    if (key == VK_TAB && !hits_.empty()) {
        const int step = (GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1;
        focus_ = (focus_ + step + int(hits_.size()) + (focus_ < 0 && step < 0)) % int(hits_.size());
    } else if (key == VK_RETURN && focus_ >= 0 && focus_ < int(hits_.size()) && hits_[size_t(focus_)].click) {
        const auto action = hits_[size_t(focus_)].click;
        action();
    } else if (key == VK_ESCAPE) {
        if (searching_) search_.clear(), searching_ = false;
        else if (nowPlaying_) nowPlaying_ = false;
        else openAlbum_ = openArtist_ = -1;
        focus_ = -1;
    } else if (!searching_) {
        if (key == VK_SPACE) player_.toggle();
        if (key == VK_LEFT) player_.seekBy(-5);
        if (key == VK_RIGHT) player_.seekBy(5);
        if (key == 'J') player_.seekBy(-10);
        if (key == 'L') player_.seekBy(10);
        if (key == 'M' && volume_.available) toggleMute();
        if (key == VK_PRIOR) scroll_ -= 400;
        if (key == VK_NEXT) scroll_ += 400;
    }
    redraw();
}

void App::mediaKey(int id) {
    if (id == 1) player_.toggle();
    if (id == 2) player_.step(1);
    if (id == 3) player_.step(-1);
    if (id == 4 && player_.status().playing) player_.toggle();
    redraw();
}

void App::drawCover(const Art& art, const std::string& name, Rect area, float radius) {
    const Cover& cover = images_.get(art, canvas_.target());
    if (cover.image) {
        canvas_.bitmap(cover.image, area, radius);
        return;
    }
    // A dot pattern. The same name always gives the same art.
    uint32_t hash = 2166136261u;
    for (unsigned char c : name) hash = (hash ^ c) * 16777619u;
    static const Color colors[][2] = {{rgb(0x1f1e1d), rgb(0xf1eee6)}, {rgb(0xd97757), rgb(0xfaf9f5)},
                                      {rgb(0xe8e4da), rgb(0x1f1e1d)}, {rgb(0xd71921), rgb(0xf1eee6)},
                                      {rgb(0x5f6b57), rgb(0xf1eee6)}};
    const auto& pair = colors[hash % 5];
    canvas_.rounded(area, radius, pair[0]);
    const int cells = area.w < 80 ? 6 : 14;
    const float cell = area.w * .88f / cells;
    const float centerX = float((hash >> 3) % cells), centerY = float((hash >> 7) % cells);
    const float ripple = .7f + float((hash >> 11) % 10) / 10;
    for (int column = 0; column < cells; column++) {
        for (int row = 0; row < cells; row++) {
            const float distance = std::hypot(column - centerX, row - centerY);
            const float size = .07f + .3f * (.5f + .5f * std::cos(distance * ripple));
            canvas_.circle(area.x + area.w * .06f + (column + .5f) * cell, area.y + area.h * .06f + (row + .5f) * cell,
                           cell * size, pair[1]);
        }
    }
}

float App::pillWidth(const std::string& label) { return canvas_.textWidth(label, Font::Body) + 34; }

void App::drawPill(Rect area, const std::string& label, bool filled, std::function<void()> click) {
    const float radius = area.h / 2;
    if (filled) canvas_.rounded(area, radius, theme::ink);
    else {
        if (hovering(area)) canvas_.rounded(area, radius, theme::line);
        canvas_.outline(area, radius, theme::line);
    }
    canvas_.text(label, area, Font::Body, filled ? theme::bg : theme::ink, Align::Center);
    addHit(area, std::move(click));
}

// Icons on a 24x24 grid, matching the web version's shapes.
void App::drawIcon(const char* name, float x, float y, float size, Color color) {
    const auto shape = [&](std::initializer_list<float> values) {
        std::vector<D2D1_POINT_2F> points;
        for (auto it = values.begin(); it != values.end(); it += 2) {
            points.push_back(D2D1::Point2F(x + (it[0] - 12) * size / 24, y + (it[1] - 12) * size / 24));
        }
        canvas_.polygon(points, color);
    };
    const std::string icon = name;
    if (icon == "play") shape({7, 4, 20, 12, 7, 20});
    if (icon == "pause") shape({6, 4, 10, 4, 10, 20, 6, 20}), shape({14, 4, 18, 4, 18, 20, 14, 20});
    if (icon == "next") shape({5, 5, 15, 12, 5, 19}), shape({16, 5, 19, 5, 19, 19, 16, 19});
    if (icon == "previous") shape({19, 5, 9, 12, 19, 19}), shape({5, 5, 8, 5, 8, 19, 5, 19});
    if (icon == "shuffle") {
        shape({16, 3, 21, 7, 16, 11, 16, 8, 14, 8, 7, 18, 3, 18, 3, 16, 6, 16, 13, 6, 16, 6});
        shape({3, 6, 7, 6, 9.5f, 9.5f, 8.3f, 11.3f, 6, 8, 3, 8});
        shape({13.7f, 12.7f, 15, 16, 16, 16, 16, 13, 21, 17, 16, 21, 16, 18, 14, 18, 12.5f, 14.5f});
    }
    if (icon == "repeat") {
        shape({5, 6, 17, 6, 17, 3, 21, 7, 17, 11, 17, 8, 7, 8, 7, 12, 5, 12});
        shape({19, 18, 7, 18, 7, 21, 3, 17, 7, 13, 7, 16, 17, 16, 17, 12, 19, 12});
    }
    if (icon == "volume" || icon == "muted") {
        shape({3, 9, 7, 9, 12, 4, 12, 20, 7, 15, 3, 15});
        if (icon == "volume") {
            shape({15, 8, 17, 9.5f, 18, 12, 17, 14.5f, 15, 16, 15.8f, 12});
            shape({18, 5, 21, 8, 22, 12, 21, 16, 18, 19, 19.5f, 12});
        } else {
            shape({15, 9, 16.5f, 8, 22, 14, 20.5f, 15}), shape({20.5f, 8, 22, 9, 16.5f, 15, 15, 14});
        }
    }
}
