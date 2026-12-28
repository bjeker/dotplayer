#include "player.h"
#include <algorithm>

void Player::setLibrary(const Library* library) {
    engine_.pause();
    engine_.queue({}, -1);
    library_ = library;
    queue_.clear();
    index_ = -1;
    status_ = {};
    error_.clear();
}

const Song* Player::current() const {
    if (!library_ || index_ < 0 || index_ >= int(queue_.size())) return nullptr;
    return &library_->songs[size_t(queue_[size_t(index_)])];
}

void Player::start(const std::vector<int>& songs, int index) {
    if (songs.empty()) return;
    queue_ = songs;
    index_ = std::clamp(index, 0, int(songs.size()) - 1);
    if (shuffle_) shuffleQueue();
    playCurrent();
}

// Keeps the chosen song first and shuffles the rest.
void Player::shuffleQueue() {
    std::swap(queue_[0], queue_[size_t(index_)]);
    std::shuffle(queue_.begin() + 1, queue_.end(), random_);
    index_ = 0;
}

int Player::following() const {
    if (repeat_ == Repeat::One) return index_;
    if (index_ + 1 < size()) return index_ + 1;
    return repeat_ == Repeat::All ? 0 : -1;
}

void Player::queueFollowing() {
    if (!current()) return;
    const int next = following();
    if (next < 0) {
        engine_.queue({}, -1);
    } else {
        const int song = queue_[size_t(next)];
        engine_.queue(library_->songs[size_t(song)].path, song);
    }
}

// Loads the current song. Files that will not open are skipped, once around at most.
void Player::playCurrent() {
    error_.clear();
    for (int attempt = 0; attempt < size(); attempt++) {
        const Song* song = current();
        if (!song) return;
        const std::string error = engine_.open(song->path, queue_[size_t(index_)]);
        if (error.empty()) {
            status_ = engine_.status();
            changes_ = status_.changes;
            handledEnd_ = false;
            queueFollowing();
            return;
        }
        error_ = error;
        index_ = (index_ + 1) % size();
    }
    status_ = {};
}

void Player::update() {
    if (!current()) return;
    status_ = engine_.status();
    if (!status_.loaded) return;

    if (status_.changes != changes_) {  // the engine already started the next song
        changes_ = status_.changes;
        const int expected = following();
        if (expected >= 0 && queue_[size_t(expected)] == status_.track) {
            index_ = expected;
        } else {
            const auto found = std::find(queue_.begin(), queue_.end(), status_.track);
            if (found != queue_.end()) index_ = int(found - queue_.begin());
        }
        handledEnd_ = false;
        queueFollowing();
    }
    if (!status_.ended) {
        handledEnd_ = false;
    } else if (!handledEnd_) {  // nothing was queued, or the format changes
        handledEnd_ = true;
        const int next = following();
        if (next >= 0) {
            index_ = next;
            playCurrent();
        }
    }
}

void Player::step(int direction) {
    if (!current()) return;
    if (direction < 0 && status_.position > 3) {
        engine_.seek(0);
        return;
    }
    index_ = (index_ + direction + size()) % size();
    playCurrent();
}

void Player::toggle() {
    if (!current()) return;
    if (status_.playing) engine_.pause();
    else engine_.play();
    status_ = engine_.status();
}

void Player::seekBy(double seconds) {
    if (!current() || status_.duration <= 0) return;
    engine_.seek(std::clamp(status_.position + seconds, 0.0, status_.duration));
    status_ = engine_.status();
}

void Player::toggleShuffle() {
    shuffle_ = !shuffle_;
    if (shuffle_ && current()) shuffleQueue();
    queueFollowing();
}

void Player::cycleRepeat() {
    setRepeat(repeat_ == Repeat::Off ? Repeat::All : repeat_ == Repeat::All ? Repeat::One : Repeat::Off);
}

void Player::setRepeat(Repeat repeat) {
    repeat_ = repeat;
    queueFollowing();
}
