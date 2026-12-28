#!/bin/sh
# Builds Dotplayer.exe with MinGW-w64 (on Linux or in an MSYS2 shell).
set -e
cd "$(dirname "$0")"
CXX="${CXX:-x86_64-w64-mingw32-g++-posix}"
RC="${RC:-x86_64-w64-mingw32-windres}"
FLAGS="-std=c++17 -fwrapv -O2 -Wall -Wextra -fstack-protector-strong -D_FORTIFY_SOURCE=2 -isystem vendor -Isrc/audio -Isrc/core -Isrc/ui"
"$RC" -I src/app src/app/dotplayer.rc -O coff -o resources.o
$CXX $FLAGS src/app/main.cpp src/ui/*.cpp src/core/*.cpp \
  src/audio/analyser.cpp src/audio/engine.cpp src/audio/track.cpp src/audio/volume.cpp \
  src/audio/output_wasapi.cpp src/audio/miniaudio.cpp resources.o -o Dotplayer.exe \
  -static -mwindows -s -Wl,--nxcompat,--dynamicbase,--high-entropy-va \
  -lole32 -lshell32 -lgdi32 -luuid -lwindowscodecs -lssp
rm resources.o
