// Stand-in sound card for tests: runs in real time and records what it receives.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
#include "output.h"
#include "pcm.h"

namespace {

class TestOutput : public Output {
public:
    ~TestOutput() override { close(); }
    bool open(unsigned rate, unsigned channels, int sourceBits, Fill fill) override {
        close();
        rate_ = rate;
        channels_ = channels;
        layout_ = layoutsFor(sourceBits).front();
        fill_ = std::move(fill);
        if (const char* log = std::getenv("DOTPLAYER_OPENS")) append(log, "open\n", 5);
        return true;
    }
    void start() override {
        if (running_) return;
        running_ = true;
        thread_ = std::thread([this] {
            const uint32_t frames = rate_ / 50;
            std::vector<int32_t> samples(size_t(frames) * channels_);
            std::vector<uint8_t> bytes(samples.size() * layout_.container / 8);
            while (running_) {
                fill_(samples.data(), frames);
                pack(samples.data(), bytes.data(), samples.size(), layout_.container);
                if (const char* dump = std::getenv("DOTPLAYER_DUMP")) append(dump, bytes.data(), bytes.size());
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
        });
    }
    void stop() override {
        running_ = false;
        if (thread_.joinable()) thread_.join();
    }
    void close() override { stop(); }
    bool running() const override { return running_; }
    bool failed() const override { return false; }
    bool exclusive() const override { return true; }
    int validBits() const override { return layout_.valid; }
    std::string deviceName() const override { return "Test output"; }

private:
    static void append(const char* path, const void* data, size_t size) {
        if (FILE* file = std::fopen(path, "ab")) {
            std::fwrite(data, 1, size, file);
            std::fclose(file);
        }
    }
    unsigned rate_ = 0, channels_ = 0;
    SampleLayout layout_{0, 0};
    Fill fill_;
    std::thread thread_;
    std::atomic<bool> running_{false};
};

}  // namespace

std::unique_ptr<Output> makeOutput() { return std::make_unique<TestOutput>(); }
