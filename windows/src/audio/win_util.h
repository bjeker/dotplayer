// Small Windows helpers shared by the audio code.
#pragma once
#include <windows.h>
#include <mmdeviceapi.h>
#include <string>

inline std::string toUtf8(const wchar_t* text) {
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    std::string out(size > 0 ? size - 1 : 0, '\0');
    if (size > 1) WideCharToMultiByte(CP_UTF8, 0, text, -1, &out[0], size, nullptr, nullptr);
    return out;
}

// The caller releases the result. nullptr if there is no output device.
inline IMMDevice* defaultOutputDevice() {
    static const CLSID enumeratorClass = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
    static const IID enumeratorId = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
    IMMDeviceEnumerator* enumerator = nullptr;
    if (FAILED(CoCreateInstance(enumeratorClass, nullptr, CLSCTX_ALL, enumeratorId, (void**)&enumerator))) return nullptr;
    IMMDevice* device = nullptr;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device))) device = nullptr;
    enumerator->Release();
    return device;
}

inline std::string deviceNameOf(IMMDevice* device) {
    static const PROPERTYKEY friendlyName = {{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};
    std::string name;
    IPropertyStore* store = nullptr;
    if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store))) {
        PROPVARIANT value;
        PropVariantInit(&value);
        if (SUCCEEDED(store->GetValue(friendlyName, &value)) && value.vt == VT_LPWSTR) name = toUtf8(value.pwszVal);
        PropVariantClear(&value);
        store->Release();
    }
    return name;
}
