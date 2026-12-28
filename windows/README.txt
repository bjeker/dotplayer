DOTPLAYER (native Windows)
==========================
A bit-perfect music player for FLAC, WAV and MP3. Fully offline: no browser,
no server, no network code. Nothing to install.

START
  Run Dotplayer.exe, click "Select music folder". Needs 64-bit Windows 10 or 11.
  Windows SmartScreen may warn because the file is not code-signed
  ("More info" > "Run anyway").

GETTING BIT-PERFECT PLAYBACK
  The line under the song title says what is really happening.
  "Exclusive · Bit-perfect" means the file's own samples go to the device.
  If it says "Shared (Windows mixer)":
    1. Windows Sound settings > your device > Advanced: tick "Allow
       applications to take exclusive control of this device".
    2. Close other programs that may be holding the device.
    3. Start the song again.
  MP3 is lossy, so it is never labelled bit-perfect. 32-bit float WAV neither.
  While Dotplayer holds a device exclusively (also while paused), other
  programs cannot play through it. Close Dotplayer to release it.
  Bluetooth headphones re-encode audio, so they cannot be bit-perfect end to end.

FEATURES
  Gapless      songs with the same sample rate and channels, with a bit depth
               the open device can hold. Otherwise the device reopens (short gap).
  Visualizer   "Visualize" button; click the picture to switch Matrix/Orbit/Wave.
               It only reads a copy of the audio.
  Volume       the slider moves the device's own volume, never the samples. In
               exclusive mode it needs a device with hardware volume; otherwise
               use your DAC or amp.
  Media keys   play/pause, next, previous, stop, even in the background. While
               Dotplayer is open it takes these keys from other players.
  Keyboard     Space play/pause, Left/Right 5 s, J/L 10 s, M mute, Esc back,
               Tab and Enter to move and select.

PRIVACY AND SECURITY
  - Saves only your folder path and choices, in
    %LOCALAPPDATA%\Dotplayer\settings.txt. "Forget saved data" deletes it.
  - Music files are only read, never changed.
  - Tags and pictures are treated as untrusted: sizes are checked, only JPEG and
    PNG are decoded, and links/junctions inside the folder are not followed.
  - Runs without administrator rights; Windows libraries are loaded from System32.

SOURCE
  src/audio  output (WASAPI), decoding, gapless engine, analyser, volume
  src/core   tags, library, play queue, settings (portable, no Windows UI)
  src/ui     drawing (Direct2D), library screens, now playing, images
  src/app    start-up and window messages
  vendor     miniaudio 0.11.26 (decoders; public domain / MIT-0)
  tests      tests/run.sh (Linux): unit tests, bit-exact gapless, fuzzing
  build.sh   builds Dotplayer.exe with MinGW-w64
