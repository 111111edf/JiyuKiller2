#pragma once

// Media 内部的后端接口：FFmpeg 后端（FFPlayer::Impl）与 Media Foundation
// 后端（MFPlayer）都实现它。公共头 media.h 不暴露本文件。
//
// 接口只使用 FFPlayer 的公共类型（Options / VideoFrame / AudioFrame /
// FrameCallback / AudioCallback），不出现 AVFrame、IMFSample 等第三方类型。

#include "Media/media/media.h"

#include <cstddef>
#include <shared_mutex>

class IPlayerBackend {
public:
    virtual ~IPlayerBackend() = default;

    virtual bool Open(const char* url, const FFPlayer::Options& opt) = 0;
    virtual void Close() = 0;
    virtual bool Start() = 0;
    virtual void Stop() = 0;
    virtual bool IsRunning() const = 0;
    virtual void Seek(int64_t ms) = 0;

    virtual void SetFrameCallback(FFPlayer::FrameCallback cb) = 0;
    virtual void SetAudioCallback(FFPlayer::AudioCallback cb) = 0;

    virtual int Width() const = 0;
    virtual int Height() const = 0;
    virtual double DurationSec() const = 0;
    virtual double FrameRate() const = 0;
    virtual const char* LastError() const = 0;
    virtual bool IsHardware() const = 0;
    virtual int HwPixelFormat() const = 0;

    virtual void Pause() = 0;
    virtual void Resume() = 0;
    virtual bool IsPaused() const = 0;
    virtual void SetLoop(bool on) = 0;
    virtual bool IsLoop() const = 0;

    virtual bool HasAudio() const = 0;
    virtual int AudioSampleRate() const = 0;
    virtual int AudioChannels() const = 0;
    virtual bool HasAudioOutput() const = 0;
    virtual bool IsAudioOutputPlaying() const = 0;
    virtual void SetVolume(float volume) = 0;
    virtual float Volume() const = 0;
    virtual void SetMuted(bool muted) = 0;
    virtual bool IsMuted() const = 0;

    // 输出尺寸 / 外部缓冲的独占锁；ResizeGuard 持锁后调用 SetOutput。
    virtual std::shared_mutex& OutputMutex() = 0;
    virtual void SetOutput(int w, int h, int stride, size_t size, void* buf) = 0;
};
