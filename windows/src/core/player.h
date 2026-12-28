// The play queue: order, shuffle, repeat, gapless hand-over and skipping bad files.
#pragma once
#include <random>
#include <string>
#include <vector>
#include "engine.h"
#include "library.h"

enum class Repeat { Off, All, One };

class Player {
public:
    explicit Player(Engine& engine) : engine_(engine) {}

    void setLibrary(const Library* library);
    void start(const std::vector<int>& songs, int index);
    void step(int direction);  // -1 previous, +1 next
    void toggle();
    void seekBy(double seconds);
    void toggleShuffle();
    void setShuffle(bool on) { shuffle_ = on; }
    void cycleRepeat();
    void setRepeat(Repeat repeat);
    // Call regularly: notices gapless moves and finished songs.
    void update();

    const Song* current() const;
    const Status& status() const { return status_; }
    const std::string& error() const { return error_; }
    bool shuffle() const { return shuffle_; }
    Repeat repeat() const { return repeat_; }
    int position() const { return index_; }
    int size() const { return int(queue_.size()); }

private:
    int following() const;  // queue index that plays next, or -1
    void playCurrent();
    void queueFollowing();
    void shuffleQueue();

    Engine& engine_;
    const Library* library_ = nullptr;
    std::vector<int> queue_;
    int index_ = -1;
    bool shuffle_ = false;
    Repeat repeat_ = Repeat::Off;
    unsigned changes_ = 0;
    bool handledEnd_ = false;
    Status status_;
    std::string error_;
    std::mt19937 random_{std::random_device{}()};
};
