#pragma once

// DirectSound 16-bit PCM 播放器。
//
// 独立于 FFmpeg：调用方按固定格式写入交错 S16 PCM，内部用 DirectSound
// 二级缓冲区循环播放。Write 在缓冲区满时会阻塞，因此既可用于实时播放，
// 也可作为简单的节流输出。头文件不包含 <dsound.h>，Windows 类型隐藏在 Impl。

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

class DirectSoundPlayer {
public:
    DirectSoundPlayer();
    ~DirectSoundPlayer();

    DirectSoundPlayer(const DirectSoundPlayer&) = delete;
    DirectSoundPlayer& operator=(const DirectSoundPlayer&) = delete;

    // 只支持 16-bit PCM；channels 1..8，sample_rate 8000..192000。
    bool Open(int sample_rate, int channels, int bits_per_sample = 16);
    void Close();
    bool IsOpen() const;

    bool Play();
    void Pause();
    void Stop();
    // 丢弃当前已排队的音频，播放游标回到缓冲区开头。
    void Flush();

    // 等待已排队数据播放完（或超时 / 停止）；用于 EOF 时保留尾音。
    void Drain(int timeout_ms);

    bool IsPlaying() const;

    // 阻塞写入，bytes 必须是 block_align 的整数倍。
    // Stop/Close 会中止等待并返回 false。
    bool Write(const void* data, size_t bytes);
    size_t BufferedBytes();

    // 线性增益 0..1；0 为静音。
    void SetVolume(float volume);
    float Volume() const;

    const std::string& LastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
