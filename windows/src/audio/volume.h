// The DAC's own volume control. The app never scales samples, so playback stays bit-perfect.
#pragma once

struct Volume {
    bool available = false;  // false when the device has no hardware volume
    bool muted = false;
    float level = 1;         // 0..1
};

// Without `allowSoftware`, only a volume control inside the device itself is used, because
// Windows would otherwise have to change the samples. Pass true only for shared mode,
// where Windows mixes the audio anyway.
Volume readVolume(bool allowSoftware);
void setVolume(float level, bool allowSoftware);
void setMuted(bool muted, bool allowSoftware);
