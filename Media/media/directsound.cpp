#include "Media/media/directsound.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <objbase.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#pragma comment(lib, "dsound.lib")
#pragma comment(lib, "ole32.lib")

namespace {

std::string HResultText(const char* what, HRESULT result) {
    char buffer[64] = {};
    std::snprintf(buffer, sizeof(buffer), "0x%08lX",
                  static_cast<unsigned long>(result));
    return std::string(what) + " failed (" + buffer + ")";
}

float ClampVolume(float value) {
    if (!(value > 0.0f)) return 0.0f;  // 同时处理 NaN
    if (value > 1.0f) return 1.0f;
    return value;
}

}  // namespace

struct DirectSoundPlayer::Impl {
    IDirectSound8* direct_sound = nullptr;
    IDirectSoundBuffer* buffer = nullptr;
    WAVEFORMATEX format = {};
    DWORD buffer_bytes = 0;
    DWORD block_align = 0;

    DWORD write_cursor = 0;
    DWORD last_play_cursor = 0;
    size_t queued_bytes = 0;

    bool started = false;
    bool paused = false;
    bool closed = false;
    bool com_initialized = false;

    float volume = 1.0f;

    mutable std::mutex mutex;
    std::condition_variable cv;

    mutable std::mutex error_mutex;
    std::string last_error;

    void SetErrorText(const std::string& text) {
        std::lock_guard<std::mutex> lock(error_mutex);
        last_error = text;
    }

    void SetError(const char* what, HRESULT result) {
        SetErrorText(HResultText(what, result));
    }

    void ClearError() {
        std::lock_guard<std::mutex> lock(error_mutex);
        last_error.clear();
    }

    const std::string& LastError() const {
        std::lock_guard<std::mutex> lock(error_mutex);
        thread_local std::string snapshot;
        snapshot = last_error;
        return snapshot;
    }

    void ResetQueueLocked() {
        write_cursor = 0;
        last_play_cursor = 0;
        queued_bytes = 0;
    }

    void ClearBufferLocked() {
        if (buffer == nullptr) return;
        void* data1 = nullptr;
        void* data2 = nullptr;
        DWORD bytes1 = 0;
        DWORD bytes2 = 0;
        if (SUCCEEDED(buffer->Lock(0, buffer_bytes, &data1, &bytes1,
                                   &data2, &bytes2, 0))) {
            if (data1 != nullptr && bytes1 > 0) {
                std::memset(data1, 0, bytes1);
            }
            if (data2 != nullptr && bytes2 > 0) {
                std::memset(data2, 0, bytes2);
            }
            buffer->Unlock(data1, bytes1, data2, bytes2);
        }
        ResetQueueLocked();
    }

    bool RefreshQueueLocked() {
        if (buffer == nullptr) return false;
        DWORD play = 0;
        DWORD write = 0;
        const HRESULT result = buffer->GetCurrentPosition(&play, &write);
        if (FAILED(result)) {
            SetError("IDirectSoundBuffer::GetCurrentPosition", result);
            return false;
        }
        const DWORD delta =
            (play + buffer_bytes - last_play_cursor) % buffer_bytes;
        size_t consumed = delta;
        if (consumed > queued_bytes) consumed = queued_bytes;
        queued_bytes -= consumed;
        last_play_cursor = play;
        // 队列为空时从当前播放游标重新开始，而不是使用 DirectSound 的
        // 安全写游标（它可能领先播放游标）；否则中间的静音空隙会被
        // 错算成“已播放的排队数据”，导致数据被提前覆盖/重复。
        if (queued_bytes == 0) write_cursor = play;
        return true;
    }

    void SetBufferVolumeLocked() {
        if (buffer == nullptr) return;
        LONG ds_volume = DSBVOLUME_MIN;
        if (volume > 0.0f) {
            const double centibels = 2000.0 * std::log10(volume);
            if (centibels <= DSBVOLUME_MIN) {
                ds_volume = DSBVOLUME_MIN;
            } else if (centibels >= DSBVOLUME_MAX) {
                ds_volume = DSBVOLUME_MAX;
            } else {
                ds_volume = static_cast<LONG>(centibels);
            }
        }
        buffer->SetVolume(ds_volume);
    }

    void ReleaseLocked() {
        if (buffer != nullptr) {
            buffer->Stop();
            buffer->Release();
            buffer = nullptr;
        }
        if (direct_sound != nullptr) {
            direct_sound->Release();
            direct_sound = nullptr;
        }
        ResetQueueLocked();
        started = false;
        paused = false;
        closed = true;
        cv.notify_all();
    }

    bool Open(int sample_rate, int channels, int bits_per_sample);
    void Close();
};

bool DirectSoundPlayer::Impl::Open(int sample_rate,
                                   int channels,
                                   int bits_per_sample) {
    ClearError();
    Close();

    if (sample_rate < 8000 || sample_rate > 192000) {
        SetErrorText("DirectSound sample rate must be 8000..192000");
        return false;
    }
    if (channels < 1 || channels > 8) {
        SetErrorText("DirectSound channels must be 1..8");
        return false;
    }
    if (bits_per_sample != 16) {
        SetErrorText("DirectSound output only supports 16-bit PCM");
        return false;
    }

    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(result)) {
        com_initialized = true;
    } else if (result != RPC_E_CHANGED_MODE) {
        SetError("CoInitializeEx", result);
        return false;
    }

    result = DirectSoundCreate8(nullptr, &direct_sound, nullptr);
    if (FAILED(result)) {
        SetError("DirectSoundCreate8", result);
        Close();
        return false;
    }

    result = direct_sound->SetCooperativeLevel(GetDesktopWindow(),
                                                DSSCL_PRIORITY);
    if (FAILED(result)) {
        result = direct_sound->SetCooperativeLevel(GetDesktopWindow(),
                                                    DSSCL_NORMAL);
    }
    if (FAILED(result)) {
        SetError("IDirectSound8::SetCooperativeLevel", result);
        Close();
        return false;
    }

    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = static_cast<WORD>(channels);
    format.nSamplesPerSec = static_cast<DWORD>(sample_rate);
    format.wBitsPerSample = 16;
    format.nBlockAlign =
        static_cast<WORD>(format.nChannels * format.wBitsPerSample / 8);
    format.nAvgBytesPerSec =
        format.nSamplesPerSec * format.nBlockAlign;
    format.cbSize = 0;

    block_align = format.nBlockAlign;
    buffer_bytes = format.nAvgBytesPerSec / 2;
    buffer_bytes = (buffer_bytes / block_align) * block_align;
    if (buffer_bytes < 4096) {
        buffer_bytes = ((4096 + block_align - 1) / block_align) * block_align;
    }

    DSBUFFERDESC description = {};
    description.dwSize = sizeof(description);
    description.dwFlags = DSBCAPS_GETCURRENTPOSITION2 |
                          DSBCAPS_GLOBALFOCUS | DSBCAPS_CTRLVOLUME;
    description.dwBufferBytes = buffer_bytes;
    description.lpwfxFormat = &format;

    result = direct_sound->CreateSoundBuffer(&description, &buffer, nullptr);
    if (FAILED(result)) {
        SetError("IDirectSound8::CreateSoundBuffer", result);
        Close();
        return false;
    }

    void* data1 = nullptr;
    void* data2 = nullptr;
    DWORD bytes1 = 0;
    DWORD bytes2 = 0;
    result = buffer->Lock(0, buffer_bytes, &data1, &bytes1, &data2, &bytes2, 0);
    if (FAILED(result)) {
        SetError("IDirectSoundBuffer::Lock(clear)", result);
        Close();
        return false;
    }
    if (data1 != nullptr && bytes1 > 0) std::memset(data1, 0, bytes1);
    if (data2 != nullptr && bytes2 > 0) std::memset(data2, 0, bytes2);
    buffer->Unlock(data1, bytes1, data2, bytes2);

    closed = false;
    ResetQueueLocked();
    SetBufferVolumeLocked();

    result = buffer->Play(0, 0, DSBPLAY_LOOPING);
    if (FAILED(result)) {
        SetError("IDirectSoundBuffer::Play", result);
        Close();
        return false;
    }
    started = true;
    paused = false;
    return true;
}

void DirectSoundPlayer::Impl::Close() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        ReleaseLocked();
    }
    if (com_initialized) {
        CoUninitialize();
        com_initialized = false;
    }
}

DirectSoundPlayer::DirectSoundPlayer() : impl_(std::make_unique<Impl>()) {}

DirectSoundPlayer::~DirectSoundPlayer() { Close(); }

bool DirectSoundPlayer::Open(int sample_rate,
                             int channels,
                             int bits_per_sample) {
    if (impl_ == nullptr) return false;
    return impl_->Open(sample_rate, channels, bits_per_sample);
}

void DirectSoundPlayer::Close() {
    if (impl_ != nullptr) impl_->Close();
}

bool DirectSoundPlayer::IsOpen() const {
    if (impl_ == nullptr) return false;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->buffer != nullptr;
}

bool DirectSoundPlayer::Play() {
    if (impl_ == nullptr) return false;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->buffer == nullptr || impl_->closed) return false;
    if (impl_->started && !impl_->paused) return true;
    if (!impl_->started) {
        // Stop/自然结束后缓冲区里仍是上一段声音；重播前先清空，
        // 否则 DirectSound 会先循环旧数据，形成回音 / 沙哑。
        impl_->buffer->SetCurrentPosition(0);
        impl_->ClearBufferLocked();
    }
    const HRESULT result =
        impl_->buffer->Play(0, 0, DSBPLAY_LOOPING);
    if (FAILED(result)) {
        impl_->SetError("IDirectSoundBuffer::Play", result);
        return false;
    }
    impl_->started = true;
    impl_->paused = false;
    impl_->cv.notify_all();
    return true;
}

void DirectSoundPlayer::Pause() {
    if (impl_ == nullptr) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->buffer == nullptr || !impl_->started || impl_->paused) return;
    impl_->buffer->Stop();
    impl_->paused = true;
    impl_->cv.notify_all();
}

void DirectSoundPlayer::Stop() {
    if (impl_ == nullptr) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->buffer != nullptr) {
        impl_->buffer->Stop();
        impl_->buffer->SetCurrentPosition(0);
        impl_->ClearBufferLocked();
    }
    impl_->started = false;
    impl_->paused = false;
    impl_->cv.notify_all();
}

void DirectSoundPlayer::Flush() {
    if (impl_ == nullptr) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->buffer == nullptr) return;

    const bool was_started = impl_->started;
    const bool was_paused = impl_->paused;
    impl_->buffer->Stop();
    impl_->buffer->SetCurrentPosition(0);
    impl_->ClearBufferLocked();

    if (was_started && !was_paused) {
        if (FAILED(impl_->buffer->Play(0, 0, DSBPLAY_LOOPING))) {
            impl_->started = false;
        }
    } else {
        impl_->started = was_started;
        impl_->paused = was_paused;
    }
    impl_->cv.notify_all();
}

bool DirectSoundPlayer::IsPlaying() const {
    if (impl_ == nullptr) return false;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->started && !impl_->paused;
}

void DirectSoundPlayer::Drain(int timeout_ms) {
    if (impl_ == nullptr) return;
    Impl& impl = *impl_;
    std::unique_lock<std::mutex> lock(impl.mutex);
    if (impl.buffer == nullptr || !impl.started || impl.paused) return;

    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(std::max(0, timeout_ms));
    while (!impl.closed && impl.started && !impl.paused) {
        if (!impl.RefreshQueueLocked()) return;
        if (impl.queued_bytes == 0) return;
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) return;
        const auto remaining =
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline -
                                                                  now);
        impl.cv.wait_for(lock, std::min(remaining,
                                        std::chrono::milliseconds(5)));
    }
}

bool DirectSoundPlayer::Write(const void* data, size_t bytes) {
    if (impl_ == nullptr) return false;
    if (bytes == 0) return true;
    if (data == nullptr) return false;

    Impl& impl = *impl_;
    std::unique_lock<std::mutex> lock(impl.mutex);

    if (impl.buffer == nullptr || impl.closed || !impl.started) return false;
    if (impl.block_align == 0 || bytes % impl.block_align != 0) {
        impl.SetErrorText("DirectSound Write size is not block aligned");
        return false;
    }

    const auto* source = static_cast<const uint8_t*>(data);
    size_t remaining = bytes;
    while (remaining > 0) {
        if (impl.closed || impl.buffer == nullptr || !impl.started) {
            return false;
        }
        if (impl.paused) {
            impl.cv.wait_for(lock, std::chrono::milliseconds(5));
            continue;
        }
        if (!impl.RefreshQueueLocked()) return false;

        const size_t free_bytes =
            static_cast<size_t>(impl.buffer_bytes) - impl.queued_bytes;
        if (free_bytes <= impl.block_align) {
            impl.cv.wait_for(lock, std::chrono::milliseconds(5));
            continue;
        }

        DWORD chunk = static_cast<DWORD>(
            std::min<size_t>(remaining, free_bytes));
        const DWORD to_end = impl.buffer_bytes - impl.write_cursor;
        if (chunk > to_end) chunk = to_end;
        chunk = (chunk / impl.block_align) * impl.block_align;
        if (chunk == 0) {
            impl.cv.wait_for(lock, std::chrono::milliseconds(5));
            continue;
        }

        void* data1 = nullptr;
        void* data2 = nullptr;
        DWORD bytes1 = 0;
        DWORD bytes2 = 0;
        const HRESULT result = impl.buffer->Lock(
            impl.write_cursor, chunk, &data1, &bytes1, &data2, &bytes2, 0);
        if (FAILED(result)) {
            impl.SetError("IDirectSoundBuffer::Lock", result);
            return false;
        }
        std::memcpy(data1, source, bytes1);
        if (data2 != nullptr && bytes2 > 0) {
            std::memcpy(data2, source + bytes1, bytes2);
        }
        impl.buffer->Unlock(data1, bytes1, data2, bytes2);

        impl.write_cursor =
            (impl.write_cursor + bytes1 + bytes2) % impl.buffer_bytes;
        impl.queued_bytes += static_cast<size_t>(bytes1) + bytes2;
        source += bytes1 + bytes2;
        remaining -= static_cast<size_t>(bytes1) + bytes2;
    }
    return true;
}

size_t DirectSoundPlayer::BufferedBytes() {
    if (impl_ == nullptr) return 0;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->buffer == nullptr || !impl_->RefreshQueueLocked()) return 0;
    return impl_->queued_bytes;
}

void DirectSoundPlayer::SetVolume(float volume) {
    if (impl_ == nullptr) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->volume = ClampVolume(volume);
    impl_->SetBufferVolumeLocked();
}

float DirectSoundPlayer::Volume() const {
    if (impl_ == nullptr) return 0.0f;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->volume;
}

const std::string& DirectSoundPlayer::LastError() const {
    static const std::string kEmpty;
    return impl_ != nullptr ? impl_->LastError() : kEmpty;
}
