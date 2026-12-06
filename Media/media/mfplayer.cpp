#define NOMINMAX

#include "Media/media/mfplayer.h"

#include "Media/media/directsound.h"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")

namespace {

int64_t NowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch())
        .count();
}

std::wstring Utf8ToWide(const char* text) {
    if (text == nullptr) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, &result[0], size);
    result.resize(size - 1);
    return result;
}

void ComputeLetterbox(int src_w,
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

}  // namespace

struct MFPlayer::Impl {
    Options opt;
    std::atomic<bool> running{false};
    std::atomic<bool> abort{false};
    std::atomic<bool> paused{false};
    std::atomic<bool> loop{false};
    std::atomic<uint64_t> seek_generation{0};
    std::atomic<int64_t> seek_target{0};

    std::thread read_thread;
    std::thread audio_thread;
    std::atomic<int> active_threads{0};
    FrameCallback frame_cb;
    AudioCallback audio_cb;
    mutable std::mutex cb_mtx;

    mutable std::mutex err_mtx;
    std::string last_err;

    IMFSourceReader* reader = nullptr;
    IMFSourceReader* audio_reader = nullptr;
    std::wstring source_url;
    int src_w = 0;
    int src_h = 0;
    int out_w = 0;
    int out_h = 0;
    int container_w = 0;
    int container_h = 0;
    int offset_x = 0;
    int offset_y = 0;
    int src_stride = 0;
    double frame_rate = 0.0;
    double duration_sec = 0.0;

    bool external_active = false;
    void* external_buf = nullptr;
    int external_stride = 0;
    size_t external_size = 0;
    std::vector<unsigned char> frame_buffer;

    std::atomic<bool> resize_pending{false};
    std::mutex pending_mtx;
    int pending_w = 0;
    int pending_h = 0;
    int pending_stride = 0;
    size_t pending_size = 0;
    void* pending_buf = nullptr;

    int audio_rate = 0;
    int audio_channels = 0;
    FFPlayer::AudioSampleFormat audio_source_format =
        FFPlayer::AudioSampleFormat::S16;
    std::vector<uint8_t> audio_planar;
    std::vector<int16_t> audio_scratch;
    std::unique_ptr<DirectSoundPlayer> audio_output;
    std::atomic<bool> audio_output_failed{false};
    std::mutex audio_write_mtx;

    bool com_initialized = false;
    bool mf_started = false;

    std::shared_mutex frame_write_mtx;
    std::atomic<float> volume{1.0f};
    std::atomic<bool> muted{false};

    std::mutex clock_mtx;
    std::condition_variable clock_cv;
    bool clock_started = false;
    int64_t base_pts_ms = 0;
    int64_t base_wall_ms = 0;

    void SetErrorText(const std::string& text) {
        std::lock_guard<std::mutex> lock(err_mtx);
        last_err = text;
    }
    void SetError(const char* what, HRESULT hr) {
        char buffer[96] = {};
        std::snprintf(buffer, sizeof(buffer), " (HRESULT 0x%08X)",
                      static_cast<unsigned>(hr));
        SetErrorText(std::string(what) + buffer);
    }
    void ClearError() {
        std::lock_guard<std::mutex> lock(err_mtx);
        last_err.clear();
    }
    const char* LastError() const {
        std::lock_guard<std::mutex> lock(err_mtx);
        thread_local std::string snapshot;
        snapshot = last_err;
        return snapshot.c_str();
    }

    int Bpp() const {
        if (opt.out_fmt == PixelFmt::YUV420P) return 0;
        return opt.out_fmt == PixelFmt::Native ? 4 : 3;
    }

    void ComputeLayout() {
        // Native 与 FFPlayer 一致：不缩放，按源尺寸输出。
        const bool native = opt.out_fmt == PixelFmt::Native;
        int box_w = native ? src_w
                           : (opt.out_width > 0 ? opt.out_width : src_w);
        int box_h = native ? src_h
                           : (opt.out_height > 0 ? opt.out_height : src_h);
        if (box_w <= 0) box_w = src_w;
        if (box_h <= 0) box_h = src_h;

        int inner_w = box_w;
        int inner_h = box_h;
        int ox = 0;
        int oy = 0;
        const bool rgb = opt.out_fmt == PixelFmt::BGR24 ||
                         opt.out_fmt == PixelFmt::RGB24;
        if (opt.letterbox && rgb) {
            ComputeLetterbox(src_w, src_h, box_w, box_h, &inner_w, &inner_h, &ox,
                             &oy);
            container_w = box_w;
            container_h = box_h;
        } else {
            container_w = inner_w;
            container_h = inner_h;
            ox = 0;
            oy = 0;
        }
        out_w = inner_w;
        out_h = inner_h;
        offset_x = ox;
        offset_y = oy;
    }

    bool SetOutputSize(int width, int height) {
        if (reader == nullptr) return false;
        IMFMediaType* type = nullptr;
        HRESULT hr = MFCreateMediaType(&type);
        if (FAILED(hr) || type == nullptr) return false;
        type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        type->SetGUID(
            MF_MT_SUBTYPE,
            opt.out_fmt == PixelFmt::YUV420P ? MFVideoFormat_I420
                                             : MFVideoFormat_RGB32);
        MFSetAttributeSize(type, MF_MT_FRAME_SIZE, width, height);
        type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        hr = reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,
                                         nullptr, type);
        type->Release();
        return SUCCEEDED(hr);
    }

    bool ConfigureOutput() {
        if (!SetOutputSize(out_w, out_h)) {
            // 视频处理器不支持缩放时，退回源尺寸（仍输出目标子类型）。
            if (!SetOutputSize(src_w, src_h)) {
                SetErrorText(
                    "Media Foundation cannot negotiate video output for this "
                    "source");
                return false;
            }
            out_w = src_w;
            out_h = src_h;
        }

        IMFMediaType* actual = nullptr;
        HRESULT hr = reader->GetCurrentMediaType(
            MF_SOURCE_READER_FIRST_VIDEO_STREAM, &actual);
        if (FAILED(hr) || actual == nullptr) {
            SetError("GetCurrentMediaType", hr);
            return false;
        }
        UINT32 width = 0;
        UINT32 height = 0;
        UINT32 stride = 0;
        MFGetAttributeSize(actual, MF_MT_FRAME_SIZE, &width, &height);
        if (FAILED(actual->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride)) ||
            stride == 0) {
            stride = opt.out_fmt == PixelFmt::YUV420P ? width : width * 4;
        }
        UINT32 rate_num = 0;
        UINT32 rate_den = 0;
        if (SUCCEEDED(MFGetAttributeRatio(actual, MF_MT_FRAME_RATE, &rate_num,
                                          &rate_den)) &&
            rate_den != 0) {
            frame_rate = static_cast<double>(rate_num) / rate_den;
        }
        actual->Release();

        out_w = static_cast<int>(width);
        out_h = static_cast<int>(height);
        src_stride = static_cast<int>(stride);

        if (opt.letterbox &&
            (opt.out_fmt == PixelFmt::BGR24 ||
             opt.out_fmt == PixelFmt::RGB24)) {
            // 容器尺寸已由 ComputeLayout 设置；实际内框可能被 MF 对齐，
            // 重新居中。
            offset_x = (container_w - out_w) / 2;
            offset_y = (container_h - out_h) / 2;
            if (offset_x < 0) offset_x = 0;
            if (offset_y < 0) offset_y = 0;
        } else {
            container_w = out_w;
            container_h = out_h;
        }

        const int bpp = Bpp();
        const int expected_stride = (container_w * 3 + 3) & ~3;
        external_active =
            bpp == 3 && opt.external_buf != nullptr &&
            opt.external_stride == expected_stride &&
            opt.external_size >= static_cast<size_t>(opt.external_stride) *
                                     container_h;
        external_buf = opt.external_buf;
        external_stride = opt.external_stride;
        external_size = opt.external_size;
        if (!external_active) {
            if (opt.out_fmt == PixelFmt::YUV420P) {
                const int y_stride = src_stride > 0 ? src_stride : out_w;
                const int uv_stride = (y_stride + 1) / 2;
                frame_buffer.assign(
                    static_cast<size_t>(y_stride) * out_h +
                        static_cast<size_t>(uv_stride) * (out_h / 2) * 2,
                    0);
            } else {
                const int stride_bytes = (container_w * bpp + 3) & ~3;
                frame_buffer.assign(
                    static_cast<size_t>(stride_bytes) * container_h, 0);
            }
        }

        PROPVARIANT duration;
        PropVariantInit(&duration);
        hr = reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,
                                              MF_PD_DURATION, &duration);
        if (SUCCEEDED(hr) && duration.vt == VT_UI8) {
            duration_sec =
                static_cast<double>(duration.uhVal.QuadPart) / 10000000.0;
        }
        PropVariantClear(&duration);
        return true;
    }

    void SetOutput(int w, int h, int stride, size_t size, void* buf) {
        // 由 ResizeGuard 持独占锁调用。
        const int bpp = Bpp();
        if (w == container_w && h == container_h) {
            if (bpp == 0) return;  // YUV 不使用外部缓冲
            // 同尺寸：只换外部缓冲，立即生效。
            external_buf = buf;
            external_stride = stride;
            external_size = size;
            const int expected_stride = (container_w * 3 + 3) & ~3;
            external_active =
                bpp == 3 && buf != nullptr && stride == expected_stride &&
                size >= static_cast<size_t>(stride) * container_h;
            if (!external_active) {
                frame_buffer.assign(
                    static_cast<size_t>(expected_stride) * container_h, 0);
            }
            return;
        }
        // 不同尺寸：记录请求，由视频线程在下次 ReadSample 前重新协商
        // MF 输出类型（不能与 ReadSample 并发调用）。
        {
            std::lock_guard<std::mutex> lock(pending_mtx);
            pending_w = w;
            pending_h = h;
            pending_stride = stride;
            pending_size = size;
            pending_buf = buf;
            resize_pending.store(true);
        }
    }

    void ApplyPendingResize() {
        if (!resize_pending.load()) return;
        int w = 0;
        int h = 0;
        int stride = 0;
        size_t size = 0;
        void* buf = nullptr;
        {
            std::lock_guard<std::mutex> lock(pending_mtx);
            if (!resize_pending.load()) return;
            w = pending_w;
            h = pending_h;
            stride = pending_stride;
            size = pending_size;
            buf = pending_buf;
            resize_pending.store(false);
        }
        if (w <= 0 || h <= 0 || reader == nullptr) return;

        const bool rgb = Bpp() == 3;
        int inner_w = w;
        int inner_h = h;
        int ox = 0;
        int oy = 0;
        if (opt.letterbox && rgb) {
            ComputeLetterbox(src_w, src_h, w, h, &inner_w, &inner_h, &ox, &oy);
        }
        if (!SetOutputSize(inner_w, inner_h)) {
            SetErrorText("MF backend runtime resize failed");
            return;
        }

        IMFMediaType* actual = nullptr;
        HRESULT hr = reader->GetCurrentMediaType(
            MF_SOURCE_READER_FIRST_VIDEO_STREAM, &actual);
        if (FAILED(hr) || actual == nullptr) {
            SetError("GetCurrentMediaType(resize)", hr);
            return;
        }
        UINT32 aw = 0;
        UINT32 ah = 0;
        UINT32 st = 0;
        MFGetAttributeSize(actual, MF_MT_FRAME_SIZE, &aw, &ah);
        if (FAILED(actual->GetUINT32(MF_MT_DEFAULT_STRIDE, &st)) || st == 0) {
            st = opt.out_fmt == PixelFmt::YUV420P ? aw : aw * 4;
        }
        actual->Release();

        opt.out_width = w;
        opt.out_height = h;
        out_w = static_cast<int>(aw);
        out_h = static_cast<int>(ah);
        src_stride = static_cast<int>(st);
        if (opt.letterbox && rgb) {
            container_w = w;
            container_h = h;
            offset_x = std::max(0, (container_w - out_w) / 2);
            offset_y = std::max(0, (container_h - out_h) / 2);
        } else {
            container_w = out_w;
            container_h = out_h;
            offset_x = 0;
            offset_y = 0;
        }

        external_buf = buf;
        external_stride = stride;
        external_size = size;
        const int expected_stride = (container_w * 3 + 3) & ~3;
        external_active =
            rgb && buf != nullptr && stride == expected_stride &&
            size >= static_cast<size_t>(stride) * container_h;
        if (!external_active) {
            if (opt.out_fmt == PixelFmt::YUV420P) {
                const int y_stride = src_stride > 0 ? src_stride : out_w;
                const int uv_stride = (y_stride + 1) / 2;
                frame_buffer.assign(
                    static_cast<size_t>(y_stride) * out_h +
                        static_cast<size_t>(uv_stride) * (out_h / 2) * 2,
                    0);
            } else {
                frame_buffer.assign(
                    static_cast<size_t>(expected_stride) * container_h, 0);
            }
        }
    }

    bool Open(const char* url, const FFPlayer::Options& options) {
        ClearError();
        if (url == nullptr || *url == '\0') {
            SetErrorText("url is empty");
            return false;
        }
        if (options.out_width < 0 || options.out_height < 0 ||
            options.external_stride < 0) {
            SetErrorText("output dimensions / stride must be >= 0");
            return false;
        }
        if (options.hw_mode == FFPlayer::HwFrameMode::ZeroCopy) {
            SetErrorText(
                "MF backend does not support ZeroCopy; use the FFmpeg backend");
            return false;
        }
        if (options.external_buf != nullptr &&
            (options.out_fmt == PixelFmt::BGR24 ||
             options.out_fmt == PixelFmt::RGB24) &&
            options.out_width > 0) {
            const int expected = (options.out_width * 3 + 3) & ~3;
            if (options.external_stride != expected) {
                SetErrorText(
                    "external_stride must be 4-byte aligned to DIB stride");
                return false;
            }
        }

        Close();
        opt = options;
        loop.store(opt.loop);
        volume.store(std::max(0.0f, std::min(8.0f, opt.audio_volume)));
        muted.store(false);

        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(hr)) {
            com_initialized = true;
        } else if (hr != RPC_E_CHANGED_MODE) {
            SetError("CoInitializeEx", hr);
            Close();
            return false;
        }

        hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
        if (FAILED(hr)) {
            SetError("MFStartup", hr);
            Close();
            return false;
        }
        mf_started = true;

        source_url = Utf8ToWide(url);
        if (source_url.empty()) {
            SetErrorText("url is not valid UTF-8");
            Close();
            return false;
        }

        IMFAttributes* attrs = nullptr;
        MFCreateAttributes(&attrs, 2);
        if (attrs != nullptr) {
            attrs->SetUINT32(
                MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE);
        }
        hr = MFCreateSourceReaderFromURL(source_url.c_str(), attrs, &reader);
        if (attrs != nullptr) attrs->Release();
        if (FAILED(hr) || reader == nullptr) {
            SetError("MFCreateSourceReaderFromURL", hr);
            Close();
            return false;
        }

        reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);
        reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);

        IMFMediaType* native = nullptr;
        hr = reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0,
                                        &native);
        UINT32 native_w = 0;
        UINT32 native_h = 0;
        if (SUCCEEDED(hr) && native != nullptr) {
            MFGetAttributeSize(native, MF_MT_FRAME_SIZE, &native_w, &native_h);
            native->Release();
        }
        if (native_w == 0 || native_h == 0) {
            SetErrorText("no video stream found");
            Close();
            return false;
        }
        src_w = static_cast<int>(native_w);
        src_h = static_cast<int>(native_h);

        ComputeLayout();
        if (!ConfigureOutput()) {
            Close();
            return false;
        }
        OpenAudio();
        return true;
    }

    bool HasAudioCallback() const {
        std::lock_guard<std::mutex> lock(cb_mtx);
        return static_cast<bool>(audio_cb);
    }

    bool OpenAudio() {
        if (!opt.enable_audio) return true;

        IMFAttributes* attrs = nullptr;
        MFCreateAttributes(&attrs, 2);
        HRESULT hr = MFCreateSourceReaderFromURL(source_url.c_str(), attrs,
                                                 &audio_reader);
        if (attrs != nullptr) attrs->Release();
        if (FAILED(hr) || audio_reader == nullptr) {
            audio_reader = nullptr;
            return true;  // 无音频，视频继续
        }

        audio_reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);
        audio_reader->SetStreamSelection(MF_SOURCE_READER_FIRST_AUDIO_STREAM,
                                         TRUE);

        IMFMediaType* native = nullptr;
        hr = audio_reader->GetNativeMediaType(
            MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, &native);
        if (FAILED(hr) || native == nullptr) {
            audio_reader->Release();
            audio_reader = nullptr;
            return true;
        }
        native->Release();

        const auto set_pcm = [this](bool with_format,
                                    bool float_format) -> HRESULT {
            IMFMediaType* type = nullptr;
            HRESULT result = MFCreateMediaType(&type);
            if (FAILED(result) || type == nullptr) return result;
            type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            type->SetGUID(MF_MT_SUBTYPE,
                          float_format ? MFAudioFormat_Float
                                       : MFAudioFormat_PCM);
            type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,
                            float_format ? 32 : 16);
            if (with_format) {
                if (opt.audio_sample_rate > 0) {
                    type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,
                                    opt.audio_sample_rate);
                }
                if (opt.audio_channels > 0) {
                    type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,
                                    opt.audio_channels);
                }
            }
            result = audio_reader->SetCurrentMediaType(
                MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, type);
            type->Release();
            return result;
        };

        bool want_float =
            opt.audio_format == FFPlayer::AudioSampleFormat::Float ||
            opt.audio_format == FFPlayer::AudioSampleFormat::FloatP;
        hr = set_pcm(true, want_float);
        if (FAILED(hr)) hr = set_pcm(false, want_float);
        if (FAILED(hr) && want_float) {
            want_float = false;
            hr = set_pcm(true, false);
            if (FAILED(hr)) hr = set_pcm(false, false);
        }
        if (FAILED(hr)) {
            audio_reader->Release();
            audio_reader = nullptr;
            return true;
        }

        IMFMediaType* actual = nullptr;
        hr = audio_reader->GetCurrentMediaType(
            MF_SOURCE_READER_FIRST_AUDIO_STREAM, &actual);
        if (FAILED(hr) || actual == nullptr) {
            audio_reader->Release();
            audio_reader = nullptr;
            return true;
        }
        UINT32 rate = 0;
        UINT32 channels = 0;
        UINT32 bits = 0;
        actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
        actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels);
        actual->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
        actual->Release();
        if (rate == 0 || channels == 0 || channels > 8 ||
            (bits != 16 && bits != 32)) {
            audio_reader->Release();
            audio_reader = nullptr;
            return true;
        }

        audio_rate = static_cast<int>(rate);
        audio_channels = static_cast<int>(channels);
        audio_source_format =
            bits == 32 ? FFPlayer::AudioSampleFormat::Float
                       : FFPlayer::AudioSampleFormat::S16;
        if (opt.enable_audio_output && !HasAudioCallback()) OpenAudioOutput();
        return true;
    }

    void OpenAudioOutput() {
        CloseAudioOutput();
        if (!opt.enable_audio_output || HasAudioCallback() || audio_rate <= 0) {
            return;
        }
        auto output = std::make_unique<DirectSoundPlayer>();
        if (!output->Open(audio_rate, audio_channels, 16)) return;
        audio_output = std::move(output);
        audio_output_failed.store(false);
    }

    void CloseAudioOutput() {
        if (audio_output != nullptr) {
            audio_output->Close();
            audio_output.reset();
        }
        audio_output_failed.store(false);
    }

    void CloseAudio() {
        CloseAudioOutput();
        if (audio_reader != nullptr) {
            audio_reader->Release();
            audio_reader = nullptr;
        }
        audio_rate = 0;
        audio_channels = 0;
    }

    bool SeekAudioTo(int64_t ms) {
        if (audio_reader == nullptr) return false;
        PROPVARIANT position;
        PropVariantInit(&position);
        position.vt = VT_I8;
        position.hVal.QuadPart = std::max<int64_t>(0, ms) * 10000;
        const HRESULT hr =
            audio_reader->SetCurrentPosition(GUID_NULL, position);
        PropVariantClear(&position);
        if (FAILED(hr)) {
            SetError("SetCurrentPosition(audio)", hr);
            return false;
        }
        if (audio_output != nullptr) {
            std::lock_guard<std::mutex> lock(audio_write_mtx);
            audio_output->Flush();
        }
        return true;
    }

    void ApplyGain(int16_t* data, int count, float gain) {
        if (data == nullptr || count <= 0 || gain == 1.0f) return;
        for (int i = 0; i < count; ++i) {
            long value = std::lrint(static_cast<double>(data[i]) * gain);
            value = std::max<long>(-32768, std::min<long>(32767, value));
            data[i] = static_cast<int16_t>(value);
        }
    }

    void ApplyGainFloat(float* data, int count, float gain) {
        if (data == nullptr || count <= 0 || gain == 1.0f) return;
        for (int i = 0; i < count; ++i) data[i] *= gain;
    }

    bool WriteAudioOutput(const FFPlayer::AudioFrame& frame) {
        if (audio_output == nullptr || !audio_output->IsOpen()) return false;
        if (frame.samples <= 0 || frame.channels <= 0) return true;

        const size_t total =
            static_cast<size_t>(frame.samples) * frame.channels;
        const int16_t* data = nullptr;
        size_t bytes = 0;

        if (frame.format == FFPlayer::AudioSampleFormat::S16 &&
            frame.data[0] != nullptr) {
            data = reinterpret_cast<const int16_t*>(frame.data[0]);
            bytes = total * sizeof(int16_t);
        } else {
            audio_scratch.resize(total);
            switch (frame.format) {
                case FFPlayer::AudioSampleFormat::S16:
                    data = reinterpret_cast<const int16_t*>(frame.data[0]);
                    bytes = total * sizeof(int16_t);
                    break;
                case FFPlayer::AudioSampleFormat::S16P:
                    for (int channel = 0; channel < frame.channels;
                         ++channel) {
                        const auto* plane =
                            reinterpret_cast<const int16_t*>(
                                frame.data[channel]);
                        if (plane == nullptr) return false;
                        for (int sample = 0; sample < frame.samples;
                             ++sample) {
                            audio_scratch[static_cast<size_t>(sample) *
                                              frame.channels +
                                          channel] = plane[sample];
                        }
                    }
                    data = audio_scratch.data();
                    bytes = total * sizeof(int16_t);
                    break;
                case FFPlayer::AudioSampleFormat::Float: {
                    const auto* samples =
                        reinterpret_cast<const float*>(frame.data[0]);
                    if (samples == nullptr) return false;
                    for (size_t index = 0; index < total; ++index) {
                        const double value = std::max(
                            -1.0, std::min(1.0,
                                           static_cast<double>(samples[index])));
                        audio_scratch[index] = static_cast<int16_t>(
                            std::lrint(value * 32767.0));
                    }
                    data = audio_scratch.data();
                    bytes = total * sizeof(int16_t);
                    break;
                }
                case FFPlayer::AudioSampleFormat::FloatP:
                    for (int channel = 0; channel < frame.channels;
                         ++channel) {
                        const auto* plane =
                            reinterpret_cast<const float*>(
                                frame.data[channel]);
                        if (plane == nullptr) return false;
                        for (int sample = 0; sample < frame.samples;
                             ++sample) {
                            const double value = std::max(
                                -1.0,
                                std::min(1.0,
                                         static_cast<double>(plane[sample])));
                            audio_scratch[static_cast<size_t>(sample) *
                                              frame.channels +
                                          channel] = static_cast<int16_t>(
                                std::lrint(value * 32767.0));
                        }
                    }
                    data = audio_scratch.data();
                    bytes = total * sizeof(int16_t);
                    break;
            }
        }

        if (data == nullptr || bytes == 0) return true;
        std::lock_guard<std::mutex> lock(audio_write_mtx);
        if (audio_output->Write(data, bytes)) return true;
        audio_output_failed.store(true);
        audio_output->Stop();
        return false;
    }

    void DispatchAudio(IMFSample* sample, LONGLONG timestamp) {
        if (sample == nullptr || audio_channels <= 0) return;
        IMFMediaBuffer* buffer = nullptr;
        HRESULT hr = sample->ConvertToContiguousBuffer(&buffer);
        if (FAILED(hr) || buffer == nullptr) {
            SetError("ConvertToContiguousBuffer(audio)", hr);
            return;
        }
        BYTE* data = nullptr;
        DWORD length = 0;
        hr = buffer->Lock(&data, nullptr, &length);
        if (FAILED(hr) || data == nullptr || length < 2) {
            SetError("IMFMediaBuffer::Lock(audio)", hr);
            buffer->Release();
            return;
        }

        const bool source_float =
            audio_source_format == FFPlayer::AudioSampleFormat::Float;
        const int bytes_per_sample = source_float ? 4 : 2;
        const int samples =
            static_cast<int>(length / (audio_channels * bytes_per_sample));
        if (samples > 0) {
            const float gain =
                muted.load()
                    ? 0.0f
                    : std::max(0.0f, std::min(8.0f, volume.load()));
            if (source_float) {
                ApplyGainFloat(reinterpret_cast<float*>(data),
                               samples * audio_channels, gain);
            } else {
                ApplyGain(reinterpret_cast<int16_t*>(data),
                          samples * audio_channels, gain);
            }

            FFPlayer::AudioFrame frame;
            frame.samples = samples;
            frame.sample_rate = audio_rate;
            frame.channels = audio_channels;
            frame.pts_ms = static_cast<int64_t>(timestamp / 10000);

            const bool want_s16p =
                opt.audio_format == FFPlayer::AudioSampleFormat::S16P &&
                !source_float;
            const bool want_floatp =
                opt.audio_format == FFPlayer::AudioSampleFormat::FloatP &&
                source_float;
            if (want_s16p || want_floatp) {
                const int plane_bytes = samples * bytes_per_sample;
                audio_planar.resize(
                    static_cast<size_t>(plane_bytes) * audio_channels);
                for (int channel = 0; channel < audio_channels; ++channel) {
                    uint8_t* plane =
                        audio_planar.data() +
                        static_cast<size_t>(channel) * plane_bytes;
                    for (int index = 0; index < samples; ++index) {
                        std::memcpy(
                            plane + static_cast<size_t>(index) *
                                        bytes_per_sample,
                            data + (static_cast<size_t>(index) *
                                        audio_channels +
                                    channel) *
                                       bytes_per_sample,
                            bytes_per_sample);
                    }
                    frame.data[channel] = plane;
                    frame.linesize[channel] = plane_bytes;
                }
                frame.format = want_s16p
                                   ? FFPlayer::AudioSampleFormat::S16P
                                   : FFPlayer::AudioSampleFormat::FloatP;
            } else {
                frame.data[0] = data;
                frame.linesize[0] = static_cast<int>(length);
                frame.format = source_float
                                   ? FFPlayer::AudioSampleFormat::Float
                                   : FFPlayer::AudioSampleFormat::S16;
            }

            if (WaitForPts(frame.pts_ms)) {
                AudioCallback callback;
                {
                    std::lock_guard<std::mutex> lock(cb_mtx);
                    callback = audio_cb;
                }
                if (callback) {
                    try {
                        callback(frame, frame.pts_ms);
                    } catch (...) {
                    }
                } else {
                    WriteAudioOutput(frame);
                }
            }
        }

        buffer->Unlock();
        buffer->Release();
    }

    void AudioLoop() {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool thread_com = SUCCEEDED(hr);
        uint64_t applied_generation = seek_generation.load();
        while (!abort.load() && audio_reader != nullptr) {
            const uint64_t generation = seek_generation.load();
            if (generation != applied_generation) {
                applied_generation = generation;
                if (!SeekAudioTo(seek_target.load())) {
                    abort.store(true);
                    break;
                }
            }
            if (paused.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                continue;
            }

            DWORD flags = 0;
            LONGLONG timestamp = 0;
            IMFSample* sample = nullptr;
            hr = audio_reader->ReadSample(
                MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags,
                &timestamp, &sample);
            if (FAILED(hr)) {
                if (!abort.load()) SetError("ReadSample(audio)", hr);
                abort.store(true);
                break;
            }

            if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
                if (sample != nullptr) {
                    sample->Release();
                    sample = nullptr;
                }
                if (loop.load() && !abort.load()) {
                    if (!SeekAudioTo(0)) {
                        abort.store(true);
                        break;
                    }
                    continue;
                }
                break;
            }

            if (sample != nullptr) {
                DispatchAudio(sample, timestamp);
                sample->Release();
            }
        }

        if (audio_output != nullptr && !audio_output_failed.load()) {
            std::lock_guard<std::mutex> lock(audio_write_mtx);
            if (!loop.load()) {
                audio_output->Drain(1000);
                audio_output->Stop();
            } else {
                audio_output->Drain(1000);
                audio_output->Pause();
            }
        }
        ThreadExit();
        if (thread_com) CoUninitialize();
    }

    void ThreadExit() {
        if (active_threads.fetch_sub(1) == 1) running.store(false);
    }

    void JoinThread() {
        if (read_thread.joinable()) {
            if (read_thread.get_id() == std::this_thread::get_id()) {
                read_thread.detach();
            } else {
                read_thread.join();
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

    void Close() {
        Stop();
        CloseAudio();
        if (reader != nullptr) {
            reader->Release();
            reader = nullptr;
        }
        if (mf_started) {
            MFShutdown();
            mf_started = false;
        }
        if (com_initialized) {
            CoUninitialize();
            com_initialized = false;
        }
        src_w = src_h = 0;
        out_w = out_h = 0;
        container_w = container_h = 0;
        offset_x = offset_y = 0;
        src_stride = 0;
        frame_rate = 0.0;
        duration_sec = 0.0;
        external_active = false;
        external_buf = nullptr;
        external_stride = 0;
        external_size = 0;
        frame_buffer.clear();
        clock_started = false;
        base_pts_ms = 0;
        base_wall_ms = 0;
        source_url.clear();
        seek_generation.store(0);
        seek_target.store(0);
        resize_pending.store(false);
        pending_w = pending_h = pending_stride = 0;
        pending_size = 0;
        pending_buf = nullptr;
    }

    void ResetClock() {
        std::lock_guard<std::mutex> lock(clock_mtx);
        clock_started = false;
        base_pts_ms = 0;
        base_wall_ms = 0;
        clock_cv.notify_all();
    }

    bool SeekTo(int64_t ms) {
        if (reader == nullptr) return false;
        PROPVARIANT position;
        PropVariantInit(&position);
        position.vt = VT_I8;
        position.hVal.QuadPart = std::max<int64_t>(0, ms) * 10000;
        const HRESULT hr = reader->SetCurrentPosition(GUID_NULL, position);
        PropVariantClear(&position);
        if (FAILED(hr)) {
            SetError("SetCurrentPosition", hr);
            return false;
        }
        ResetClock();
        return true;
    }

    bool WaitForPts(int64_t pts_ms) {
        if (!opt.sync_to_pts) return true;
        std::unique_lock<std::mutex> lock(clock_mtx);
        if (!clock_started) {
            clock_started = true;
            base_pts_ms = pts_ms;
            base_wall_ms = NowMs();
        }
        while (!abort.load()) {
            if (paused.load()) {
                clock_cv.wait_for(lock, std::chrono::milliseconds(5));
                continue;
            }
            const int64_t target = base_wall_ms + (pts_ms - base_pts_ms);
            const int64_t now = NowMs();
            if (now >= target) return true;
            const int64_t step = std::min<int64_t>(target - now, 5);
            clock_cv.wait_for(lock, std::chrono::milliseconds(step));
        }
        return false;
    }

    void DispatchYuv(BYTE* data, DWORD length, LONGLONG timestamp) {
        if (data == nullptr || out_w <= 0 || out_h <= 0) return;
        const int y_stride = src_stride > 0 ? src_stride : out_w;
        const int uv_stride = (y_stride + 1) / 2;
        const size_t y_size = static_cast<size_t>(y_stride) * out_h;
        const size_t uv_size = static_cast<size_t>(uv_stride) * (out_h / 2);
        if (length < y_size + uv_size * 2) return;

        frame_buffer.resize(y_size + uv_size * 2);
        std::memcpy(frame_buffer.data(), data, y_size);
        std::memcpy(frame_buffer.data() + y_size, data + y_size, uv_size);
        std::memcpy(frame_buffer.data() + y_size + uv_size,
                    data + y_size + uv_size, uv_size);

        VideoFrame output;
        output.data[0] = frame_buffer.data();
        output.data[1] = frame_buffer.data() + y_size;
        output.data[2] = frame_buffer.data() + y_size + uv_size;
        output.linesize[0] = y_stride;
        output.linesize[1] = uv_stride;
        output.linesize[2] = uv_stride;
        output.width = out_w;
        output.height = out_h;
        output.format = PixelFmt::YUV420P;
        output.native_format = static_cast<int>(MFVideoFormat_I420.Data1);
        output.hardware = false;
        output.hardware_frame = nullptr;
        output.pts_ms = static_cast<int64_t>(timestamp / 10000);

        if (!WaitForPts(output.pts_ms)) return;
        FrameCallback callback;
        {
            std::lock_guard<std::mutex> lock(cb_mtx);
            callback = frame_cb;
        }
        if (callback) {
            try {
                callback(output, output.pts_ms);
            } catch (...) {
            }
        }
    }

    void DispatchSample(IMFSample* sample, LONGLONG timestamp) {
        if (sample == nullptr) return;
        IMFMediaBuffer* buffer = nullptr;
        HRESULT hr = sample->ConvertToContiguousBuffer(&buffer);
        if (FAILED(hr) || buffer == nullptr) {
            SetError("ConvertToContiguousBuffer", hr);
            return;
        }

        BYTE* data = nullptr;
        DWORD length = 0;
        hr = buffer->Lock(&data, nullptr, &length);
        if (FAILED(hr) || data == nullptr) {
            SetError("IMFMediaBuffer::Lock", hr);
            buffer->Release();
            return;
        }

        if (opt.out_fmt == PixelFmt::YUV420P) {
            DispatchYuv(data, length, timestamp);
            buffer->Unlock();
            buffer->Release();
            return;
        }

        std::shared_lock<std::shared_mutex> write_lock(frame_write_mtx);
        const int bpp = Bpp();
        const int container_stride =
            external_active ? external_stride : ((container_w * bpp + 3) & ~3);
        unsigned char* base = external_active
                                  ? static_cast<unsigned char*>(external_buf)
                                  : frame_buffer.data();
        if (base == nullptr ||
            length < static_cast<DWORD>(out_w * out_h * 4)) {
            SetErrorText("invalid MF sample buffer size");
            buffer->Unlock();
            buffer->Release();
            return;
        }

        std::memset(base, 0,
                    static_cast<size_t>(container_stride) * container_h);
        const int source_stride = src_stride >= 0 ? src_stride : -src_stride;
        for (int y = 0; y < out_h; ++y) {
            const int source_row = src_stride >= 0 ? y : (out_h - 1 - y);
            const unsigned char* source = data +
                static_cast<size_t>(source_row) * source_stride;
            unsigned char* target =
                base + static_cast<size_t>(offset_y + y) * container_stride +
                static_cast<size_t>(offset_x) * bpp;
            if (bpp == 3) {
                if (opt.out_fmt == PixelFmt::BGR24) {
                    for (int x = 0; x < out_w; ++x) {
                        target[x * 3 + 0] = source[x * 4 + 0];
                        target[x * 3 + 1] = source[x * 4 + 1];
                        target[x * 3 + 2] = source[x * 4 + 2];
                    }
                } else {
                    for (int x = 0; x < out_w; ++x) {
                        target[x * 3 + 0] = source[x * 4 + 2];
                        target[x * 3 + 1] = source[x * 4 + 1];
                        target[x * 3 + 2] = source[x * 4 + 0];
                    }
                }
            } else {
                std::memcpy(target, source,
                            static_cast<size_t>(out_w) * 4);
            }
        }
        buffer->Unlock();
        buffer->Release();
        write_lock.unlock();

        const int64_t pts_ms = static_cast<int64_t>(timestamp / 10000);
        if (!WaitForPts(pts_ms)) return;

        VideoFrame output;
        output.data[0] = base;
        output.linesize[0] = container_stride;
        output.width = container_w;
        output.height = container_h;
        output.format = opt.out_fmt;
        output.native_format =
            opt.out_fmt == PixelFmt::Native
                ? static_cast<int>(MFVideoFormat_RGB32.Data1)
                : -1;
        output.hardware = false;
        output.hardware_frame = nullptr;
        output.pts_ms = pts_ms;

        FrameCallback callback;
        {
            std::lock_guard<std::mutex> lock(cb_mtx);
            callback = frame_cb;
        }
        if (callback) {
            try {
                callback(output, pts_ms);
            } catch (...) {
            }
        }
    }

    void ReadLoop() {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool thread_com = SUCCEEDED(hr);
        uint64_t applied_generation = seek_generation.load();
        while (!abort.load() && reader != nullptr) {
            ApplyPendingResize();
            const uint64_t generation = seek_generation.load();
            if (generation != applied_generation) {
                applied_generation = generation;
                if (!SeekTo(seek_target.load())) {
                    abort.store(true);
                    break;
                }
            }
            if (paused.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                continue;
            }

            DWORD flags = 0;
            LONGLONG timestamp = 0;
            IMFSample* sample = nullptr;
            hr = reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0,
                                    nullptr, &flags, &timestamp, &sample);
            if (FAILED(hr)) {
                if (!abort.load()) SetError("ReadSample", hr);
                abort.store(true);
                break;
            }

            if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
                if (sample != nullptr) {
                    sample->Release();
                    sample = nullptr;
                }
                if (loop.load() && !abort.load()) {
                    if (!SeekTo(0)) {
                        abort.store(true);
                        break;
                    }
                    continue;
                }
                break;
            }

            if (sample != nullptr) {
                DispatchSample(sample, timestamp);
                sample->Release();
            }
        }
        ThreadExit();
        if (thread_com) CoUninitialize();
    }

    bool Start() {
        if (reader == nullptr) return false;
        if (running.load()) return true;
        JoinThread();
        abort.store(false);
        paused.store(false);
        running.store(true);
        active_threads.store(audio_reader != nullptr ? 2 : 1);
        try {
            read_thread = std::thread(&Impl::ReadLoop, this);
            if (audio_reader != nullptr) {
                audio_thread = std::thread(&Impl::AudioLoop, this);
            }
        } catch (...) {
            abort.store(true);
            JoinThread();
            running.store(false);
            SetErrorText("failed to create MF read threads");
            return false;
        }
        if (audio_output != nullptr && !audio_output_failed.load()) {
            audio_output->Play();
        }
        return true;
    }

    void Stop() {
        abort.store(true);
        paused.store(false);
        clock_cv.notify_all();
        if (audio_output != nullptr) audio_output->Stop();
        JoinThread();
        running.store(false);
        abort.store(false);
    }
};

MFPlayer::MFPlayer() : impl_(std::make_unique<Impl>()) {}

MFPlayer::~MFPlayer() { Close(); }

bool MFPlayer::Open(const char* url, const FFPlayer::Options& opt) {
    return impl_ != nullptr && impl_->Open(url, opt);
}

void MFPlayer::Close() {
    if (impl_ != nullptr) impl_->Close();
}

bool MFPlayer::Start() { return impl_ != nullptr && impl_->Start(); }

void MFPlayer::Stop() {
    if (impl_ != nullptr) impl_->Stop();
}

bool MFPlayer::IsRunning() const {
    return impl_ != nullptr && impl_->running.load();
}

void MFPlayer::Seek(int64_t ms) {
    if (impl_ != nullptr) {
        impl_->seek_target.store(std::max<int64_t>(0, ms));
        impl_->seek_generation.fetch_add(1);
    }
}

void MFPlayer::SetFrameCallback(FFPlayer::FrameCallback cb) {
    if (impl_ == nullptr) return;
    std::lock_guard<std::mutex> lock(impl_->cb_mtx);
    impl_->frame_cb = std::move(cb);
}

void MFPlayer::SetAudioCallback(FFPlayer::AudioCallback cb) {
    if (impl_ == nullptr) return;
    std::lock_guard<std::mutex> lock(impl_->cb_mtx);
    impl_->audio_cb = std::move(cb);
}

int MFPlayer::Width() const { return impl_ != nullptr ? impl_->src_w : 0; }

int MFPlayer::Height() const { return impl_ != nullptr ? impl_->src_h : 0; }

double MFPlayer::DurationSec() const {
    return impl_ != nullptr ? impl_->duration_sec : 0.0;
}

double MFPlayer::FrameRate() const {
    return impl_ != nullptr ? impl_->frame_rate : 0.0;
}

const char* MFPlayer::LastError() const {
    return impl_ != nullptr ? impl_->LastError() : "";
}

bool MFPlayer::IsHardware() const { return false; }

int MFPlayer::HwPixelFormat() const { return -1; }

void MFPlayer::Pause() {
    if (impl_ != nullptr) {
        impl_->paused.store(true);
        impl_->clock_cv.notify_all();
        if (impl_->audio_output != nullptr) impl_->audio_output->Pause();
    }
}

void MFPlayer::Resume() {
    if (impl_ != nullptr) {
        impl_->paused.store(false);
        impl_->clock_cv.notify_all();
        if (impl_->audio_output != nullptr) impl_->audio_output->Play();
    }
}

bool MFPlayer::IsPaused() const {
    return impl_ != nullptr && impl_->paused.load();
}

void MFPlayer::SetLoop(bool on) {
    if (impl_ != nullptr) impl_->loop.store(on);
}

bool MFPlayer::IsLoop() const {
    return impl_ != nullptr && impl_->loop.load();
}

bool MFPlayer::HasAudio() const {
    return impl_ != nullptr && impl_->audio_reader != nullptr;
}

int MFPlayer::AudioSampleRate() const {
    return impl_ != nullptr ? impl_->audio_rate : 0;
}

int MFPlayer::AudioChannels() const {
    return impl_ != nullptr ? impl_->audio_channels : 0;
}

bool MFPlayer::HasAudioOutput() const {
    return impl_ != nullptr && impl_->audio_output != nullptr &&
           !impl_->audio_output_failed.load() && impl_->audio_output->IsOpen();
}

bool MFPlayer::IsAudioOutputPlaying() const {
    return impl_ != nullptr && impl_->audio_output != nullptr &&
           !impl_->audio_output_failed.load() &&
           impl_->audio_output->IsPlaying();
}

void MFPlayer::SetVolume(float value) {
    if (impl_ == nullptr || !std::isfinite(value)) return;
    impl_->volume.store(std::max(0.0f, std::min(8.0f, value)));
}

float MFPlayer::Volume() const {
    return impl_ != nullptr ? impl_->volume.load() : 1.0f;
}

void MFPlayer::SetMuted(bool value) {
    if (impl_ != nullptr) impl_->muted.store(value);
}

bool MFPlayer::IsMuted() const {
    return impl_ != nullptr && impl_->muted.load();
}

std::shared_mutex& MFPlayer::OutputMutex() { return impl_->frame_write_mtx; }

void MFPlayer::SetOutput(int w, int h, int stride, size_t size, void* buf) {
    if (impl_ != nullptr) impl_->SetOutput(w, h, stride, size, buf);
}
