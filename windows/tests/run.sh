#!/bin/sh
# Portable tests and fuzzing on Linux, with address and undefined-behaviour checks.
# Needs g++, ffmpeg, and Python with numpy, mutagen and Pillow.
set -e
cd "$(dirname "$0")/.."
OUT="$(mktemp -d)"
python3 tests/make_files.py "$OUT"
FLAGS="-std=c++17 -fwrapv -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -isystem vendor -Isrc/audio -Isrc/core"
g++ $FLAGS -c src/audio/miniaudio.cpp -o "$OUT/miniaudio.o"
AUDIO="src/audio/analyser.cpp src/audio/engine.cpp src/audio/track.cpp src/audio/output_test.cpp src/audio/volume.cpp"
g++ $FLAGS tests/test.cpp $AUDIO src/core/*.cpp "$OUT/miniaudio.o" -o "$OUT/test" -lpthread -ldl -lm
"$OUT/test" "$OUT/music" "$OUT/work"
g++ $FLAGS tests/fuzz.cpp src/core/tags.cpp src/audio/track.cpp "$OUT/miniaudio.o" -o "$OUT/fuzz" -lpthread -ldl -lm
"$OUT/fuzz" "${ROUNDS:-6000}" "$OUT/work" "$OUT/music/Gapless/1.flac" "$OUT/music/Ünïcode ☂/"* "$OUT/music/Plain/01 - Song 1.wav"
rm -rf "$OUT"
