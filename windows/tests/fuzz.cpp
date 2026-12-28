// Feeds damaged files to the tag reader and the decoders. Build with sanitizers.
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>
#include "tags.h"
#include "track.h"

int main(int argc, char** argv) {
    std::mt19937 random(1234);
    std::vector<std::string> seeds;
    for (int i = 3; i < argc; i++) {
        std::ifstream in(argv[i], std::ios::binary);
        seeds.emplace_back(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const int rounds = std::stoi(argv[1]);
    const std::string target = std::string(argv[2]) + "/case.bin";
    std::vector<int32_t> samples(4096 * 8);
    for (int round = 0; round < rounds; round++) {
        std::string data = seeds[random() % seeds.size()];
        const int changes = 1 + random() % 30;
        for (int i = 0; i < changes && !data.empty(); i++) {
            // Most damage goes near the start, where the headers are.
            const size_t at = random() % (random() % 4 ? std::min<size_t>(data.size(), 600) : data.size());
            switch (random() % 4) {
                case 0: data[at] = char(random()); break;
                case 1: data[at] = char(0xFF); break;
                case 2: data.resize(at); break;
                default: data.insert(at, data.substr(at, random() % 64)); break;
            }
        }
        std::ofstream(target, std::ios::binary).write(data.data(), std::streamsize(data.size()));
        readTags(target);
        if (auto track = Track::open(target, 0)) {
            for (int i = 0; i < 20 && track->read(samples.data(), 4096); i++) {
            }
            track->seek(track->info().frames / 2);
            track->read(samples.data(), 4096);
        }
    }
    std::cout << rounds << " damaged files handled\n";
}
