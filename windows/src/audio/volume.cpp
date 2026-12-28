#include "volume.h"
#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#include <endpointvolume.h>
#include "win_util.h"

namespace {

// Runs `action` on the default device's volume control, if it may be used.
template <typename Action>
void withVolume(bool allowSoftware, Action action) {
    static const IID volumeId = {0x5CDF2C82, 0x841E, 0x4546, {0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A}};
    IMMDevice* device = defaultOutputDevice();
    if (!device) return;
    IAudioEndpointVolume* control = nullptr;
    if (SUCCEEDED(device->Activate(volumeId, CLSCTX_ALL, nullptr, (void**)&control))) {
        DWORD support = 0;
        const bool hardware = SUCCEEDED(control->QueryHardwareSupport(&support)) && (support & ENDPOINT_HARDWARE_SUPPORT_VOLUME);
        if (hardware || allowSoftware) {
            action(*control);
        }
        control->Release();
    }
    device->Release();
}

}  // namespace

Volume readVolume(bool allowSoftware) {
    Volume volume;
    withVolume(allowSoftware, [&](IAudioEndpointVolume& control) {
        BOOL muted = FALSE;
        if (SUCCEEDED(control.GetMasterVolumeLevelScalar(&volume.level)) && SUCCEEDED(control.GetMute(&muted))) {
            volume.available = true;
            volume.muted = muted;
        }
    });
    return volume;
}

void setVolume(float level, bool allowSoftware) {
    if (!(level >= 0 && level <= 1)) return;  // also rejects NaN
    withVolume(allowSoftware, [&](IAudioEndpointVolume& control) { control.SetMasterVolumeLevelScalar(level, nullptr); });
}

void setMuted(bool muted, bool allowSoftware) {
    withVolume(allowSoftware, [&](IAudioEndpointVolume& control) { control.SetMute(muted, nullptr); });
}

#else  // test stand-in

#include <mutex>

namespace {
std::mutex guard;
Volume fake{true, false, 0.5f};
}  // namespace

Volume readVolume(bool) {
    std::lock_guard<std::mutex> lock(guard);
    return fake;
}
void setVolume(float level, bool) {
    std::lock_guard<std::mutex> lock(guard);
    if (level >= 0 && level <= 1) fake.level = level;
}
void setMuted(bool muted, bool) {
    std::lock_guard<std::mutex> lock(guard);
    fake.muted = muted;
}

#endif
