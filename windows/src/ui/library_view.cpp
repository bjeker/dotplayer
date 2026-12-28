// The Music Center, albums, songs and artists.
#include <algorithm>
#include <cmath>
#include "app.h"
#include "text.h"

namespace {

std::string plural(size_t n, const char* word) { return std::to_string(n) + " " + word + (n == 1 ? "" : "s"); }

std::string initial(const std::string& name) {
    size_t length = name.empty() ? 0 : 1;
    while (length < name.size() && (name[length] & 0xC0) == 0x80) length++;
    std::string first = name.substr(0, length);
    if (first.size() == 1) first[0] = char(std::toupper(static_cast<unsigned char>(first[0])));
    return first;
}

}  // namespace

void App::drawLibrary(float width, float height) {
    const float columnWidth = std::min(width - 36, 944.f);
    const Rect column{(width - columnWidth) / 2, 0, columnWidth, height};
    const float footer = player_.current() ? 96.f : 20.f;
    scroll_ = std::clamp(scroll_, 0.f, std::max(0.f, contentHeight_ - height));

    float y = drawHeader(column, 20 - scroll_);
    if (library_.songs.empty()) {
        canvas_.text("Choose a folder and your covers will fill this space.", {column.x, y + 20, column.w, 60}, Font::Serif,
                     theme::mute, Align::Center, true);
        y += 90;
    } else {
        y = drawTools(column, y);
        const std::string query = lowerAscii(search_);
        const auto matches = [&](const std::string& text) { return lowerAscii(text).find(query) != std::string::npos; };
        if (openAlbum_ >= 0 && openAlbum_ < int(library_.albums.size())) {
            y = drawAlbumPage(column, y);
        } else if (openArtist_ >= 0 && openArtist_ < int(library_.artists.size())) {
            y = drawArtistPage(column, y);
        } else if (tab_ == Tab::Albums) {
            std::vector<int> shown;
            for (size_t i = 0; i < library_.albums.size(); i++) {
                if (matches(library_.albums[i].name + " " + library_.albums[i].artist)) shown.push_back(int(i));
            }
            y = drawAlbumGrid(column, y, shown);
        } else if (tab_ == Tab::Songs) {
            std::vector<int> shown;
            for (const Album& album : library_.albums) {
                for (int i : album.songs) {
                    const Song& song = library_.songs[size_t(i)];
                    if (matches(song.title + " " + song.artist + " " + song.album)) shown.push_back(i);
                }
            }
            y = drawSongRows(column, y, shown);
        } else {
            y = drawArtists(column, y);
        }
    }
    contentHeight_ = y + scroll_ + footer;
    if (player_.current()) drawMiniPlayer(width, height);
}

float App::drawHeader(Rect column, float y) {
    const bool hasSaved = !settings_.get("folder").empty();
    struct Button {
        std::string label;
        bool main;
        std::function<void()> action;
    };
    std::vector<Button> buttons = {{"Select music folder", true, [this] { chooseFolder(); }}};
    if (hasSaved) {
        buttons.push_back({"Reopen last folder", false,
                           [this] { openFolder(std::filesystem::u8path(settings_.get("folder"))); }});
        buttons.push_back({"Forget saved data", false, [this] { forget(); }});
    }
    const float inner = column.w - 40;
    float rowsHeight = 42, x = 0;
    for (const Button& button : buttons) {
        const float w = pillWidth(button.label);
        if (x + w > inner && x > 0) x = 0, rowsHeight += 50;
        x += w + 8;
    }

    const float logoHeight = std::min(inner, 420.f) / 53 * 7;
    const Rect card{column.x, y, column.w, 20 + 18 + 14 + logoHeight + 14 + 18 + 12 + rowsHeight + 20};
    canvas_.rounded(card, 28, theme::card);
    canvas_.outline(card, 28, theme::line);
    float top = y + 20;
    canvas_.text("MUSIC CENTER", {card.x + 20, top, inner, 18}, Font::Label, theme::mute);
    canvas_.circle(card.right() - 25, top + 9, 4.5f, theme::red);
    top += 32;
    canvas_.dotText("DOTPLAYER", card.x + 20, top, logoHeight, theme::ink);
    top += logoHeight + 14;
    const std::string status = scanning_ ? "READING " + std::to_string(scanned_.load()) + " SONGS" : status_;
    canvas_.text(status, {card.x + 20, top, inner, 18}, Font::Label, theme::mute);
    top += 30;
    x = 0;
    for (const Button& button : buttons) {
        const float w = pillWidth(button.label);
        if (x + w > inner && x > 0) x = 0, top += 50;
        drawPill({card.x + 20 + x, top, w, 42}, button.label, button.main, button.action);
        x += w + 8;
    }
    return card.bottom() + 24;
}

float App::drawTools(Rect column, float y) {
    float x = column.x;
    const std::pair<const char*, Tab> tabs[] = {{"Albums", Tab::Albums}, {"Songs", Tab::Songs}, {"Artists", Tab::Artists}};
    for (const auto& [label, tab] : tabs) {
        const float w = pillWidth(label);
        drawPill({x, y, w, 42}, label, tab_ == tab, [this, tab = tab] {
            tab_ = tab;
            openAlbum_ = openArtist_ = -1;
            scroll_ = 0;
        });
        x += w + 8;
    }
    Rect box{x, y, column.right() - x, 42};
    if (box.w < 140) {
        y += 50;
        box = {column.x, y, column.w, 42};
    }
    canvas_.rounded(box, 21, theme::card);
    canvas_.outline(box, 21, searching_ ? theme::accent : theme::line, searching_ ? 2.f : 1.f);
    const std::string shown = search_.empty() && !searching_ ? "Search" : search_ + (searching_ ? "|" : "");
    canvas_.text(shown, {box.x + 17, box.y, box.w - 34, box.h}, Font::Body, search_.empty() ? theme::mute : theme::ink);
    addHit(box, [this] { searching_ = true; });
    return y + 60;
}

float App::drawAlbumGrid(Rect column, float y, const std::vector<int>& albums) {
    const int columns = std::max(1, int((column.w + 16) / 166));
    const float cell = (column.w - 16 * (columns - 1)) / columns;
    const float rowHeight = cell + 70;
    for (size_t i = 0; i < albums.size(); i++) {
        const float x = column.x + float(i % size_t(columns)) * (cell + 16);
        const float top = y + float(i / size_t(columns)) * rowHeight;
        if (top + rowHeight < 0 || top > column.h) continue;  // off screen
        const int index = albums[i];
        const Album& album = library_.albums[size_t(index)];
        const Rect area{x, top, cell, cell + 48};
        const float lift = hovering(area) ? 4.f : 0.f;
        drawCover(album.art, album.key, {x, top - lift, cell, cell}, 18);
        canvas_.text(album.name, {x, top + cell + 8, cell, 22}, Font::Serif, theme::ink);
        canvas_.text(album.artist, {x, top + cell + 30, cell, 18}, Font::Small, theme::mute);
        addHit(area, [this, index] {
            openAlbum_ = index;
            scroll_ = 0;
        });
    }
    if (albums.empty()) canvas_.text("Nothing matches that search.", {column.x, y, column.w, 60}, Font::Body, theme::mute, Align::Center);
    return y + std::ceil(float(albums.size()) / columns) * rowHeight;
}

float App::drawSongRows(Rect column, float y, const std::vector<int>& songs) {
    const auto queue = std::make_shared<std::vector<int>>(songs);
    for (size_t i = 0; i < songs.size(); i++) {
        const float top = y + float(i) * 63;
        if (top + 63 < 0 || top > column.h) continue;
        const Song& song = library_.songs[size_t(songs[i])];
        const Rect row{column.x, top, column.w, 62};
        if (hovering(row)) canvas_.rounded(row, 10, theme::line);
        drawCover(song.art, song.album, {column.x + 4, top + 9, 44, 44}, 9);
        const bool current = player_.current() == &song;
        canvas_.text(song.title, {column.x + 60, top + 10, column.w - 64, 22}, Font::Bold, current ? theme::accent : theme::ink);
        canvas_.text(song.artist, {column.x + 60, top + 33, column.w - 64, 18}, Font::Small, theme::mute);
        for (float x = column.x; x < column.right(); x += 7) canvas_.rounded({x, top + 62, 3, 1}, 0, theme::line);
        addHit(row, [this, queue, i] { player_.start(*queue, int(i)); });
    }
    if (songs.empty()) canvas_.text("Nothing matches that search.", {column.x, y, column.w, 60}, Font::Body, theme::mute, Align::Center);
    return y + float(songs.size()) * 63;
}

float App::drawArtists(Rect column, float y) {
    const std::string query = lowerAscii(search_);
    const int columns = std::max(1, int((column.w + 12) / 202));
    const float cell = (column.w - 12 * (columns - 1)) / columns;
    size_t shown = 0;
    for (size_t i = 0; i < library_.artists.size(); i++) {
        const Artist& artist = library_.artists[i];
        if (lowerAscii(artist.name).find(query) == std::string::npos) continue;
        const Rect card{column.x + float(shown % size_t(columns)) * (cell + 12), y + float(shown / size_t(columns)) * 86, cell, 74};
        shown++;
        if (card.bottom() < 0 || card.y > column.h) continue;
        canvas_.rounded(card, 16, theme::card);
        canvas_.outline(card, 16, hovering(card) ? theme::accent : theme::line);
        canvas_.circle(card.x + 36, card.y + 37, 24, theme::line);
        canvas_.text(initial(artist.name), {card.x + 12, card.y + 13, 48, 48}, Font::Serif, theme::accent, Align::Center);
        canvas_.text(artist.name, {card.x + 72, card.y + 15, card.w - 84, 22}, Font::Bold, theme::ink);
        canvas_.text(plural(artist.albums.size(), "album") + " · " + plural(artist.songs.size(), "track"),
                     {card.x + 72, card.y + 40, card.w - 84, 18}, Font::Small, theme::mute);
        addHit(card, [this, i] {
            openArtist_ = int(i);
            scroll_ = 0;
        });
    }
    if (!shown) canvas_.text("Nothing matches that search.", {column.x, y, column.w, 60}, Font::Body, theme::mute, Align::Center);
    return y + float((shown + size_t(columns) - 1) / size_t(columns)) * 86;
}

// "Play" and "Shuffle" side by side.
float App::playButtons(Rect area, const char* label, const std::vector<int>& songs) {
    const float first = pillWidth(label);
    drawPill({area.x, area.y, first, 42}, label, true, [this, songs] {
        player_.setShuffle(false);
        player_.start(songs, 0);
        saveChoices();
    });
    drawPill({area.x + first + 8, area.y, pillWidth("Shuffle"), 42}, "Shuffle", false, [this, songs] {
        player_.setShuffle(true);
        player_.start(songs, int(GetTickCount() % unsigned(songs.size())));
        saveChoices();
    });
    return area.y + 42;
}

float App::drawAlbumPage(Rect column, float y) {
    const Album& album = library_.albums[size_t(openAlbum_)];
    drawPill({column.x, y, pillWidth("Back"), 42}, "Back", false, [this] {
        openAlbum_ = -1;
        scroll_ = 0;
    });
    y += 56;
    const float art = std::min(column.w * .4f, 240.f);
    const float left = column.x + art + 16;
    drawCover(album.art, album.key, {column.x, y, art, art}, 20);
    canvas_.text(album.name, {left, y + art - 108, column.right() - left, 34}, Font::SerifLarge, theme::ink);
    canvas_.text(album.artist, {left, y + art - 72, column.right() - left, 18}, Font::Label, theme::mute);
    playButtons({left, y + art - 42, column.right() - left, 42}, "Play album", album.songs);
    return drawSongRows(column, y + art + 14, album.songs);
}

float App::drawArtistPage(Rect column, float y) {
    const Artist& artist = library_.artists[size_t(openArtist_)];
    drawPill({column.x, y, pillWidth("Back to artists"), 42}, "Back to artists", false, [this] {
        openArtist_ = -1;
        scroll_ = 0;
    });
    y += 58;
    const float left = column.x + 88;
    canvas_.circle(column.x + 36, y + 56, 36, theme::line);
    canvas_.text(initial(artist.name), {column.x, y + 20, 72, 72}, Font::SerifLarge, theme::accent, Align::Center);
    canvas_.text(artist.name, {left, y, column.right() - left, 36}, Font::SerifLarge, theme::ink);
    canvas_.text(plural(artist.albums.size(), "album") + " · " + plural(artist.songs.size(), "track"),
                 {left, y + 38, column.right() - left, 18}, Font::Label, theme::mute);
    playButtons({left, y + 66, column.right() - left, 42}, "Play artist", artist.songs);
    return drawAlbumGrid(column, y + 130, artist.albums);
}

void App::drawMiniPlayer(float width, float height) {
    const Song& song = *player_.current();
    const float w = std::min(width - 20, 700.f);
    const Rect bar{(width - w) / 2, height - 78, w, 68};
    canvas_.rounded(bar, 22, theme::card);
    canvas_.outline(bar, 22, theme::line);
    addHit(bar, [this] { nowPlaying_ = true; });
    drawCover(song.art, song.album, {bar.x + 8, bar.y + 8, 52, 52}, 14);
    canvas_.text(song.title, {bar.x + 70, bar.y + 12, bar.w - 180, 22}, Font::Bold, theme::ink);
    canvas_.text(player_.error().empty() ? song.artist : player_.error(), {bar.x + 70, bar.y + 36, bar.w - 180, 20}, Font::Small,
                 theme::mute);
    drawIcon(player_.status().playing ? "pause" : "play", bar.right() - 79, bar.y + 34, 22, theme::ink);
    addHit({bar.right() - 102, bar.y + 11, 46, 46}, [this] { player_.toggle(); });
    drawIcon("next", bar.right() - 31, bar.y + 34, 22, theme::ink);
    addHit({bar.right() - 54, bar.y + 11, 46, 46}, [this] { player_.step(1); });
}
