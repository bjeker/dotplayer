// WASAPI output: exclusive mode at the file's own rate, shared mode as a labelled fallback.
#define NOMINMAX
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <thread>
#include <vector>
#include "output.h"
#include "pcm.h"
#include "win_util.h"

namespace {

const GUID kPcmSubtype = {0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
const IID kAudioClient = {0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
const IID kRenderClient = {0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}};
const DWORD kAutoConvert = 0x80000000;  // AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
const DWORD kGoodResampler = 0x08000000;  // AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY

// avrt.dll is loaded from System32 only, so a planted copy beside the app is ignored.
HMODULE avrt() {
    static HMODULE module = LoadLibraryExW(L"avrt.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module;
}

HANDLE raiseAudioPriority(DWORD* task) {
    using Raise = HANDLE(WINAPI*)(LPCWSTR, LPDWORD);
    auto raise = avrt() ? reinterpret_cast<Raise>(reinterpret_cast<void*>(GetProcAddress(avrt(), "AvSetMmThreadCharacteristicsW"))) : nullptr;
    return raise ? raise(L"Pro Audio", task) : nullptr;
}

void restorePriority(HANDLE handle) {
    using Revert = BOOL(WINAPI*)(HANDLE);
    auto revert = avrt() ? reinterpret_cast<Revert>(reinterpret_cast<void*>(GetProcAddress(avrt(), "AvRevertMmThreadCharacteristics"))) : nullptr;
    if (handle && revert) revert(handle);
}

class WasapiOutput : public Output {
public:
    ~WasapiOutput() override { close(); }

    bool open(unsigned rate, unsigned channels, int sourceBits, Fill fill) override {
        close();
        fill_ = std::move(fill);
        channels_ = channels;
        for (bool exclusive : {true, false}) {
            for (SampleLayout layout : layoutsFor(sourceBits)) {
                if (tryOpen(rate, layout, exclusive)) {
                    layout_ = layout;
                    exclusive_ = exclusive;
                    return true;
                }
                release();
            }
        }
        return false;
    }

    void start() override {
        if (!client_ || running()) return;
        stop();  // joins a thread that ended because of a device error
        failed_ = false;
        running_ = true;
        thread_ = std::thread([this] { loop(); });
    }

    void stop() override {
        running_ = false;
        if (event_) SetEvent(event_);
        if (thread_.joinable()) thread_.join();
    }

    void close() override {
        stop();
        release();
    }

    bool running() const override { return running_ && !failed_; }
    bool failed() const override { return failed_; }
    bool exclusive() const override { return exclusive_; }
    int validBits() const override { return layout_.valid; }
    std::string deviceName() const override { return device_; }

private:
    bool activate() {
        IMMDevice* endpoint = defaultOutputDevice();
        if (!endpoint) return false;
        device_ = deviceNameOf(endpoint);
        HRESULT result = endpoint->Activate(kAudioClient, CLSCTX_ALL, nullptr, (void**)&client_);
        endpoint->Release();
        return SUCCEEDED(result);
    }

    bool tryOpen(unsigned rate, SampleLayout layout, bool exclusive) {
        if (!activate()) return false;

        WAVEFORMATEXTENSIBLE format{};
        format.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
        format.Format.nChannels = WORD(channels_);
        format.Format.nSamplesPerSec = rate;
        format.Format.wBitsPerSample = WORD(layout.container);
        format.Format.nBlockAlign = WORD(channels_ * layout.container / 8);
        format.Format.nAvgBytesPerSec = rate * format.Format.nBlockAlign;
        format.Format.cbSize = sizeof(format) - sizeof(format.Format);
        format.Samples.wValidBitsPerSample = WORD(layout.valid);
        format.dwChannelMask = channels_ == 1 ? 0x4 : channels_ == 2 ? 0x3 : (1u << channels_) - 1;
        format.SubFormat = kPcmSubtype;

        const AUDCLNT_SHAREMODE mode = exclusive ? AUDCLNT_SHAREMODE_EXCLUSIVE : AUDCLNT_SHAREMODE_SHARED;
        DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
        if (!exclusive) flags |= kAutoConvert | kGoodResampler;
        if (exclusive && client_->IsFormatSupported(mode, &format.Format, nullptr) != S_OK) return false;

        REFERENCE_TIME period = 200000;  // 20 ms in 100 ns units
        HRESULT result = client_->Initialize(mode, flags, period, exclusive ? period : 0, &format.Format, nullptr);
        if (result == AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED) {
            // Ask for the aligned size the device suggests, on a fresh client.
            UINT32 frames = 0;
            client_->GetBufferSize(&frames);
            client_->Release();
            client_ = nullptr;
            if (!activate()) return false;
            period = REFERENCE_TIME(10000000.0 * frames / rate + 0.5);
            result = client_->Initialize(mode, flags, period, period, &format.Format, nullptr);
        }
        if (FAILED(result)) return false;

        event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        sharedStream_ = !exclusive;
        return event_ && SUCCEEDED(client_->SetEventHandle(event_)) && SUCCEEDED(client_->GetBufferSize(&bufferFrames_)) &&
               SUCCEEDED(client_->GetService(kRenderClient, (void**)&render_));
    }

    bool writeBuffer() {
        UINT32 frames = bufferFrames_;
        if (sharedStream_) {
            UINT32 queued = 0;
            if (FAILED(client_->GetCurrentPadding(&queued)) || queued > frames) return false;
            frames -= queued;
        }
        if (!frames) return true;
        BYTE* data = nullptr;
        if (FAILED(render_->GetBuffer(frames, &data))) return false;
        samples_.resize(size_t(frames) * channels_);
        fill_(samples_.data(), frames);
        pack(samples_.data(), data, samples_.size(), layout_.container);
        return SUCCEEDED(render_->ReleaseBuffer(frames, 0));
    }

    void loop() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        DWORD task = 0;
        HANDLE priority = raiseAudioPriority(&task);
        if (!writeBuffer() || FAILED(client_->Start())) failed_ = true;
        while (running_ && !failed_) {
            if (WaitForSingleObject(event_, 2000) != WAIT_OBJECT_0) failed_ = true;  // device removed
            else if (running_ && !writeBuffer()) failed_ = true;
        }
        client_->Stop();
        client_->Reset();
        restorePriority(priority);
        CoUninitialize();
    }

    void release() {
        if (render_) render_->Release();
        if (client_) client_->Release();
        if (event_) CloseHandle(event_);
        render_ = nullptr;
        client_ = nullptr;
        event_ = nullptr;
    }

    IAudioClient* client_ = nullptr;
    IAudioRenderClient* render_ = nullptr;
    HANDLE event_ = nullptr;
    UINT32 bufferFrames_ = 0;
    unsigned channels_ = 2;
    SampleLayout layout_{0, 0};
    bool exclusive_ = false, sharedStream_ = false;
    std::string device_;
    std::thread thread_;
    std::atomic<bool> running_{false}, failed_{false};
    std::vector<int32_t> samples_;
    Fill fill_;
};

}  // namespace

std::unique_ptr<Output> makeOutput() { return std::make_unique<WasapiOutput>(); }
