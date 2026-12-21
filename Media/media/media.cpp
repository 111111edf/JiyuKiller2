#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "Media/media/media.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <limits>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "Media/media/directsound.h"
#include "Media/media/mfplayer.h"
#include "Media/media/player_backend.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixfmt.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace {

constexpr int64_t kNoPts = -1;

int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch())
        .count();
}

// 随程序分发的 FFmpeg 运行库（与 Main.vcxproj 的 DelayLoadDLLs 保持一致）。
// 缺任何一个都不能调用任何 FFmpeg 函数，否则延迟加载会抛 0xC0000135。
constexpr const char* kFfmpegDlls[] = {
    "avcodec-61.dll", "avformat-61.dll", "avutil-59.dll",
    "swscale-8.dll",  "swresample-5.dll"};

bool CheckFfmpegLibraries(std::string* missing) {
    wchar_t module_path[MAX_PATH] = {};
    std::wstring dir;
    const DWORD length = GetModuleFileNameW(nullptr, module_path, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        dir.assign(module_path, length);
        const size_t slash = dir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) dir.resize(slash + 1);
    }
    for (const char* name : kFfmpegDlls) {
        const std::wstring wide(name, name + std::strlen(name));
        HMODULE handle = nullptr;
        // 先查程序目录（随程序分发的位置），再按系统搜索路径查找。
        if (!dir.empty()) handle = LoadLibraryW((dir + wide).c_str());
        if (handle == nullptr) handle = LoadLibraryW(wide.c_str());
        if (handle == nullptr) {
            if (missing != nullptr) *missing = name;
            return false;
        }
        FreeLibrary(handle);
    }
    return true;
}

// 按容器扩展名决定首选后端：MF 原生支持的容器优先 MF，其余优先 FFmpeg。
// 首选后端 open 失败时由 FFPlayer::open 自动换另一个后端。
bool PreferMediaFoundation(const char* url) {
    if (url == nullptr) return false;
    const char* slash = std::strrchr(url, '/');
    const char* backslash = std::strrchr(url, '\\');
    const char* name = url;
    if (slash != nullptr) name = slash + 1;
    if (backslash != nullptr && backslash + 1 > name) name = backslash + 1;
    const char* dot = std::strrchr(name, '.');
    if (dot == nullptr || dot[1] == '\0') return false;

    std::string ext(dot + 1);
    const size_t stop = ext.find_first_of("?#");
    if (stop != std::string::npos) ext.resize(stop);
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) {
                       return static_cast<char>(std::tolower(c));
                   });

    static const char* const kFormats[] = {
        "mp4", "m4v", "m4a", "mov", "avi", "asf", "wma", "wmv", "mp3",
        "wav", "3g2", "3gp", "3gp2", "3gpp", "aac", "adts", "sami", "smi"};
    for (const char* format : kFormats) {
        if (ext == format) return true;
    }
    return false;
}

void compute_letterbox(int src_w,
                       int src_h,
                       int box_w,
                       int box_h,
                       int* dst_w,
                       int* dst_h,
                       int* off_x,
                       int* off_y) {
    if (box_w <= 0 || box_h <= 0 || src_w <= 0 || src_h <= 0) {
        *dst_w = src_w > 0 ? src_w : box_w;
        *dst_h = src_h > 0 ? src_h : box_h;
        *off_x = *off_y = 0;
        return;
    }
    const double sx = static_cast<double>(box_w) / src_w;
    const double sy = static_cast<double>(box_h) / src_h;
    const double scale = sx < sy ? sx : sy;

    int dw = static_cast<int>(src_w * scale + 0.5);
    int dh = static_cast<int>(src_h * scale + 0.5);
    if (dw > box_w) dw = box_w;
    if (dh > box_h) dh = box_h;
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;

    *dst_w = dw;
    *dst_h = dh;
    *off_x = (box_w - dw) / 2;
    *off_y = (box_h - dh) / 2;
}

void fill_borders(uint8_t* base,
                  int stride,
                  int bpp,
                  int cw,
                  int ch,
                  int sw,
                  int sh,
                  int ox,
                  int oy) {
    if (oy > 0) {
        std::memset(base, 0, static_cast<size_t>(stride) * oy);
    }
    if (ch - oy - sh > 0) {
        std::memset(base + static_cast<size_t>(stride) * (oy + sh),
                    0,
                    static_cast<size_t>(stride) * (ch - oy - sh));
    }

    const int left = ox * bpp;
    const int right = (cw - ox - sw) * bpp;
    if (left <= 0 && right <= 0) return;

    for (int y = 0; y < sh; ++y) {
        uint8_t* row = base + static_cast<size_t>(stride) * (oy + y);
        if (left > 0) std::memset(row, 0, left);
        if (right > 0) {
            std::memset(row + (ox + sw) * bpp, 0, right);
        }
    }
}

AVHWDeviceType ToAvHwDeviceType(FFPlayer::HwDeviceType type) {
    switch (type) {
        case FFPlayer::HwDeviceType::Cuda:
            return AV_HWDEVICE_TYPE_CUDA;
        case FFPlayer::HwDeviceType::Qsv:
            return AV_HWDEVICE_TYPE_QSV;
        case FFPlayer::HwDeviceType::Vaapi:
            return AV_HWDEVICE_TYPE_VAAPI;
        case FFPlayer::HwDeviceType::Vdpau:
            return AV_HWDEVICE_TYPE_VDPAU;
        case FFPlayer::HwDeviceType::VideoToolbox:
            return AV_HWDEVICE_TYPE_VIDEOTOOLBOX;
        case FFPlayer::HwDeviceType::MediaCodec:
            return AV_HWDEVICE_TYPE_MEDIACODEC;
        case FFPlayer::HwDeviceType::D3D11Va:
            return AV_HWDEVICE_TYPE_D3D11VA;
        case FFPlayer::HwDeviceType::Dxva2:
            return AV_HWDEVICE_TYPE_DXVA2;
        case FFPlayer::HwDeviceType::Auto:
        default:
            return AV_HWDEVICE_TYPE_NONE;
    }
}

int hw_priority(AVHWDeviceType type) {
    switch (type) {
        case AV_HWDEVICE_TYPE_CUDA:
            return 0;
        case AV_HWDEVICE_TYPE_QSV:
            return 1;
        case AV_HWDEVICE_TYPE_VAAPI:
            return 2;
        case AV_HWDEVICE_TYPE_VDPAU:
            return 3;
        case AV_HWDEVICE_TYPE_VIDEOTOOLBOX:
            return 4;
        case AV_HWDEVICE_TYPE_MEDIACODEC:
            return 5;
        case AV_HWDEVICE_TYPE_D3D11VA:
            return 6;
        case AV_HWDEVICE_TYPE_DXVA2:
            return 7;
        default:
            return 999;
    }
}

AVSampleFormat ToAvSampleFormat(FFPlayer::AudioSampleFormat format) {
    switch (format) {
        case FFPlayer::AudioSampleFormat::S16:
            return AV_SAMPLE_FMT_S16;
        case FFPlayer::AudioSampleFormat::S16P:
            return AV_SAMPLE_FMT_S16P;
        case FFPlayer::AudioSampleFormat::Float:
            return AV_SAMPLE_FMT_FLT;
        case FFPlayer::AudioSampleFormat::FloatP:
            return AV_SAMPLE_FMT_FLTP;
    }
    return AV_SAMPLE_FMT_S16;
}

FFPlayer::AudioSampleFormat ToPublicSampleFormat(AVSampleFormat format) {
    switch (format) {
        case AV_SAMPLE_FMT_S16P:
            return FFPlayer::AudioSampleFormat::S16P;
        case AV_SAMPLE_FMT_FLT:
            return FFPlayer::AudioSampleFormat::Float;
        case AV_SAMPLE_FMT_FLTP:
            return FFPlayer::AudioSampleFormat::FloatP;
        case AV_SAMPLE_FMT_S16:
        default:
            return FFPlayer::AudioSampleFormat::S16;
    }
}

struct QueuedPacket {
    AVPacket* packet = nullptr;
    uint64_t epoch = 0;
    bool eof = false;
};

class PacketQueue {
public:
    explicit PacketQueue(size_t max_packets) : max_packets_(max_packets) {}

    ~PacketQueue() { Clear(); }

    PacketQueue(const PacketQueue&) = delete;
    PacketQueue& operator=(const PacketQueue&) = delete;

    // 成功时接管 packet；失败时调用方仍拥有 packet。
    bool Push(AVPacket* packet, uint64_t epoch) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [&] {
            return abort_ || finished_ || queue_.size() < max_packets_;
        });
        if (abort_ || finished_) return false;
        queue_.push_back({packet, epoch, false});
        cv_.notify_one();
        return true;
    }

    void PushEof(uint64_t epoch) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (abort_ || finished_) return;
        queue_.push_back({nullptr, epoch, true});
        cv_.notify_one();
    }

    // 等待解码线程把 EOF 标记之前的帧全部取完并完成 decoder flush。
    bool WaitEof(uint64_t epoch) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [&] {
            return abort_ || eof_ack_epoch_ >= epoch;
        });
        return !abort_ && eof_ack_epoch_ >= epoch;
    }

    void AckEof(uint64_t epoch) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (epoch > eof_ack_epoch_) eof_ack_epoch_ = epoch;
        cv_.notify_all();
    }

    bool Pop(QueuedPacket* out) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [&] {
            return abort_ || finished_ || !queue_.empty();
        });
        if (queue_.empty()) return false;
        *out = queue_.front();
        queue_.pop_front();
        // 唤醒可能因队列满而阻塞的生产者（demux 线程）。
        cv_.notify_all();
        return true;
    }

    void Finish() {
        std::lock_guard<std::mutex> lock(mutex_);
        finished_ = true;
        cv_.notify_all();
    }

    void Abort() {
        std::lock_guard<std::mutex> lock(mutex_);
        abort_ = true;
        cv_.notify_all();
    }

    void Clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        for (QueuedPacket& item : queue_) {
            av_packet_free(&item.packet);
        }
        queue_.clear();
    }

    void Reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        for (QueuedPacket& item : queue_) {
            av_packet_free(&item.packet);
        }
        queue_.clear();
        finished_ = false;
        abort_ = false;
        eof_ack_epoch_ = 0;
    }

private:
    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<QueuedPacket> queue_;
    size_t max_packets_ = 128;
    bool finished_ = false;
    bool abort_ = false;
    uint64_t eof_ack_epoch_ = 0;
};

class MediaClock {
public:
    void Start(int64_t base_pts_ms) {
        std::lock_guard<std::mutex> lock(mutex_);
        started_ = true;
        base_pts_ms_ = base_pts_ms;
        base_wall_ms_ = now_ms();
        ++epoch_;
        cv_.notify_all();
    }

    void Seek(int64_t base_pts_ms) { Start(base_pts_ms); }

    void PauseShift(int64_t delta_ms) {
        if (delta_ms <= 0) return;
        std::lock_guard<std::mutex> lock(mutex_);
        if (started_) {
            base_wall_ms_ += delta_ms;
            cv_.notify_all();
        }
    }

    // 返回 false 表示 seek / abort 使该帧过期，调用方应丢弃。
    bool Wait(int64_t pts_ms,
              const std::atomic<bool>& paused,
              const std::atomic<bool>& abort) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (!started_) return true;
        const uint64_t epoch = epoch_;
        while (!abort.load()) {
            if (paused.load()) {
                cv_.wait_for(lock, std::chrono::milliseconds(5));
                continue;
            }
            if (epoch != epoch_) return false;

            const int64_t target = base_wall_ms_ + (pts_ms - base_pts_ms_);
            const int64_t now = now_ms();
            if (now >= target) return true;

            const int64_t step = std::min<int64_t>(target - now, 5);
            cv_.wait_for(lock, std::chrono::milliseconds(step));
        }
        return false;
    }

private:
    std::mutex mutex_;
    std::condition_variable cv_;
    bool started_ = false;
    int64_t base_pts_ms_ = 0;
    int64_t base_wall_ms_ = 0;
    uint64_t epoch_ = 0;
};

}  // namespace

struct FFPlayer::Impl : public IPlayerBackend {
    struct LetterboxCache {
        int cw = 0;
        int ch = 0;
        int sw = 0;
        int sh = 0;
        int ox = 0;
        int oy = 0;
        int stride = 0;
        bool valid = false;
        void reset() { valid = false; }
    };

    Options opt;
    std::atomic<bool> running{false};
    std::atomic<bool> abort{false};
    std::atomic<bool> paused{false};
    // seek / loop 期间暂停音频投递，避免在 Stop 之后、Play 之前
    // 把新音频写进已停止的缓冲区。
    std::atomic<bool> audio_transition{false};
    std::atomic<bool> loop{false};
    std::atomic<bool> muted{false};
    std::atomic<float> volume{1.0f};
    std::atomic<uint64_t> epoch{0};
    std::atomic<int64_t> seek_request{-1};
    std::atomic<int> active_threads{0};

    AVFormatContext* fmt_ctx = nullptr;
    int video_stream = -1;
    int audio_stream = -1;
    int64_t start_pts_ms = 0;

    AVCodecContext* video_dec = nullptr;
    AVBufferRef* hw_device = nullptr;
    std::atomic<bool> hw_active{false};
    std::atomic<int64_t> last_video_pts_ms{0};
    AVPixelFormat hw_pix_fmt = AV_PIX_FMT_NONE;
    AVHWDeviceType hw_type = AV_HWDEVICE_TYPE_NONE;
    SwsContext* sws = nullptr;
    AVPixelFormat in_pix = AV_PIX_FMT_NONE;
    AVPixelFormat out_pix = AV_PIX_FMT_NONE;
    int out_w = 0;
    int out_h = 0;
    int sws_cached_w = 0;
    int sws_cached_h = 0;
    int sws_src_w = 0;
    int sws_src_h = 0;
    AVRational video_tb{0, 1};

    mutable std::shared_mutex frame_write_mtx;
    int rt_w = 0;
    int rt_h = 0;
    int rt_stride = 0;
    size_t rt_size = 0;
    void* rt_buf = nullptr;
    LetterboxCache lb_cache;

    AVCodecContext* audio_dec = nullptr;
    SwrContext* swr = nullptr;
    int audio_out_rate = 0;
    int audio_out_channels = 0;
    AVSampleFormat audio_out_fmt = AV_SAMPLE_FMT_S16;
    AVChannelLayout audio_out_layout{};
    bool audio_out_layout_inited = false;
    bool audio_configured = false;
    int audio_in_rate = 0;
    int audio_in_channels = 0;
    AVSampleFormat audio_in_fmt = AV_SAMPLE_FMT_NONE;
    AVChannelLayout audio_in_layout{};
    bool audio_in_layout_inited = false;
    AVRational audio_tb{0, 1};
    std::vector<uint8_t> audio_buffer;
    int64_t next_audio_pts_ms = 0;

    std::unique_ptr<DirectSoundPlayer> audio_output;
    std::vector<int16_t> audio_output_samples;
    std::atomic<bool> audio_output_failed{false};

    FrameCallback video_cb;
    AudioCallback audio_cb;
    mutable std::mutex cb_mtx;
    // 串行化音频投递与 seek/loop 的清空 / 恢复，保证旧 epoch 的尾音
    // 不会在 seek 之后才写进 DirectSound 缓冲区。
    std::mutex audio_write_mtx;

    mutable std::mutex err_mtx;
    std::string last_err;

    PacketQueue video_queue{128};
    PacketQueue audio_queue{256};
    MediaClock clock;

    std::thread demux_thread;
    std::thread video_thread;
    std::thread audio_thread;

    int64_t pause_begin_ms = 0;
    mutable std::mutex pause_mtx;


    void SetErrorText(const std::string& text);
    void SetError(const char* what, int err);
    void ClearError();
    const char* LastError() const override;

    bool Open(const char* url, const FFPlayer::Options& options) override;
    void Close() override;
    bool Start() override;
    void Stop() override;
    void Seek(int64_t ms) override;
    void Pause() override;
    void Resume() override;

    bool IsRunning() const override { return running.load(); }
    bool IsPaused() const override { return paused.load(); }
    bool IsLoop() const override { return loop.load(); }
    void SetLoop(bool on) override { loop.store(on); }
    int Width() const override {
        return video_dec != nullptr ? video_dec->width : 0;
    }
    int Height() const override {
        return video_dec != nullptr ? video_dec->height : 0;
    }
    double DurationSec() const override {
        return fmt_ctx != nullptr && fmt_ctx->duration != AV_NOPTS_VALUE
                   ? static_cast<double>(fmt_ctx->duration) / AV_TIME_BASE
                   : 0.0;
    }
    double FrameRate() const override {
        if (fmt_ctx == nullptr || video_stream < 0) return 0.0;
        const AVStream* stream = fmt_ctx->streams[video_stream];
        AVRational rate = stream->avg_frame_rate;
        if (rate.num <= 0 || rate.den <= 0) rate = stream->r_frame_rate;
        return rate.num > 0 && rate.den > 0 ? av_q2d(rate) : 0.0;
    }
    bool IsHardware() const override { return hw_active.load(); }
    int HwPixelFormat() const override {
        return hw_active.load() ? static_cast<int>(hw_pix_fmt) : -1;
    }
    bool HasAudio() const override {
        return audio_stream >= 0 && audio_dec != nullptr;
    }
    int AudioSampleRate() const override { return audio_out_rate; }
    int AudioChannels() const override { return audio_out_channels; }
    bool HasAudioOutput() const override {
        return audio_output != nullptr && !audio_output_failed.load() &&
               audio_output->IsOpen();
    }
    bool IsAudioOutputPlaying() const override {
        return audio_output != nullptr && !audio_output_failed.load() &&
               audio_output->IsPlaying();
    }
    void SetVolume(float value) override {
        if (!std::isfinite(value)) return;
        volume.store(std::max(0.0f, std::min(8.0f, value)));
    }
    float Volume() const override { return volume.load(); }
    void SetMuted(bool value) override { muted.store(value); }
    bool IsMuted() const override { return muted.load(); }
    void SetFrameCallback(FFPlayer::FrameCallback cb) override {
        std::lock_guard<std::mutex> lock(cb_mtx);
        video_cb = std::move(cb);
    }
    void SetAudioCallback(FFPlayer::AudioCallback cb) override {
        std::lock_guard<std::mutex> lock(cb_mtx);
        audio_cb = std::move(cb);
    }
    std::shared_mutex& OutputMutex() override { return frame_write_mtx; }
    void SetOutput(int w, int h, int stride, size_t size, void* buf) override {
        rt_w = w;
        rt_h = h;
        rt_stride = stride;
        rt_size = size;
        rt_buf = buf;
    }

    bool OpenVideo();
    bool OpenAudio();
    bool HasAudioCallback() const;
    bool OpenAudioOutput();
    void CloseAudioOutput();
    bool WriteAudioOutput(const AudioFrame& frame);
    bool TryOpenHw(const AVCodec* codec);
    bool OpenVideoSw(const AVCodec* codec);
    // 硬解设备创建 / 解码器打开成功后，真实解码若干帧并下载到系统内存，
    // 验证硬解确实可用；失败时调用方回退软解。
    bool ProbeHardwareDecode();
    void CloseHwDecoder();
    // 运行期硬解失败（解码或下载）时，原地重建软件解码器继续播放。
    bool SwitchVideoToSoftware();
    bool PrepareSws(const AVFrame* src, int dst_w, int dst_h);
    bool ConfigureAudio(const AVFrame* frame);

    void DemuxLoop();
    void DecodeVideo();
    void DecodeAudio();
    bool DoSeek(int64_t ms);
    void ThreadExit();

    bool DispatchVideo(AVFrame* frame);
    void DispatchAudio(AVFrame* frame, uint64_t frame_epoch);
    bool WaitForPts(int64_t pts_ms);
    void ApplyVolume(uint8_t* const* data,
                     int samples,
                     int channels,
                     AVSampleFormat format,
                     float gain);
    void FillVideoFrame(VideoFrame* out,
                        const AVFrame* frame,
                        PixelFmt format,
                        int native_format,
                        bool hardware) const;
    int64_t VideoPtsMs(const AVFrame* frame) const;
    int64_t AudioPtsMs(const AVFrame* frame) const;

    void JoinThreads();
    static AVPixelFormat GetHwFormat(AVCodecContext* ctx,
                                     const AVPixelFormat* pix_fmts);
    static int InterruptCallback(void* opaque);
};

void FFPlayer::Impl::SetErrorText(const std::string& text) {
    std::lock_guard<std::mutex> lock(err_mtx);
    last_err = text;
}

void FFPlayer::Impl::SetError(const char* what, int err) {
    char buffer[256] = {};
    av_strerror(err, buffer, sizeof(buffer));
    SetErrorText(std::string(what) + ": " + buffer);
}

void FFPlayer::Impl::ClearError() {
    std::lock_guard<std::mutex> lock(err_mtx);
    last_err.clear();
}

const char* FFPlayer::Impl::LastError() const {
    std::lock_guard<std::mutex> lock(err_mtx);
    thread_local std::string snapshot;
    snapshot = last_err;
    return snapshot.c_str();
}

bool FFPlayer::Impl::WaitForPts(int64_t pts_ms) {
    if (!opt.sync_to_pts) return true;
    return clock.Wait(pts_ms, paused, abort);
}

int64_t FFPlayer::Impl::VideoPtsMs(const AVFrame* frame) const {
    int64_t ts = frame->best_effort_timestamp;
    if (ts == AV_NOPTS_VALUE) ts = frame->pts;
    if (ts == AV_NOPTS_VALUE) return 0;
    return av_rescale_q(ts, video_tb, AVRational{1, 1000});
}

int64_t FFPlayer::Impl::AudioPtsMs(const AVFrame* frame) const {
    int64_t ts = frame->best_effort_timestamp;
    if (ts == AV_NOPTS_VALUE) ts = frame->pts;
    if (ts == AV_NOPTS_VALUE) return next_audio_pts_ms;
    return av_rescale_q(ts, audio_tb, AVRational{1, 1000});
}

void FFPlayer::Impl::FillVideoFrame(VideoFrame* out,
                                    const AVFrame* frame,
                                    PixelFmt format,
                                    int native_format,
                                    bool hardware) const {
    for (int i = 0; i < 4; ++i) {
        out->data[i] = frame->data[i];
        out->linesize[i] = frame->linesize[i];
    }
    out->width = frame->width;
    out->height = frame->height;
    out->format = format;
    out->native_format = native_format;
    out->hardware = hardware;
    out->hardware_frame = hardware ? frame : nullptr;
}

bool FFPlayer::Impl::Open(const char* url, const FFPlayer::Options& options) {
    ClearError();
    if (url == nullptr || *url == '\0') {
        SetErrorText("url is empty");
        return false;
    }
    if (options.audio_sample_rate < 0 ||
        options.audio_sample_rate > 384000) {
        SetErrorText("audio_sample_rate must be 0 or 1..384000");
        return false;
    }
    if (options.audio_channels < 0 || options.audio_channels > 8) {
        SetErrorText("audio_channels must be 0 or 1..8");
        return false;
    }
    if (options.out_width < 0 || options.out_height < 0 ||
        options.external_stride < 0) {
        SetErrorText("output dimensions / stride must be >= 0");
        return false;
    }
    if (options.audio_volume < 0.0f ||
        !std::isfinite(options.audio_volume)) {
        SetErrorText("audio_volume must be a finite value >= 0");
        return false;
    }
    if (options.external_buf != nullptr) {
        int expected = 0;
        if (options.out_fmt == PixelFmt::RGB24 ||
            options.out_fmt == PixelFmt::BGR24) {
            expected = (options.out_width * 3 + 3) & ~3;
        }
        if (expected > 0 && options.external_stride != expected) {
            SetErrorText(
                "external_stride must be 4-byte aligned to DIB stride");
            return false;
        }
    }

    // 使用 FFmpeg 前先确认运行库齐全，缺失时直接失败，不触碰任何 FFmpeg API。
    std::string missing_lib;
    if (!CheckFfmpegLibraries(&missing_lib)) {
        SetErrorText("FFmpeg library not found: " + missing_lib);
        return false;
    }

    Close();
    opt = options;
    opt.audio_volume = std::max(0.0f, std::min(8.0f, options.audio_volume));
    loop.store(opt.loop);
    volume.store(opt.audio_volume);
    muted.store(false);

    fmt_ctx = avformat_alloc_context();
    if (fmt_ctx == nullptr) {
        SetErrorText("avformat_alloc_context failed");
        return false;
    }
    fmt_ctx->interrupt_callback.callback = &Impl::InterruptCallback;
    fmt_ctx->interrupt_callback.opaque = this;

    int ret = avformat_open_input(&fmt_ctx, url, nullptr, nullptr);
    if (ret < 0) {
        SetError("avformat_open_input", ret);
        Close();
        return false;
    }
    ret = avformat_find_stream_info(fmt_ctx, nullptr);
    if (ret < 0) {
        SetError("avformat_find_stream_info", ret);
        Close();
        return false;
    }

    ret = av_find_best_stream(fmt_ctx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (ret >= 0) {
        video_stream = ret;
        video_tb = fmt_ctx->streams[video_stream]->time_base;
    }
    if (opt.enable_audio) {
        ret = av_find_best_stream(fmt_ctx, AVMEDIA_TYPE_AUDIO, -1, -1,
                                  nullptr, 0);
        if (ret >= 0) {
            audio_stream = ret;
            audio_tb = fmt_ctx->streams[audio_stream]->time_base;
        }
    }

    if (video_stream < 0 && audio_stream < 0) {
        SetErrorText("no audio or video stream found");
        Close();
        return false;
    }

    if (video_stream >= 0 && !OpenVideo()) {
        Close();
        return false;
    }
    if (audio_stream >= 0 && !OpenAudio()) {
        Close();
        return false;
    }

    if (fmt_ctx->start_time != AV_NOPTS_VALUE &&
        fmt_ctx->start_time != 0) {
        start_pts_ms = fmt_ctx->start_time * 1000 / AV_TIME_BASE;
        if (start_pts_ms < 0) start_pts_ms = 0;
    } else {
        start_pts_ms = 0;
    }

    if (video_dec != nullptr) {
        rt_w = opt.out_width > 0 ? opt.out_width : video_dec->width;
        rt_h = opt.out_height > 0 ? opt.out_height : video_dec->height;
        rt_buf = opt.external_buf;
        rt_stride = opt.external_stride > 0
                        ? opt.external_stride
                        : ((rt_w * 3 + 3) & ~3);
        rt_size = opt.external_size > 0
                      ? opt.external_size
                      : static_cast<size_t>(rt_stride) * rt_h;
    }
    sws_cached_w = sws_cached_h = 0;
    sws_src_w = sws_src_h = 0;
    lb_cache.reset();
    return true;
}

void FFPlayer::Impl::Close() {
    Stop();
    CloseAudioOutput();

    if (swr != nullptr) swr_free(&swr);
    if (audio_out_layout_inited) {
        av_channel_layout_uninit(&audio_out_layout);
        audio_out_layout_inited = false;
    }
    if (audio_in_layout_inited) {
        av_channel_layout_uninit(&audio_in_layout);
        audio_in_layout_inited = false;
    }
    if (sws != nullptr) {
        sws_freeContext(sws);
        sws = nullptr;
    }
    if (video_dec != nullptr) avcodec_free_context(&video_dec);
    if (audio_dec != nullptr) avcodec_free_context(&audio_dec);
    if (fmt_ctx != nullptr) avformat_close_input(&fmt_ctx);
    if (hw_device != nullptr) av_buffer_unref(&hw_device);

    video_queue.Reset();
    audio_queue.Reset();

    video_stream = -1;
    audio_stream = -1;
    start_pts_ms = 0;
    hw_active.store(false);
    last_video_pts_ms.store(0);
    hw_pix_fmt = AV_PIX_FMT_NONE;
    hw_type = AV_HWDEVICE_TYPE_NONE;
    in_pix = AV_PIX_FMT_NONE;
    out_pix = AV_PIX_FMT_NONE;
    out_w = out_h = 0;
    rt_w = rt_h = 0;
    rt_stride = 0;
    rt_size = 0;
    rt_buf = nullptr;
    sws_cached_w = sws_cached_h = 0;
    sws_src_w = sws_src_h = 0;
    lb_cache.reset();
    audio_out_rate = 0;
    audio_out_channels = 0;
    audio_out_fmt = AV_SAMPLE_FMT_S16;
    audio_configured = false;
    audio_in_rate = 0;
    audio_in_channels = 0;
    audio_in_fmt = AV_SAMPLE_FMT_NONE;
    audio_buffer.clear();
    next_audio_pts_ms = 0;
    video_tb = AVRational{0, 1};
    audio_tb = AVRational{0, 1};
    seek_request.store(-1);
    ++epoch;
    running.store(false);
}

bool FFPlayer::Impl::OpenVideo() {
    AVStream* stream = fmt_ctx->streams[video_stream];
    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (codec == nullptr) {
        SetErrorText("no decoder for video codec");
        return false;
    }

    bool hw_ok = false;
    if (opt.enable_hw && opt.hw_mode != HwFrameMode::FallbackToSw) {
        // 设备创建 / 解码器打开成功并不能保证真的能出帧：虚拟机 WARP、
        // 驱动异常时会在 send/receive 或下载到系统内存时失败。用真实
        // 解码探测一次，失败就回退软解，避免黑屏。
        hw_ok = TryOpenHw(codec) && ProbeHardwareDecode();
        if (!hw_ok) CloseHwDecoder();
    }
    if (!hw_ok) {
        if (!OpenVideoSw(codec)) return false;
        hw_pix_fmt = AV_PIX_FMT_NONE;
        hw_type = AV_HWDEVICE_TYPE_NONE;
    }
    return true;
}

bool FFPlayer::Impl::OpenAudio() {
    AVStream* stream = fmt_ctx->streams[audio_stream];
    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (codec == nullptr) {
        SetErrorText("no decoder for audio codec");
        return false;
    }
    audio_dec = avcodec_alloc_context3(codec);
    if (audio_dec == nullptr) {
        SetErrorText("avcodec_alloc_context3(audio) failed");
        return false;
    }
    int ret = avcodec_parameters_to_context(audio_dec, stream->codecpar);
    if (ret < 0) {
        SetError("avcodec_parameters_to_context(audio)", ret);
        return false;
    }
    audio_dec->pkt_timebase = stream->time_base;
    ret = avcodec_open2(audio_dec, codec, nullptr);
    if (ret < 0) {
        SetError("avcodec_open2(audio)", ret);
        return false;
    }

    int source_channels = audio_dec->ch_layout.nb_channels;
    if (source_channels <= 0) source_channels = 2;
    if (source_channels > 8) source_channels = 8;
    int out_channels = opt.audio_channels > 0 ? opt.audio_channels
                                              : source_channels;
    if (out_channels <= 0) out_channels = 2;
    if (out_channels > 8) out_channels = 8;
    int out_rate = opt.audio_sample_rate > 0 ? opt.audio_sample_rate
                                             : audio_dec->sample_rate;
    if (out_rate <= 0) out_rate = stream->codecpar->sample_rate;
    if (out_rate <= 0) out_rate = 44100;

    audio_out_rate = out_rate;
    audio_out_channels = out_channels;
    audio_out_fmt = ToAvSampleFormat(opt.audio_format);

    if (opt.audio_channels > 0 ||
        audio_dec->ch_layout.nb_channels > 8) {
        av_channel_layout_default(&audio_out_layout, out_channels);
    } else if (audio_dec->ch_layout.nb_channels > 0) {
        if (av_channel_layout_copy(&audio_out_layout,
                                   &audio_dec->ch_layout) < 0 ||
            !av_channel_layout_check(&audio_out_layout)) {
            av_channel_layout_uninit(&audio_out_layout);
            av_channel_layout_default(&audio_out_layout, out_channels);
        }
    } else {
        av_channel_layout_default(&audio_out_layout, out_channels);
    }
    audio_out_layout_inited = true;
    audio_configured = false;
    if (opt.enable_audio_output && !HasAudioCallback()) {
        OpenAudioOutput();
    }
    return true;
}

bool FFPlayer::Impl::HasAudioCallback() const {
    std::lock_guard<std::mutex> lock(cb_mtx);
    return static_cast<bool>(audio_cb);
}

bool FFPlayer::Impl::OpenAudioOutput() {
    CloseAudioOutput();
    if (!opt.enable_audio_output || HasAudioCallback()) return false;
    auto output = std::make_unique<DirectSoundPlayer>();
    if (!output->Open(audio_out_rate, audio_out_channels, 16)) {
        return false;
    }
    audio_output = std::move(output);
    audio_output_failed.store(false);
    return true;
}

void FFPlayer::Impl::CloseAudioOutput() {
    if (audio_output != nullptr) {
        audio_output->Close();
        audio_output.reset();
    }
    audio_output_samples.clear();
    audio_output_failed.store(false);
}

bool FFPlayer::Impl::WriteAudioOutput(const AudioFrame& frame) {
    if (audio_output == nullptr || !audio_output->IsOpen()) return false;
    if (frame.samples <= 0 || frame.channels <= 0) return true;

    const size_t total = static_cast<size_t>(frame.samples) * frame.channels;
    const int16_t* data = nullptr;
    size_t bytes = 0;

    if (frame.format == AudioSampleFormat::S16 &&
        frame.data[0] != nullptr) {
        data = reinterpret_cast<const int16_t*>(frame.data[0]);
        bytes = total * sizeof(int16_t);
    } else {
        audio_output_samples.resize(total);
        switch (frame.format) {
            case AudioSampleFormat::S16:
                data = reinterpret_cast<const int16_t*>(frame.data[0]);
                bytes = total * sizeof(int16_t);
                break;
            case AudioSampleFormat::S16P:
                for (int channel = 0; channel < frame.channels; ++channel) {
                    const auto* plane =
                        reinterpret_cast<const int16_t*>(
                            frame.data[channel]);
                    if (plane == nullptr) return false;
                    for (int sample = 0; sample < frame.samples; ++sample) {
                        audio_output_samples[static_cast<size_t>(sample) *
                                                 frame.channels +
                                             channel] = plane[sample];
                    }
                }
                data = audio_output_samples.data();
                bytes = total * sizeof(int16_t);
                break;
            case AudioSampleFormat::Float: {
                const auto* samples =
                    reinterpret_cast<const float*>(frame.data[0]);
                if (samples == nullptr) return false;
                for (size_t index = 0; index < total; ++index) {
                    const double value = std::max(
                        -1.0, std::min(1.0,
                                       static_cast<double>(samples[index])));
                    audio_output_samples[index] = static_cast<int16_t>(
                        std::lrint(value * 32767.0));
                }
                data = audio_output_samples.data();
                bytes = total * sizeof(int16_t);
                break;
            }
            case AudioSampleFormat::FloatP:
                for (int channel = 0; channel < frame.channels; ++channel) {
                    const auto* plane =
                        reinterpret_cast<const float*>(frame.data[channel]);
                    if (plane == nullptr) return false;
                    for (int sample = 0; sample < frame.samples; ++sample) {
                        const double value = std::max(
                            -1.0, std::min(1.0,
                                           static_cast<double>(plane[sample])));
                        audio_output_samples[static_cast<size_t>(sample) *
                                                 frame.channels +
                                             channel] = static_cast<int16_t>(
                            std::lrint(value * 32767.0));
                    }
                }
                data = audio_output_samples.data();
                bytes = total * sizeof(int16_t);
                break;
        }
    }

    if (data == nullptr || bytes == 0) return true;
    if (audio_output->Write(data, bytes)) return true;
    if (audio_transition.load() || abort.load()) return false;
    audio_output_failed.store(true);
    audio_output->Stop();
    return false;
}

bool FFPlayer::Impl::TryOpenHw(const AVCodec* codec) {
    std::vector<AVHWDeviceType> candidates;
    const AVHWDeviceType requested = ToAvHwDeviceType(opt.hw_device_type);
    if (requested != AV_HWDEVICE_TYPE_NONE) {
        candidates.push_back(requested);
    } else {
        AVHWDeviceType type = AV_HWDEVICE_TYPE_NONE;
        while ((type = av_hwdevice_iterate_types(type)) !=
               AV_HWDEVICE_TYPE_NONE) {
            candidates.push_back(type);
        }
        std::stable_sort(candidates.begin(), candidates.end(),
                         [](AVHWDeviceType a, AVHWDeviceType b) {
                             return hw_priority(a) < hw_priority(b);
                         });
    }

    for (AVHWDeviceType type : candidates) {
        const AVCodecHWConfig* config = nullptr;
        for (int index = 0;; ++index) {
            const AVCodecHWConfig* candidate =
                avcodec_get_hw_config(codec, index);
            if (candidate == nullptr) break;
            if ((candidate->methods &
                 AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) &&
                candidate->device_type == type) {
                config = candidate;
                break;
            }
        }
        if (config == nullptr) continue;

        AVBufferRef* device = nullptr;
        if (av_hwdevice_ctx_create(&device, type, nullptr, nullptr, 0) < 0) {
            continue;
        }

        AVCodecContext* context = avcodec_alloc_context3(codec);
        if (context == nullptr) {
            av_buffer_unref(&device);
            continue;
        }
        int ret = avcodec_parameters_to_context(
            context, fmt_ctx->streams[video_stream]->codecpar);
        if (ret < 0) {
            avcodec_free_context(&context);
            av_buffer_unref(&device);
            continue;
        }

        context->pkt_timebase = video_tb;
        context->hw_device_ctx = av_buffer_ref(device);
        context->opaque = this;
        context->get_format = &Impl::GetHwFormat;
        hw_pix_fmt = config->pix_fmt;
        hw_type = type;

        ret = avcodec_open2(context, codec, nullptr);
        if (ret < 0) {
            hw_pix_fmt = AV_PIX_FMT_NONE;
            hw_type = AV_HWDEVICE_TYPE_NONE;
            avcodec_free_context(&context);
            av_buffer_unref(&device);
            continue;
        }

        video_dec = context;
        hw_device = device;
        hw_active.store(true);
        return true;
    }
    return false;
}

bool FFPlayer::Impl::OpenVideoSw(const AVCodec* codec) {
    hw_active.store(false);
    video_dec = avcodec_alloc_context3(codec);
    if (video_dec == nullptr) {
        SetErrorText("avcodec_alloc_context3(video) failed");
        return false;
    }
    int ret = avcodec_parameters_to_context(
        video_dec, fmt_ctx->streams[video_stream]->codecpar);
    if (ret < 0) {
        SetError("avcodec_parameters_to_context(video)", ret);
        return false;
    }
    video_dec->pkt_timebase = video_tb;
    ret = avcodec_open2(video_dec, codec, nullptr);
    if (ret < 0) {
        SetError("avcodec_open2(video)", ret);
        return false;
    }
    return true;
}

void FFPlayer::Impl::CloseHwDecoder() {
    hw_active.store(false);
    if (video_dec != nullptr) avcodec_free_context(&video_dec);
    if (hw_device != nullptr) av_buffer_unref(&hw_device);
    hw_pix_fmt = AV_PIX_FMT_NONE;
    hw_type = AV_HWDEVICE_TYPE_NONE;
}

bool FFPlayer::Impl::SwitchVideoToSoftware() {
    if (!hw_active.load() || video_dec == nullptr) return false;
    // codec 是 FFmpeg 全局只读对象，释放硬解上下文后仍然有效。
    const AVCodec* codec = avcodec_find_decoder(video_dec->codec_id);
    if (codec == nullptr) return false;

    CloseHwDecoder();
    if (!OpenVideoSw(codec)) {
        SetErrorText("hardware decode failed and software fallback failed");
        return false;
    }
    avcodec_flush_buffers(video_dec);
    // 软解不能从 GOP 中间接着解，否则参考帧缺失会花屏/刷日志；
    // 请求 demux 线程回到最近一帧的关键帧重新开始。
    const int64_t resume = last_video_pts_ms.load();
    if (resume > 0) seek_request.store(resume);
    SetErrorText("hardware decode failed at runtime, switched to software");
    return true;
}

bool FFPlayer::Impl::ProbeHardwareDecode() {
    if (fmt_ctx == nullptr || video_dec == nullptr || video_stream < 0) {
        return false;
    }

    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    AVFrame* sw_frame = av_frame_alloc();
    if (packet == nullptr || frame == nullptr || sw_frame == nullptr) {
        if (packet != nullptr) av_packet_free(&packet);
        if (frame != nullptr) av_frame_free(&frame);
        if (sw_frame != nullptr) av_frame_free(&sw_frame);
        return false;
    }

    // 探测到 3 帧可下载的硬件帧即认为硬解可用；短片不足 3 帧时
    // 只要成功解出至少 1 帧也算可用。
    constexpr int kMaxVideoPackets = 64;
    constexpr int kTargetVerifiedFrames = 3;
    const auto probe_begin = std::chrono::steady_clock::now();
    int video_packets = 0;
    int verified_frames = 0;
    bool saw_frame = false;
    bool failed = false;

    while (video_packets < kMaxVideoPackets &&
           verified_frames < kTargetVerifiedFrames && !failed) {
        // 非阻塞 / 慢速流不能让 open() 无限等待：探测最多 2 秒。
        if (std::chrono::steady_clock::now() - probe_begin >
            std::chrono::seconds(2)) {
            failed = true;
            break;
        }
        const int read_ret = av_read_frame(fmt_ctx, packet);
        if (read_ret == AVERROR(EAGAIN)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        if (read_ret < 0) break;  // EOF 或读取错误

        if (packet->stream_index != video_stream) {
            av_packet_unref(packet);
            continue;
        }
        ++video_packets;

        int ret = avcodec_send_packet(video_dec, packet);
        if (ret == AVERROR(EAGAIN)) {
            // 输出队列未取完：先取一帧，再重发同一个包。
            ret = avcodec_receive_frame(video_dec, frame);
            if (ret >= 0) {
                saw_frame = true;
                if (frame->format != hw_pix_fmt ||
                    av_hwframe_transfer_data(sw_frame, frame, 0) < 0 ||
                    sw_frame->data[0] == nullptr) {
                    failed = true;
                } else {
                    ++verified_frames;
                }
                av_frame_unref(sw_frame);
                av_frame_unref(frame);
            }
            if (!failed) ret = avcodec_send_packet(video_dec, packet);
        }
        av_packet_unref(packet);
        if (failed) break;
        if (ret < 0 && ret != AVERROR(EAGAIN) && ret != AVERROR_EOF) {
            failed = true;
            break;
        }

        while (!failed) {
            ret = avcodec_receive_frame(video_dec, frame);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) break;
            if (ret < 0) {
                failed = true;
                break;
            }
            saw_frame = true;
            if (frame->format != hw_pix_fmt) {
                // 解码器没有输出硬件帧，说明 get_format 已回退，硬解不可用。
                failed = true;
            } else if (av_hwframe_transfer_data(sw_frame, frame, 0) < 0 ||
                       sw_frame->data[0] == nullptr) {
                // 虚拟机 WARP / 驱动异常常见：能解码但不能下载到系统内存。
                failed = true;
            } else {
                ++verified_frames;
            }
            av_frame_unref(sw_frame);
            av_frame_unref(frame);
            if (failed || verified_frames >= kTargetVerifiedFrames) break;
        }
    }

    av_frame_free(&sw_frame);
    av_frame_free(&frame);
    av_packet_free(&packet);

    const bool ok = !failed && saw_frame && verified_frames > 0;

    // 探测消耗了包，必须回到开头：成功时后续 demux 从头读，失败时
    // 软解回退也从同一位置开始。回卷失败则视为硬解不可用。
    if (av_seek_frame(fmt_ctx, video_stream, 0, AVSEEK_FLAG_BACKWARD) < 0) {
        return false;
    }
    avcodec_flush_buffers(video_dec);
    return ok;
}

AVPixelFormat FFPlayer::Impl::GetHwFormat(
    AVCodecContext* ctx, const AVPixelFormat* pix_fmts) {
    auto* self = static_cast<Impl*>(ctx->opaque);
    if (self != nullptr && self->hw_pix_fmt != AV_PIX_FMT_NONE) {
        for (const AVPixelFormat* pixel = pix_fmts;
             *pixel != AV_PIX_FMT_NONE; ++pixel) {
            if (*pixel == self->hw_pix_fmt) return *pixel;
        }
    }
    return AV_PIX_FMT_NONE;
}

int FFPlayer::Impl::InterruptCallback(void* opaque) {
    auto* self = static_cast<Impl*>(opaque);
    return (self != nullptr && self->abort.load()) ? 1 : 0;
}

bool FFPlayer::Impl::PrepareSws(const AVFrame* src, int dst_w, int dst_h) {
    AVPixelFormat dst_format = AV_PIX_FMT_NONE;
    switch (opt.out_fmt) {
        case PixelFmt::RGB24:
            dst_format = AV_PIX_FMT_RGB24;
            break;
        case PixelFmt::BGR24:
            dst_format = AV_PIX_FMT_BGR24;
            break;
        case PixelFmt::YUV420P:
            dst_format = AV_PIX_FMT_YUV420P;
            break;
        default:
            return false;
    }

    if (sws != nullptr && dst_w == sws_cached_w && dst_h == sws_cached_h &&
        src->format == in_pix && src->width == sws_src_w &&
        src->height == sws_src_h) {
        return true;
    }
    if (sws != nullptr) {
        sws_freeContext(sws);
        sws = nullptr;
    }

    sws = sws_getContext(src->width, src->height,
                         static_cast<AVPixelFormat>(src->format), dst_w, dst_h,
                         dst_format, SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (sws == nullptr) {
        SetErrorText("sws_getContext failed");
        return false;
    }

    in_pix = static_cast<AVPixelFormat>(src->format);
    out_pix = dst_format;
    out_w = dst_w;
    out_h = dst_h;
    sws_cached_w = dst_w;
    sws_cached_h = dst_h;
    sws_src_w = src->width;
    sws_src_h = src->height;
    return true;
}

bool FFPlayer::Impl::DispatchVideo(AVFrame* frame) {
    if (frame == nullptr) return true;
    const int64_t pts_ms = VideoPtsMs(frame);
    last_video_pts_ms.store(pts_ms);

    const bool is_hw =
        hw_pix_fmt != AV_PIX_FMT_NONE && frame->format == hw_pix_fmt;

    if (is_hw && opt.hw_mode == HwFrameMode::ZeroCopy) {
        VideoFrame output;
        FillVideoFrame(&output, frame, PixelFmt::Native, frame->format, true);
        output.pts_ms = pts_ms;
        if (!WaitForPts(pts_ms)) return true;
        FrameCallback callback;
        {
            std::lock_guard<std::mutex> lock(cb_mtx);
            callback = video_cb;
        }
        if (callback) {
            try {
                callback(output, pts_ms);
            } catch (...) {
            }
        }
        return true;
    }

    AVFrame* downloaded = nullptr;
    const AVFrame* src = frame;
    if (is_hw) {
        downloaded = av_frame_alloc();
        if (downloaded == nullptr) return true;
        int ret = av_hwframe_transfer_data(downloaded, frame, 0);
        if (ret < 0) {
            // 探测通过后仍可能在运行期下载失败（驱动/设备被占用等）。
            // 返回 false，让 DecodeVideo 原地切软解，避免持续黑屏。
            SetError("av_hwframe_transfer_data", ret);
            av_frame_free(&downloaded);
            return false;
        }
        av_frame_copy_props(downloaded, frame);
        src = downloaded;
    }

    if (opt.out_fmt == PixelFmt::Native) {
        VideoFrame output;
        FillVideoFrame(&output, src, PixelFmt::Native, src->format, false);
        output.pts_ms = pts_ms;
        if (WaitForPts(pts_ms)) {
            FrameCallback callback;
            {
                std::lock_guard<std::mutex> lock(cb_mtx);
                callback = video_cb;
            }
            if (callback) {
                try {
                    callback(output, pts_ms);
                } catch (...) {
                }
            }
        }
        av_frame_free(&downloaded);
        return true;
    }

    AVFrame* tmp = nullptr;
    VideoFrame output;
    {
        std::shared_lock<std::shared_mutex> lock(frame_write_mtx);

        const int cfg_w = rt_w;
        const int cfg_h = rt_h;
        const int cfg_stride = rt_stride;
        const size_t cfg_size = rt_size;
        void* cfg_buf = rt_buf;

        int sws_w = src->width;
        int sws_h = src->height;
        int off_x = 0;
        int off_y = 0;
        int container_w = sws_w;
        int container_h = sws_h;

        const int bpp =
            (opt.out_fmt == PixelFmt::RGB24 || opt.out_fmt == PixelFmt::BGR24)
                ? 3
                : 0;
        const bool use_letterbox =
            opt.letterbox && bpp > 0 && cfg_w > 0 && cfg_h > 0;

        if (use_letterbox) {
            container_w = cfg_w;
            container_h = cfg_h;
            compute_letterbox(src->width, src->height, container_w, container_h,
                              &sws_w, &sws_h, &off_x, &off_y);
        } else {
            sws_w = cfg_w > 0 ? cfg_w : src->width;
            sws_h = cfg_h > 0 ? cfg_h : src->height;
            container_w = sws_w;
            container_h = sws_h;
        }

        if (!PrepareSws(src, sws_w, sws_h)) {
            av_frame_free(&downloaded);
            return true;
        }

        const bool use_external =
            bpp > 0 && cfg_buf != nullptr && cfg_stride > 0 &&
            cfg_size >= static_cast<size_t>(cfg_stride) * container_h;

        if (use_external) {
            uint8_t* base = static_cast<uint8_t*>(cfg_buf);
            const int stride = cfg_stride;

            if (use_letterbox &&
                (sws_w != container_w || sws_h != container_h)) {
                LetterboxCache& cache = lb_cache;
                if (!cache.valid || cache.cw != container_w ||
                    cache.ch != container_h || cache.sw != sws_w ||
                    cache.sh != sws_h || cache.ox != off_x ||
                    cache.oy != off_y || cache.stride != stride) {
                    fill_borders(base, stride, bpp, container_w, container_h,
                                 sws_w, sws_h, off_x, off_y);
                    cache = {container_w, container_h, sws_w, sws_h,
                             off_x, off_y, stride, true};
                }
            }

            uint8_t* dst0 = base + static_cast<size_t>(off_y) * stride +
                            static_cast<size_t>(off_x) * bpp;
            uint8_t* dst_data[4] = {dst0, nullptr, nullptr, nullptr};
            int dst_lines[4] = {stride, 0, 0, 0};
            sws_scale(sws, src->data, src->linesize, 0, src->height, dst_data,
                      dst_lines);

            output.data[0] = base;
            output.linesize[0] = stride;
            output.width = container_w;
            output.height = container_h;
            output.format = opt.out_fmt;
            output.native_format = out_pix;
            output.hardware = false;
            output.hardware_frame = nullptr;
            output.pts_ms = pts_ms;
        } else {
            tmp = av_frame_alloc();
            if (tmp == nullptr) {
                av_frame_free(&downloaded);
                return true;
            }
            tmp->format = out_pix;
            tmp->width = container_w;
            tmp->height = container_h;
            if (av_frame_get_buffer(tmp, 32) < 0) {
                av_frame_free(&tmp);
                av_frame_free(&downloaded);
                return true;
            }

            if (bpp > 0) {
                if (use_letterbox &&
                    (sws_w != container_w || sws_h != container_h)) {
                    fill_borders(tmp->data[0], tmp->linesize[0], bpp,
                                 container_w, container_h, sws_w, sws_h, off_x,
                                 off_y);
                } else {
                    std::memset(tmp->data[0], 0,
                                static_cast<size_t>(tmp->linesize[0]) *
                                    container_h);
                }
                uint8_t* dst0 =
                    tmp->data[0] + static_cast<size_t>(off_y) * tmp->linesize[0] +
                    static_cast<size_t>(off_x) * bpp;
                uint8_t* dst_data[4] = {dst0, nullptr, nullptr, nullptr};
                int dst_lines[4] = {tmp->linesize[0], 0, 0, 0};
                sws_scale(sws, src->data, src->linesize, 0, src->height,
                          dst_data, dst_lines);
            } else {
                sws_scale(sws, src->data, src->linesize, 0, src->height,
                          tmp->data, tmp->linesize);
            }

            tmp->pts = src->pts;
            tmp->best_effort_timestamp = src->best_effort_timestamp;
            FillVideoFrame(&output, tmp, opt.out_fmt, out_pix, false);
            output.width = container_w;
            output.height = container_h;
            output.pts_ms = pts_ms;
        }
    }

    if (WaitForPts(pts_ms)) {
        FrameCallback callback;
        {
            std::lock_guard<std::mutex> lock(cb_mtx);
            callback = video_cb;
        }
        if (callback) {
            try {
                callback(output, pts_ms);
            } catch (...) {
            }
        }
    }

    if (tmp != nullptr) av_frame_free(&tmp);
    av_frame_free(&downloaded);
    return true;
}

bool FFPlayer::Impl::ConfigureAudio(const AVFrame* frame) {
    const int input_rate = frame->sample_rate > 0 ? frame->sample_rate
                                                  : audio_out_rate;
    const AVSampleFormat input_fmt =
        static_cast<AVSampleFormat>(frame->format);
    if (input_rate <= 0 ||
        av_get_bytes_per_sample(input_fmt) <= 0) {
        SetErrorText("invalid audio frame format");
        return false;
    }

    AVChannelLayout input_layout{};
    if (frame->ch_layout.nb_channels > 0) {
        if (av_channel_layout_copy(&input_layout, &frame->ch_layout) < 0) {
            av_channel_layout_uninit(&input_layout);
            av_channel_layout_default(&input_layout, audio_out_channels);
        }
    } else {
        av_channel_layout_default(&input_layout, audio_out_channels);
    }
    if (!av_channel_layout_check(&input_layout)) {
        av_channel_layout_uninit(&input_layout);
        av_channel_layout_default(&input_layout, audio_out_channels);
    }

    const int input_channels = input_layout.nb_channels;
    if (audio_configured && swr != nullptr && input_rate == audio_in_rate &&
        input_fmt == audio_in_fmt && input_channels == audio_in_channels &&
        audio_in_layout_inited &&
        av_channel_layout_compare(&input_layout, &audio_in_layout) == 0) {
        av_channel_layout_uninit(&input_layout);
        return true;
    }

    if (swr != nullptr) swr_free(&swr);
    if (audio_in_layout_inited) {
        av_channel_layout_uninit(&audio_in_layout);
        audio_in_layout_inited = false;
    }

    int ret = swr_alloc_set_opts2(
        &swr, &audio_out_layout, audio_out_fmt, audio_out_rate, &input_layout,
        input_fmt, input_rate, 0, nullptr);
    if (ret < 0 || swr == nullptr) {
        av_channel_layout_uninit(&input_layout);
        SetError("swr_alloc_set_opts2", ret);
        return false;
    }
    ret = swr_init(swr);
    if (ret < 0) {
        swr_free(&swr);
        av_channel_layout_uninit(&input_layout);
        SetError("swr_init", ret);
        return false;
    }

    audio_in_rate = input_rate;
    audio_in_channels = input_channels;
    audio_in_fmt = input_fmt;
    audio_in_layout = input_layout;
    audio_in_layout_inited = true;
    audio_configured = true;
    return true;
}

void FFPlayer::Impl::ApplyVolume(uint8_t* const* data,
                                 int samples,
                                 int channels,
                                 AVSampleFormat format,
                                 float gain) {
    if (samples <= 0 || channels <= 0) return;
    if (gain == 1.0f) return;

    const bool planar = av_sample_fmt_is_planar(format) != 0;
    const int total = planar ? samples : samples * channels;
    const int planes = planar ? channels : 1;

    for (int plane = 0; plane < planes; ++plane) {
        uint8_t* buffer = data[plane];
        if (buffer == nullptr) continue;
        switch (format) {
            case AV_SAMPLE_FMT_S16:
            case AV_SAMPLE_FMT_S16P: {
                auto* samples16 = reinterpret_cast<int16_t*>(buffer);
                for (int index = 0; index < total; ++index) {
                    long value = std::lrint(
                        static_cast<double>(samples16[index]) * gain);
                    value = std::max<long>(-32768, std::min<long>(32767, value));
                    samples16[index] = static_cast<int16_t>(value);
                }
                break;
            }
            case AV_SAMPLE_FMT_FLT:
            case AV_SAMPLE_FMT_FLTP: {
                auto* samples_float = reinterpret_cast<float*>(buffer);
                for (int index = 0; index < total; ++index) {
                    samples_float[index] *= gain;
                }
                break;
            }
            default:
                break;
        }
    }
}

void FFPlayer::Impl::DispatchAudio(AVFrame* frame, uint64_t frame_epoch) {
    if (frame == nullptr) return;

    AudioCallback callback;
    {
        std::lock_guard<std::mutex> lock(cb_mtx);
        callback = audio_cb;
    }
    const bool output_active =
        audio_output != nullptr && !audio_output_failed.load() &&
        audio_output->IsOpen();
    if (!callback && !output_active) return;

    if (!ConfigureAudio(frame)) return;

    const int64_t delay = swr_get_delay(swr, audio_in_rate);
    int out_capacity = static_cast<int>(av_rescale_rnd(
        delay + frame->nb_samples, audio_out_rate, audio_in_rate,
        AV_ROUND_UP));
    if (out_capacity <= 0) out_capacity = 1;

    const int bytes_per_sample = av_get_bytes_per_sample(audio_out_fmt);
    int buffer_size = av_samples_get_buffer_size(
        nullptr, audio_out_channels, out_capacity, audio_out_fmt, 1);
    if (buffer_size <= 0) return;
    audio_buffer.resize(static_cast<size_t>(buffer_size));

    uint8_t* out_data[8] = {};
    int out_linesize = 0;
    int ret = av_samples_fill_arrays(
        out_data, &out_linesize, audio_buffer.data(), audio_out_channels,
        out_capacity, audio_out_fmt, 1);
    if (ret < 0) return;

    ret = swr_convert(swr, out_data, out_capacity,
                      const_cast<const uint8_t**>(frame->extended_data),
                      frame->nb_samples);
    if (ret < 0) {
        SetError("swr_convert", ret);
        return;
    }
    const int converted = ret;
    if (converted <= 0) return;

    const float gain =
        muted.load() ? 0.0f : std::max(0.0f, std::min(8.0f, volume.load()));
    ApplyVolume(out_data, converted, audio_out_channels, audio_out_fmt, gain);

    AudioFrame output;
    output.samples = converted;
    output.sample_rate = audio_out_rate;
    output.channels = audio_out_channels;
    output.format = ToPublicSampleFormat(audio_out_fmt);
    output.pts_ms = AudioPtsMs(frame);
    next_audio_pts_ms =
        output.pts_ms +
        static_cast<int64_t>(converted) * 1000 / audio_out_rate;

    const bool planar = av_sample_fmt_is_planar(audio_out_fmt) != 0;
    if (planar) {
        for (int channel = 0; channel < audio_out_channels; ++channel) {
            output.data[channel] = out_data[channel];
            output.linesize[channel] = converted * bytes_per_sample;
        }
    } else {
        output.data[0] = out_data[0];
        output.linesize[0] = converted * audio_out_channels * bytes_per_sample;
    }

    if (!WaitForPts(output.pts_ms)) return;

    std::lock_guard<std::mutex> output_lock(audio_write_mtx);
    if (audio_transition.load() || frame_epoch != epoch.load() ||
        abort.load()) {
        return;
    }
    if (callback) {
        try {
            callback(output, output.pts_ms);
        } catch (...) {
        }
    } else {
        WriteAudioOutput(output);
    }
}

void FFPlayer::Impl::DecodeVideo() {
    AVFrame* frame = av_frame_alloc();
    if (frame == nullptr) {
        SetErrorText("av_frame_alloc(video) failed");
        abort.store(true);
        ThreadExit();
        return;
    }

    uint64_t applied_epoch = epoch.load();
    // 运行期切软解后，demux 会按 seek_request 回到关键帧；在 epoch
    // 变化前丢弃队列里的旧包，避免软解从 GOP 中间解码产生花屏。
    uint64_t fallback_epoch = 0;
    bool draining_after_fallback = false;
    while (!abort.load()) {
        QueuedPacket item;
        if (!video_queue.Pop(&item)) break;

        const uint64_t current_epoch = epoch.load();
        if (draining_after_fallback) {
            if (current_epoch == fallback_epoch) {
                av_packet_free(&item.packet);
                continue;
            }
            draining_after_fallback = false;
        }
        if (item.eof) {
            if (item.epoch == current_epoch && video_dec != nullptr) {
                if (avcodec_send_packet(video_dec, nullptr) >= 0) {
                    while (!abort.load()) {
                        int ret = avcodec_receive_frame(video_dec, frame);
                        if (ret == AVERROR(EAGAIN) ||
                            ret == AVERROR_EOF) {
                            break;
                        }
                        if (ret < 0) break;
                        if (epoch.load() == current_epoch) {
                            if (!DispatchVideo(frame) &&
                                !SwitchVideoToSoftware()) {
                                abort.store(true);
                                break;
                            }
                        }
                        av_frame_unref(frame);
                    }
                }
                video_queue.AckEof(current_epoch);
            }
            continue;
        }
        if (item.epoch != current_epoch) {
            av_packet_free(&item.packet);
            continue;
        }
        if (applied_epoch != current_epoch) {
            avcodec_flush_buffers(video_dec);
            applied_epoch = current_epoch;
        }

        int ret = avcodec_send_packet(video_dec, item.packet);
        av_packet_free(&item.packet);
        if (ret < 0 && ret != AVERROR(EAGAIN) && ret != AVERROR_EOF) {
            // 运行期硬解失败：原地切软解，丢弃旧包等待 demux 重新 seek。
            if (SwitchVideoToSoftware()) {
                draining_after_fallback = true;
                fallback_epoch = current_epoch;
                continue;
            }
            if (!abort.load()) SetError("avcodec_send_packet(video)", ret);
            abort.store(true);
            break;
        }

        while (!abort.load()) {
            ret = avcodec_receive_frame(video_dec, frame);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) break;
            if (ret < 0) {
                if (SwitchVideoToSoftware()) {
                    draining_after_fallback = true;
                    fallback_epoch = current_epoch;
                    av_frame_unref(frame);
                    break;
                }
                if (!abort.load()) SetError("avcodec_receive_frame(video)", ret);
                abort.store(true);
                break;
            }
            if (epoch.load() == current_epoch) {
                if (!DispatchVideo(frame)) {
                    if (SwitchVideoToSoftware()) {
                        draining_after_fallback = true;
                        fallback_epoch = current_epoch;
                        av_frame_unref(frame);
                        break;
                    }
                    abort.store(true);
                    break;
                }
            }
            av_frame_unref(frame);
        }
    }

    if (!abort.load() && video_dec != nullptr &&
        applied_epoch == epoch.load()) {
        if (avcodec_send_packet(video_dec, nullptr) >= 0) {
            while (!abort.load()) {
                int ret = avcodec_receive_frame(video_dec, frame);
                if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) break;
                DispatchVideo(frame);
                av_frame_unref(frame);
            }
        }
    }

    av_frame_free(&frame);
    ThreadExit();
}

void FFPlayer::Impl::DecodeAudio() {
    AVFrame* frame = av_frame_alloc();
    if (frame == nullptr) {
        SetErrorText("av_frame_alloc(audio) failed");
        abort.store(true);
        ThreadExit();
        return;
    }

    uint64_t applied_epoch = epoch.load();
    while (!abort.load()) {
        QueuedPacket item;
        if (!audio_queue.Pop(&item)) break;

        const uint64_t current_epoch = epoch.load();
        if (item.eof) {
            if (item.epoch == current_epoch && audio_dec != nullptr) {
                if (avcodec_send_packet(audio_dec, nullptr) >= 0) {
                    while (!abort.load()) {
                        int ret = avcodec_receive_frame(audio_dec, frame);
                        if (ret == AVERROR(EAGAIN) ||
                            ret == AVERROR_EOF) {
                            break;
                        }
                        if (ret < 0) break;
                        if (epoch.load() == current_epoch) {
                            DispatchAudio(frame, current_epoch);
                        }
                        av_frame_unref(frame);
                    }
                }
                // 音频流先于视频流结束时，先把音频尾音播完并停止，
                // 否则视频线程还在收尾，DirectSound 会循环最后一段，
                // 听起来像回音/沙哑。
                if (!abort.load() && audio_output != nullptr &&
                    !audio_output_failed.load()) {
                    std::lock_guard<std::mutex> lock(audio_write_mtx);
                    if (!loop.load()) {
                        audio_output->Drain(1000);
                        audio_output->Stop();
                    } else {
                        // 循环时音频可能先于视频结束；先播完尾音再暂停，
                        // 否则等待视频 EOF 期间二级缓冲区会循环最后一段。
                        audio_output->Drain(1000);
                        audio_output->Pause();
                    }
                }
                audio_queue.AckEof(current_epoch);
            }
            continue;
        }
        if (item.epoch != current_epoch) {
            av_packet_free(&item.packet);
            continue;
        }
        if (applied_epoch != current_epoch) {
            avcodec_flush_buffers(audio_dec);
            if (swr != nullptr) swr_free(&swr);
            audio_configured = false;
            next_audio_pts_ms = 0;
            applied_epoch = current_epoch;
        }

        int ret = avcodec_send_packet(audio_dec, item.packet);
        av_packet_free(&item.packet);
        if (ret < 0 && ret != AVERROR(EAGAIN) && ret != AVERROR_EOF) {
            if (!abort.load()) SetError("avcodec_send_packet(audio)", ret);
            abort.store(true);
            break;
        }

        while (!abort.load()) {
            ret = avcodec_receive_frame(audio_dec, frame);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) break;
            if (ret < 0) {
                if (!abort.load()) SetError("avcodec_receive_frame(audio)", ret);
                abort.store(true);
                break;
            }
            if (epoch.load() == current_epoch) {
                DispatchAudio(frame, current_epoch);
            }
            av_frame_unref(frame);
        }
    }

    if (!abort.load() && audio_dec != nullptr &&
        applied_epoch == epoch.load()) {
        if (avcodec_send_packet(audio_dec, nullptr) >= 0) {
            while (!abort.load()) {
                int ret = avcodec_receive_frame(audio_dec, frame);
                if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) break;
                if (ret < 0) break;
                DispatchAudio(frame, epoch.load());
                av_frame_unref(frame);
            }
        }
    }

    av_frame_free(&frame);
    ThreadExit();
}

bool FFPlayer::Impl::DoSeek(int64_t ms) {
    const int stream = video_stream >= 0 ? video_stream : audio_stream;
    if (fmt_ctx == nullptr || stream < 0) return false;

    const int64_t target = std::max<int64_t>(0, ms);
    ++epoch;
    video_queue.Clear();
    audio_queue.Clear();

    AVStream* av_stream = fmt_ctx->streams[stream];
    const int64_t timestamp =
        av_rescale_q(target, AVRational{1, 1000}, av_stream->time_base);
    int ret = av_seek_frame(fmt_ctx, stream, timestamp, AVSEEK_FLAG_BACKWARD);
    if (ret < 0) {
        SetError("av_seek_frame", ret);
        abort.store(true);
        return false;
    }
    clock.Seek(target);
    if (audio_output != nullptr && !audio_output_failed.load()) {
        // 先 Stop（会唤醒可能阻塞在 Write 中的音频线程），再拿
        // audio_write_mtx 做清空 / 恢复，避免 seek/loop 与等待中的
        // Write 互相等待；transition 期间丢弃旧/新音频帧。
        audio_transition.store(true);
        audio_output->Stop();
        {
            std::lock_guard<std::mutex> lock(audio_write_mtx);
            if (!paused.load()) {
                audio_output->Play();
            }
        }
        audio_transition.store(false);
    }
    return true;
}

void FFPlayer::Impl::DemuxLoop() {
    AVPacket* packet = av_packet_alloc();
    if (packet == nullptr) {
        SetErrorText("av_packet_alloc failed");
        abort.store(true);
        ThreadExit();
        return;
    }

    while (!abort.load()) {
        const int64_t requested = seek_request.exchange(-1);
        if (requested >= 0 && !DoSeek(requested)) break;
        const int ret = av_read_frame(fmt_ctx, packet);
        if (ret == AVERROR(EAGAIN)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        if (ret == AVERROR_EOF) {
            const uint64_t eof_epoch = epoch.load();
            if (video_dec != nullptr) {
                video_queue.PushEof(eof_epoch);
                if (!video_queue.WaitEof(eof_epoch)) break;
            }
            if (audio_dec != nullptr) {
                audio_queue.PushEof(eof_epoch);
                if (!audio_queue.WaitEof(eof_epoch)) break;
            }
            if (loop.load() && !abort.load()) {
                if (!DoSeek(0)) break;
                continue;
            }
            break;
        }
        if (ret < 0) {
            if (!abort.load()) SetError("av_read_frame", ret);
            abort.store(true);
            break;
        }

        const uint64_t current_epoch = epoch.load();
        if (packet->stream_index == video_stream && video_dec != nullptr) {
            if (!video_queue.Push(packet, current_epoch)) {
                av_packet_free(&packet);
                break;
            }
            packet = av_packet_alloc();
            if (packet == nullptr) {
                SetErrorText("av_packet_alloc failed");
                abort.store(true);
                break;
            }
        } else if (packet->stream_index == audio_stream &&
                   audio_dec != nullptr) {
            if (!audio_queue.Push(packet, current_epoch)) {
                av_packet_free(&packet);
                break;
            }
            packet = av_packet_alloc();
            if (packet == nullptr) {
                SetErrorText("av_packet_alloc failed");
                abort.store(true);
                break;
            }
        } else {
            av_packet_unref(packet);
        }
    }

    video_queue.Finish();
    audio_queue.Finish();
    av_packet_free(&packet);
    ThreadExit();
}

void FFPlayer::Impl::JoinThreads() {
    if (demux_thread.joinable()) {
        if (demux_thread.get_id() == std::this_thread::get_id()) {
            demux_thread.detach();
        } else {
            demux_thread.join();
        }
    }
    if (video_thread.joinable()) {
        if (video_thread.get_id() == std::this_thread::get_id()) {
            video_thread.detach();
        } else {
            video_thread.join();
        }
    }
    if (audio_thread.joinable()) {
        if (audio_thread.get_id() == std::this_thread::get_id()) {
            audio_thread.detach();
        } else {
            audio_thread.join();
        }
    }
}

void FFPlayer::Impl::ThreadExit() {
    if (active_threads.fetch_sub(1) == 1) {
        // 自然播放结束时先让 DirectSound 缓冲区里的尾音播完，再停止循环播放。
        if (audio_output != nullptr) {
            if (!abort.load() && !audio_output_failed.load()) {
                audio_output->Drain(1000);
            }
            audio_output->Stop();
        }
        running.store(false);
    }
}

bool FFPlayer::Impl::Start() {
    if (running.load()) return true;
    JoinThreads();
    if (fmt_ctx == nullptr || (video_stream < 0 && audio_stream < 0)) {
        return false;
    }

    video_queue.Reset();
    audio_queue.Reset();
    abort.store(false);
    paused.store(false);
    {
        std::lock_guard<std::mutex> lock(pause_mtx);
        pause_begin_ms = 0;
    }
    ++epoch;
    clock.Start(start_pts_ms);
    if (audio_output != nullptr && !audio_output_failed.load() &&
        !HasAudioCallback()) {
        audio_output->Play();
    }

    int count = 1;
    if (video_dec != nullptr) ++count;
    if (audio_dec != nullptr) ++count;
    active_threads.store(count);
    running.store(true);

    try {
        demux_thread = std::thread(&Impl::DemuxLoop, this);
        if (video_dec != nullptr) {
            video_thread = std::thread(&Impl::DecodeVideo, this);
        }
        if (audio_dec != nullptr) {
            audio_thread = std::thread(&Impl::DecodeAudio, this);
        }
    } catch (...) {
        abort.store(true);
        video_queue.Abort();
        audio_queue.Abort();
        JoinThreads();
        running.store(false);
        SetErrorText("failed to create decode threads");
        return false;
    }
    return true;
}

void FFPlayer::Impl::Stop() {
    abort.store(true);
    paused.store(false);
    video_queue.Abort();
    audio_queue.Abort();
    if (audio_output != nullptr) audio_output->Stop();
    JoinThreads();
    running.store(false);
    abort.store(false);
    video_queue.Clear();
    audio_queue.Clear();
    if (video_dec != nullptr) avcodec_flush_buffers(video_dec);
    if (audio_dec != nullptr) avcodec_flush_buffers(audio_dec);
    if (swr != nullptr) {
        swr_free(&swr);
        audio_configured = false;
    }
    next_audio_pts_ms = 0;
    {
        std::lock_guard<std::mutex> lock(pause_mtx);
        pause_begin_ms = 0;
    }
}

void FFPlayer::Impl::Seek(int64_t ms) {
    if (fmt_ctx == nullptr) return;
    seek_request.store(std::max<int64_t>(0, ms));
}

void FFPlayer::Impl::Pause() {
    if (!running.load()) return;
    bool expected = false;
    if (!paused.compare_exchange_strong(expected, true)) return;
    {
        std::lock_guard<std::mutex> lock(pause_mtx);
        pause_begin_ms = now_ms();
    }
    if (audio_output != nullptr && !audio_output_failed.load()) {
        audio_output->Pause();
    }
}

void FFPlayer::Impl::Resume() {
    if (!paused.exchange(false)) return;
    int64_t begin = 0;
    {
        std::lock_guard<std::mutex> lock(pause_mtx);
        begin = pause_begin_ms;
        pause_begin_ms = 0;
    }
    if (audio_output != nullptr && !audio_output_failed.load()) {
        audio_output->Play();
    }
    if (begin > 0) clock.PauseShift(now_ms() - begin);
}

// ---------------------------------------------------------------------------
// FFPlayer public facade
// ---------------------------------------------------------------------------

FFPlayer::ResizeGuard::ResizeGuard(FFPlayer* player) : player_(player) {
    if (player_ != nullptr && player_->backend_ != nullptr) {
        lock_ = std::unique_lock<std::shared_mutex>(
            player_->backend_->OutputMutex());
    }
}

FFPlayer::ResizeGuard::~ResizeGuard() = default;

FFPlayer::ResizeGuard::ResizeGuard(ResizeGuard&& other) noexcept
    : player_(other.player_), lock_(std::move(other.lock_)) {
    other.player_ = nullptr;
}

void FFPlayer::ResizeGuard::set_output(int w,
                                       int h,
                                       int stride,
                                       size_t size,
                                       void* buf) {
    if (player_ == nullptr || player_->backend_ == nullptr) return;
    player_->backend_->SetOutput(w, h, stride, size, buf);
}

FFPlayer::ResizeGuard FFPlayer::begin_resize() {
    return ResizeGuard(this);
}

bool FFPlayer::ffmpeg_available() { return CheckFfmpegLibraries(nullptr); }

FFPlayer::FFPlayer() : backend_(std::make_unique<Impl>()) {}

FFPlayer::~FFPlayer() { close(); }

bool FFPlayer::OpenWithBackend(Backend target, const char* url, Options opt) {
    if (target == Backend::Auto) target = Backend::FFmpeg;
    bool switched = false;
    if (active_backend_ != target) {
        backend_->Close();
        if (target == Backend::MediaFoundation) {
            backend_ = std::make_unique<MFPlayer>();
        } else {
            backend_ = std::make_unique<Impl>();
        }
        active_backend_ = target;
        switched = true;
    }
    if (switched) {
        FrameCallback frame_cb;
        AudioCallback audio_cb;
        {
            std::lock_guard<std::mutex> lock(cb_mtx_);
            frame_cb = frame_cb_;
            audio_cb = audio_cb_;
        }
        backend_->SetFrameCallback(std::move(frame_cb));
        backend_->SetAudioCallback(std::move(audio_cb));
    }
    if (backend_->Open(url, opt)) return true;
    backend_->Close();
    return false;
}

bool FFPlayer::open(const char* url, Options opt) {
    if (backend_ == nullptr) return false;
    if (opt.backend == Backend::Auto) {
        const Backend first = PreferMediaFoundation(url)
                                  ? Backend::MediaFoundation
                                  : Backend::FFmpeg;
        if (OpenWithBackend(first, url, opt)) return true;
        const Backend second = first == Backend::FFmpeg
                                   ? Backend::MediaFoundation
                                   : Backend::FFmpeg;
        return OpenWithBackend(second, url, opt);
    }
    return OpenWithBackend(opt.backend, url, opt);
}

void FFPlayer::close() {
    if (backend_ != nullptr) backend_->Close();
}

FFPlayer::Backend FFPlayer::active_backend() const { return active_backend_; }

bool FFPlayer::start() { return backend_ != nullptr && backend_->Start(); }

void FFPlayer::stop() {
    if (backend_ != nullptr) backend_->Stop();
}

bool FFPlayer::is_running() const {
    return backend_ != nullptr && backend_->IsRunning();
}

void FFPlayer::seek(int64_t ms) {
    if (backend_ != nullptr) backend_->Seek(ms);
}

void FFPlayer::set_frame_callback(FrameCallback cb) {
    {
        std::lock_guard<std::mutex> lock(cb_mtx_);
        frame_cb_ = cb;
    }
    if (backend_ != nullptr) backend_->SetFrameCallback(std::move(cb));
}

void FFPlayer::set_audio_callback(AudioCallback cb) {
    {
        std::lock_guard<std::mutex> lock(cb_mtx_);
        audio_cb_ = cb;
    }
    if (backend_ != nullptr) backend_->SetAudioCallback(std::move(cb));
}

int FFPlayer::width() const {
    return backend_ != nullptr ? backend_->Width() : 0;
}

int FFPlayer::height() const {
    return backend_ != nullptr ? backend_->Height() : 0;
}

double FFPlayer::duration_sec() const {
    return backend_ != nullptr ? backend_->DurationSec() : 0.0;
}

double FFPlayer::frame_rate() const {
    return backend_ != nullptr ? backend_->FrameRate() : 0.0;
}

const char* FFPlayer::last_error() const {
    return backend_ != nullptr ? backend_->LastError() : "";
}

bool FFPlayer::is_hardware() const {
    return backend_ != nullptr && backend_->IsHardware();
}

int FFPlayer::hw_pixel_format() const {
    return backend_ != nullptr ? backend_->HwPixelFormat() : -1;
}

void FFPlayer::pause() {
    if (backend_ != nullptr) backend_->Pause();
}

void FFPlayer::resume() {
    if (backend_ != nullptr) backend_->Resume();
}

bool FFPlayer::is_paused() const {
    return backend_ != nullptr && backend_->IsPaused();
}

void FFPlayer::set_loop(bool on) {
    if (backend_ != nullptr) backend_->SetLoop(on);
}

bool FFPlayer::is_loop() const {
    return backend_ != nullptr && backend_->IsLoop();
}

bool FFPlayer::has_audio() const {
    return backend_ != nullptr && backend_->HasAudio();
}

int FFPlayer::audio_sample_rate() const {
    return backend_ != nullptr ? backend_->AudioSampleRate() : 0;
}

int FFPlayer::audio_channels() const {
    return backend_ != nullptr ? backend_->AudioChannels() : 0;
}

bool FFPlayer::has_audio_output() const {
    return backend_ != nullptr && backend_->HasAudioOutput();
}

bool FFPlayer::is_audio_output_playing() const {
    return backend_ != nullptr && backend_->IsAudioOutputPlaying();
}

void FFPlayer::set_volume(float value) {
    if (backend_ != nullptr) backend_->SetVolume(value);
}

float FFPlayer::volume() const {
    return backend_ != nullptr ? backend_->Volume() : 1.0f;
}

void FFPlayer::set_muted(bool value) {
    if (backend_ != nullptr) backend_->SetMuted(value);
}

bool FFPlayer::is_muted() const {
    return backend_ != nullptr && backend_->IsMuted();
}
