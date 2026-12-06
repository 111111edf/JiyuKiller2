#pragma once

// Media Foundation 解码后端（Media 内的第二个后端，与 FFmpeg 并列）。
//
// 由 FFPlayer 在 Options::backend == Backend::MediaFoundation 时内部创建，
// 调用方仍然只使用 FFPlayer。公共头不暴露 IMFSourceReader / IMFSample 等
// 类型；输出契约与 FFmpeg 后端一致（VideoFrame::data/linesize 像素指针）。
//
// 第一版只做视频；音频/ZeroCopy/YUV420P/begin_resize 等限制见 README。

#include "Media/media/media.h"
#include "Media/media/player_backend.h"

#include <memory>
#include <shared_mutex>

class MFPlayer : public IPlayerBackend {
public:
    using Options = FFPlayer::Options;
    using VideoFrame = FFPlayer::VideoFrame;
    using FrameCallback = FFPlayer::FrameCallback;
    using AudioCallback = FFPlayer::AudioCallback;
    using PixelFmt = FFPlayer::PixelFmt;

    MFPlayer();
    ~MFPlayer() override;

    bool Open(const char* url, const FFPlayer::Options& opt) override;
    void Close() override;
    bool Start() override;
    void Stop() override;
    bool IsRunning() const override;
    void Seek(int64_t ms) override;

    void SetFrameCallback(FFPlayer::FrameCallback cb) override;
    void SetAudioCallback(FFPlayer::AudioCallback cb) override;

    int Width() const override;
    int Height() const override;
    double DurationSec() const override;
    double FrameRate() const override;
    const char* LastError() const override;
    bool IsHardware() const override;
    int HwPixelFormat() const override;

    void Pause() override;
    void Resume() override;
    bool IsPaused() const override;
    void SetLoop(bool on) override;
    bool IsLoop() const override;

    bool HasAudio() const override;
    int AudioSampleRate() const override;
    int AudioChannels() const override;
    bool HasAudioOutput() const override;
    bool IsAudioOutputPlaying() const override;
    void SetVolume(float volume) override;
    float Volume() const override;
    void SetMuted(bool muted) override;
    bool IsMuted() const override;

    std::shared_mutex& OutputMutex() override;
    void SetOutput(int w, int h, int stride, size_t size, void* buf) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
