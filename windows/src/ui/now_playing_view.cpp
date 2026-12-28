// The large cover, signal details, controls and visualizer.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "app.h"

namespace {

std::string clockText(double seconds) {
    const int total = std::max(0, int(seconds));
    char text[16];
    std::snprintf(text, sizeof text, "%d:%02d", total / 60, total % 60);
    return text;
}

std::string signalText(const Status& s) {
    if (!s.problem.empty()) return s.problem;
    if (!s.loaded) return "";
    char rate[24];
    std::snprintf(rate, sizeof rate, "%g kHz", s.rate / 1000.0);
    const std::string source = s.type == "MP3" ? "MP3 (lossy)" : s.type + " " + std::to_string(s.bits) + "-bit";
    return source + " · " + rate + " · " + (s.exclusive ? "Exclusive" : "Shared (Windows mixer)") + " · " +
           (s.bitPerfect ? "Bit-perfect" : "Not bit-perfect") + " · " + s.device;
}

}  // namespace

void App::drawNowPlaying(float width, float height) {
    const Song& song = *player_.current();
    const Status& status = player_.status();
    const Cover& cover = images_.get(song.art, canvas_.target());
    if (cover.blur) canvas_.bitmap(cover.blur, {0, 0, width, height}, 0, .28f);

    const float w = std::min(width - 44, 440.f);
    const float x = (width - w) / 2;
    const float art = std::max(120.f, std::min(w, height - 400));
    float y = 14;

    drawPill({x, y, pillWidth("Close"), 42}, "Close", false, [this] { nowPlaying_ = false; });
    canvas_.text(std::to_string(player_.position() + 1) + " / " + std::to_string(player_.size()), {x, y, w, 42}, Font::Label,
                 theme::mute, Align::Center);
    const float visualizeWidth = pillWidth("Visualize");
    drawPill({x + w - visualizeWidth, y, visualizeWidth, 42}, "Visualize", visualizer_,
             [this] { visualizer_ = !visualizer_; });
    y += 54;

    const Rect stage{(width - art) / 2, y, art, art};
    if (visualizer_) drawVisualizer(stage, cover);
    else drawCover(song.art, song.album, stage, 28);
    y += art + 16;

    canvas_.text(song.title, {x, y, w, 34}, Font::SerifLarge, theme::ink);
    canvas_.text(song.artist + " · " + song.album, {x, y + 36, w, 18}, Font::Label, theme::mute);
    canvas_.text(signalText(status), {x, y + 56, w, 34}, Font::Label, status.bitPerfect ? theme::accent : theme::mute,
                 Align::Left, true);
    y += 96;

    // Dotted progress bar.
    const float fraction = status.duration > 0 ? float(std::min(1.0, status.position / status.duration)) : 0.f;
    for (float dx = 5; dx < w; dx += 10) {
        const bool played = dx <= w * fraction;
        canvas_.circle(x + dx, y + 8, played ? 3.5f : 1.5f, played ? theme::accent : theme::mute);
    }
    addHit({x, y - 6, w, 28}, nullptr, [this](float to) {
        const double duration = player_.status().duration;
        if (duration > 0) player_.seekBy(to * duration - player_.status().position);
    });
    y += 24;
    canvas_.dotText(clockText(status.position), x, y, 18, theme::ink);
    const std::string total = clockText(status.duration);
    canvas_.dotText(total, x + w - Canvas::dotTextWidth(total, 18), y, 18, theme::ink);
    y += 34;

    // Shuffle, previous, play, next, repeat.
    const float middle = y + 38;
    const float centers[] = {x + 23, x + w * .27f, x + w / 2, x + w * .73f, x + w - 23};
    const auto button = [&](float cx, const char* icon, bool on, std::function<void()> action) {
        const Rect area{cx - 23, middle - 23, 46, 46};
        if (hovering(area)) canvas_.rounded(area, 23, theme::line);
        if (on) canvas_.outline(area, 23, theme::accent);
        drawIcon(icon, cx, middle, 22, on ? theme::accent : theme::ink);
        addHit(area, std::move(action));
    };
    button(centers[0], "shuffle", player_.shuffle(), [this] { player_.toggleShuffle(), saveChoices(); });
    button(centers[1], "previous", false, [this] { player_.step(-1); });
    canvas_.circle(centers[2], middle, 38, theme::ink);
    drawIcon(status.playing ? "pause" : "play", centers[2], middle, 26, theme::bg);
    addHit({centers[2] - 38, middle - 38, 76, 76}, [this] { player_.toggle(); });
    button(centers[3], "next", false, [this] { player_.step(1); });
    button(centers[4], "repeat", player_.repeat() != Repeat::Off, [this] { player_.cycleRepeat(), saveChoices(); });
    if (player_.repeat() == Repeat::One) canvas_.text("1", {centers[4] - 8, middle - 8, 16, 16}, Font::Label, theme::accent, Align::Center);
    y += 82;

    // Volume of the DAC itself. Samples are never scaled.
    const Color tone = volume_.available ? theme::ink : theme::line;
    drawIcon(volume_.muted ? "muted" : "volume", x + 23, y + 16, 22, tone);
    const Rect slider{x + 58, y + 6, w - 58, 20};
    canvas_.rounded({slider.x, y + 14, slider.w, 4}, 2, theme::line);
    if (volume_.available) {
        canvas_.rounded({slider.x, y + 14, slider.w * volume_.level, 4}, 2, theme::accent);
        canvas_.circle(slider.x + slider.w * volume_.level, y + 16, 7, theme::accent);
        addHit({x, y, 46, 32}, [this] { toggleMute(); });
        addHit(slider, nullptr, [this](float level) { changeVolume(level); });
    }
    canvas_.text(!volume_.available ? "USE YOUR DAC OR AMP FOR VOLUME"
                 : sharedMode()     ? "WINDOWS DEVICE VOLUME"
                                    : "DAC VOLUME · AUDIO STAYS UNTOUCHED",
                 {x, y + 34, w, 18}, Font::Label, theme::mute, Align::Center);
}

// Three dot styles, tinted from the cover. Tap to change.
void App::drawVisualizer(Rect area, const Cover& cover) {
    canvas_.rounded(area, 28, rgb(0x0a0a09));
    canvas_.outline(area, 28, theme::line);
    canvas_.pushClip(area);
    const std::string data = engine_.levels();  // 512 frequency bytes, then 1024 waveform bytes
    const bool playing = player_.status().playing;
    bars_.resize(512);
    for (size_t i = 0; i < 512; i++) {
        const float value = playing && i < data.size() ? static_cast<unsigned char>(data[i]) / 255.f : 0.f;
        bars_[i] = bars_[i] * .7f + value * .3f;
    }
    const auto level = [&](float position) { return bars_[std::min(511, int(2 + std::pow(position, 1.7f) * 230))]; };
    const Color tint = cover.hasTint ? Color{cover.tint.r, cover.tint.g, cover.tint.b, 1} : theme::accent;
    const float size = area.w;
    const float cx = area.x + size / 2, cy = area.y + size / 2;

    if (visualMode_ == 0) {  // Matrix
        const int columns = 18;
        const float gap = size / (columns + 1);
        for (int column = 0; column < columns; column++) {
            const int lit = int(std::lround(level(float(column) / columns) * columns));
            for (int row = 0; row < columns; row++) {
                Color color = row < lit ? (row < lit - 1 ? tint : theme::ink) : theme::dot;
                canvas_.circle(area.x + gap * (column + 1), area.bottom() - gap * (row + 1), gap * (row < lit ? .34f : .11f), color);
            }
        }
    } else if (visualMode_ == 1) {  // Orbit
        if (playing) spin_ += .012f;
        for (int i = 0; i < 64; i++) {
            const int mirrored = i < 32 ? i : 63 - i;
            const int length = int(std::lround(level(mirrored / 32.f) * 8));
            const float angle = i / 64.f * 6.2832f + spin_ - 1.5708f;
            for (int j = 0; j <= length; j++) {
                const float distance = size * (.27f + j * .025f);
                Color color = j ? tint : theme::ink;
                color.a = 1 - j * .07f;
                canvas_.circle(cx + std::cos(angle) * distance, cy + std::sin(angle) * distance, size * .0085f, color);
            }
        }
        const float radius = size * (.17f + level(.02f) * .05f);
        if (cover.image) canvas_.bitmap(cover.image, {cx - radius, cy - radius, radius * 2, radius * 2}, radius);
        canvas_.circle(cx, cy, size * .018f, rgb(0x0a0a09));
        canvas_.circle(cx, cy, size * .008f, theme::red);
    } else {  // Wave
        const float gap = size / 48;
        for (int i = 0; i < 48; i++) {
            const size_t at = 512 + size_t(i) * 16;
            const float value = playing && at < data.size() ? (static_cast<unsigned char>(data[at]) - 128) / 128.f : 0.f;
            const float x = area.x + gap * (i + .5f), y = cy + value * size * .45f;
            Color faint = tint;
            faint.a = .35f;
            for (int j = 0; j < int(std::fabs(y - cy) / gap); j++) {
                canvas_.circle(x, cy + (value > 0 ? 1 : -1) * j * gap, gap * .2f, faint);
            }
            canvas_.circle(x, y, gap * .38f, theme::ink);
        }
    }
    const char* names[] = {"MATRIX", "ORBIT", "WAVE"};
    canvas_.text(std::string(names[visualMode_]) + " · CLICK TO CHANGE", {area.x + 18, area.y + 12, size - 36, 18}, Font::Label,
                 theme::mute);
    canvas_.popClip();
    addHit(area, [this] {
        visualMode_ = (visualMode_ + 1) % 3;
        saveChoices();
    });
}
