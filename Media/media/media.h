#pragma once

// FFmpeg 播放器封装：视频 + 音频。
//
// 公共头文件不包含任何 FFmpeg 头文件，也不暴露 AVFrame / AVCodecContext /
// AVRational 等第三方类型；所有 FFmpeg 状态和调用都封装在 FFPlayer::Impl
// 中。调用方只依赖本文件即可编译，链接期需要 FFmpeg 的导入库。

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>

class IPlayerBackend;

class FFPlayer {
public:
    enum class Backend {
        FFmpeg,           // 默认：FFmpeg 软/硬解 + DirectSound
        MediaFoundation,  // Media Foundation Source Reader
        Auto,             // 按容器扩展名选首选后端，失败回退另一个
    };

    enum class PixelFmt {
        Native,   // 保持解码器原始格式（零拷贝，回调里看 native_format）
        RGB24,    // 转 RGB24，便于直接上屏 / 贴图
        BGR24,
        YUV420P,  // 转 YUV420P，便于喂 YUV 渲染器
    };

    enum class HwFrameMode {
        DownloadToSystem,  // 硬解后下载到 CPU，按 PixelFmt 转格式再回调
        ZeroCopy,          // 硬解帧原样回调，不下载、不转换
        FallbackToSw,      // 硬解不可用时强制软解（不尝试硬件）
    };

    // 与 FFmpeg AVHWDeviceType 对应的公共枚举，避免公共头暴露 FFmpeg 类型。
    enum class HwDeviceType {
        Auto,
        Cuda,
        Qsv,
        Vaapi,
        Vdpau,
        VideoToolbox,
        MediaCodec,
        D3D11Va,
        Dxva2,
    };

    enum class AudioSampleFormat {
        S16,    // 交错 signed 16-bit
        S16P,   // 平面 signed 16-bit
        Float,  // 交错 32-bit float
        FloatP, // 平面 32-bit float
    };

    // 视频帧；data / linesize 仅在回调期间有效。
    struct VideoFrame {
        const uint8_t* data[4] = {};
        int linesize[4] = {};
        int width = 0;
        int height = 0;
        PixelFmt format = PixelFmt::Native;
        // Native / ZeroCopy 时的 FFmpeg 像素格式数值；仅作诊断用途。
        int native_format = 0;
        bool hardware = false;
        // ZeroCopy 时指向内部硬件帧对象（不透明，仅回调期间有效）。
        const void* hardware_frame = nullptr;
        int64_t pts_ms = 0;
    };

    // 音频帧；PCM 数据仅在回调期间有效。
    struct AudioFrame {
        const uint8_t* data[8] = {};
        int linesize[8] = {};
        int samples = 0;       // 每声道采样数
        int sample_rate = 0;
        int channels = 0;
        AudioSampleFormat format = AudioSampleFormat::S16;
        int64_t pts_ms = 0;
    };

    using FrameCallback = std::function<void(const VideoFrame& frame, int64_t pts_ms)>;
    using AudioCallback = std::function<void(const AudioFrame& frame, int64_t pts_ms)>;

    // 回调在内部解码线程执行；不要在回调中调用 close() / stop() 或析构
    // FFPlayer。seek() / pause() / resume() / set_volume() 等控制接口可以在
    // 回调中调用。

    struct Options {
        // 默认 FFmpeg，保持既有调用方行为；切到 MediaFoundation 时由内部
        // 的 MFPlayer 实现（第一版仅视频）。
        Backend  backend = Backend::FFmpeg;

        PixelFmt out_fmt = PixelFmt::Native;
        int      out_width = 0;        // 0 = 跟随源
        int      out_height = 0;       // 0 = 跟随源
        bool     sync_to_pts = true;   // 按 PTS 做墙钟节流，形成播放节奏
        bool     loop = false;         // 播完回卷到开头
        void*    external_buf = nullptr;   // 用户提供的目标缓冲
        int      external_stride = 0;      // 每行字节数（必须等于 DIB stride）
        size_t   external_size = 0;
        bool     letterbox = false;

        // 硬件解码
        // enable_hw 默认开启：open() 时用真实解码验证硬解可用后采用，
        // 设备创建、解码或下载到系统内存任一失败都回退软解。
        bool          enable_hw = true;
        HwDeviceType  hw_device_type = HwDeviceType::Auto;
        HwFrameMode   hw_mode = HwFrameMode::DownloadToSystem;

        // 音频：默认开启，输出交错 S16、源采样率 / 源声道数。
        bool               enable_audio = true;
        // 未设置 AudioCallback 时，是否使用 DirectSound 直接输出声音。
        bool               enable_audio_output = true;
        int                audio_sample_rate = 0;  // 0 = 跟随源
        int                audio_channels = 0;     // 0 = 跟随源，最多 8
        AudioSampleFormat  audio_format = AudioSampleFormat::S16;
        float              audio_volume = 1.0f;    // 0..8，线性增益
    };

    class ResizeGuard {
    public:
        explicit ResizeGuard(FFPlayer* player);
        ~ResizeGuard();
        ResizeGuard(ResizeGuard&&) noexcept;
        ResizeGuard& operator=(ResizeGuard&&) noexcept = delete;
        ResizeGuard(const ResizeGuard&) = delete;
        ResizeGuard& operator=(const ResizeGuard&) = delete;

        // 在锁内调用：更新运行时输出配置
        void set_output(int w, int h, int stride, size_t size, void* buf);

    private:
        FFPlayer* player_ = nullptr;
        std::unique_lock<std::shared_mutex> lock_;
    };

    ResizeGuard begin_resize();
    // 随程序分发的 FFmpeg 运行库是否齐全；缺失时 FFmpeg 后端 open() 直接失败，
    // 不会触发延迟加载异常，可由 Auto 回退到其它后端。
    static bool ffmpeg_available();
    FFPlayer();
    ~FFPlayer();

    FFPlayer(const FFPlayer&) = delete;
    FFPlayer& operator=(const FFPlayer&) = delete;

    bool open(const char* url, Options opt = Options{});
    void close();

    // 当前实际使用的后端（Auto 解析后会变成 FFmpeg / MediaFoundation）。
    Backend active_backend() const;

    bool start();
    void stop();
    bool is_running() const;

    void seek(int64_t ms);

    void set_frame_callback(FrameCallback cb);
    void set_audio_callback(AudioCallback cb);

    int        width() const;
    int        height() const;
    double     duration_sec() const;
    double     frame_rate() const;   // fps；无视频流返回 0
    const char* last_error() const;

    bool is_hardware() const;
    int  hw_pixel_format() const;    // FFmpeg 像素格式数值；无硬解返回 -1

    void pause();
    void resume();
    bool is_paused() const;

    void set_loop(bool on);
    bool is_loop() const;

    bool has_audio() const;
    int  audio_sample_rate() const;
    int  audio_channels() const;
    // 是否成功启用了 DirectSound 输出（设置音频回调时不会启用）。
    bool has_audio_output() const;
    // DirectSound 当前是否仍在播放（自然结束后会停止）。
    bool is_audio_output_playing() const;

    void set_volume(float volume);
    float volume() const;
    void set_muted(bool muted);
    bool is_muted() const;

private:
    struct Impl;
    bool OpenWithBackend(Backend target, const char* url, Options opt);
    std::unique_ptr<IPlayerBackend> backend_;
    Backend active_backend_ = Backend::FFmpeg;
    // 门面保存回调，切换后端后迁移到新后端（调用方通常在 open 前设置）。
    FrameCallback frame_cb_;
    AudioCallback audio_cb_;
    std::mutex cb_mtx_;
};
