# Media 模块技术文档

> 基线：`F:\proj\JiyuKiller2\Media` 当前源码（MSBuild / VS2022 / v143，FFmpeg 7.1.1）。`Media` 是机房工具箱 2.0 的媒体基座：FFmpeg 解码封装 `FFPlayer` + 基于 Media Foundation 的第二后端 `MFPlayer` + 16-bit PCM 的 DirectSound 输出 `DirectSoundPlayer`。结论以代码为准；与 `Media/README.md` 的差异在 §9.3 单列。

## 1. 定位与职责

- 把「打开媒体 → 解封装 → 解码 → 转格式/重采样 → 按 PTS 节流 → 回调或直接出声」封进 `Media.lib`：`media.h` / `directsound.h` 不含任何 FFmpeg 头文件，也不出现 `AVFrame`、`AVCodecContext`、`AVRational`、`AVPixelFormat`、`IDirectSound8` 等类型，状态全在 `FFPlayer::Impl`、`DirectSoundPlayer::Impl`（pimpl + `std::unique_ptr`）。
- 不做编码/封装/滤镜/字幕/网络定制，只取最佳的一条视频流与一条音频流；使用方链接 `Media.lib` + FFmpeg 导入库 + `dsound.lib`，运行目录放对应 DLL。
- 另提供基于 Media Foundation Source Reader 的第二后端 `MFPlayer`（`mfplayer.h` / `mfplayer.cpp`），与 `FFPlayer` 并列、互不依赖，输出契约同样是像素指针。第一版只做视频，不含音频、`YUV420P`、`ZeroCopy`、`begin_resize`；格式覆盖受系统 MF 限制（不含 MKV/FLV/TS 等）。

## 2. 在系统中的位置

```
Main.exe ──链接 Core.lib + Media.lib + FFmpeg 导入库 + dsound.lib
   │       DelayLoad：avcodec-61、avformat-61、avutil-59、swscale-8、swresample-5
   ▼
Core.lib ── Core\main\main.h:20 包含 "Media/media/media.h"
   ├─ Core\main\vars.cpp              全局 FFPlayer player; FFPlayer::Options opt;
   └─ Core\main\modifyvideostream.cpp BGR24 + letterbox + 共享内存外部缓冲；回调只 PostMessageW
   ▼
Media.lib ── media.cpp（libavformat/libavcodec/libswscale/libswresample）、directsound.cpp（dsound.dll / ole32.dll）
```

真实调用形态见 `Core\main\modifyvideostream.cpp:266-285`：先 `stop()`，复用同一 `FFPlayer` 设 `out_fmt=BGR24`、输出宽高、`letterbox=true`、`enable_audio=false`、外部缓冲三参数、`loop=true`，再 `open()` + `start()`。

## 3. 构建属性（`Media/Media.vcxproj`）

| 项 | 值 |
| --- | --- |
| 工程 / GUID | `Media\Media.vcxproj`，`{16520326-B1FD-4461-9F26-662308957F93}` |
| 配置 / 类型 | `Debug\|Win32`、`Release\|Win32`、`Debug\|x64`、`Release\|x64`；`StaticLibrary` |
| 工具集 / 语言 | `v143`，`VCProjectVersion=17.0`，`WindowsTargetPlatformVersion=10.0`；`stdcpp17`（`/std:c++17`）+ `/utf-8`；字符集 `Unicode` |
| 运行库（静态 CRT） | Debug `MultiThreadedDebug`（`/MTd`）；Release `MultiThreaded`（`/MT`） |
| 宏 | Win32 Debug `WIN32;_DEBUG;_LIB`；x64 Debug `_DEBUG;_LIB`；Win32 Release `WIN32;NDEBUG;_LIB`；x64 Release `NDEBUG;_LIB` |
| Include / 输出 | `.\\`（`Media\`）、`..\\`（解决方案根）、`.\\3rdparty\\ffmpeg`；输出 `$(SolutionDir)Lib\$(Platform)[_d]\Media.lib`，中间 `Temp\Media\$(Platform)\$(Configuration)\` |
| 警告 / 检查 / 优化 | `Level3`、`SDLCheck`、`ConformanceMode`、`FunctionLevelLinking`；Release 另加 `IntrinsicFunctions`、`EnableFiberSafeOptimizations`、`WholeProgramOptimization`（静态库不执行 LTCG 链接） |
| 编译单元 / 链接 | `media\media.cpp`、`media\directsound.cpp`；无 `AdditionalDependencies`，`dsound.lib`/`ole32.lib` 由 `directsound.cpp:23-24` 的 `#pragma comment` 记录 |

## 4. 目录结构

```
Media/
├─ Media.vcxproj / .filters / .vcxproj.user  静态库工程（filters：media、3rdparty）；README.md 模块自述
├─ media/  media.h（FFPlayer 接口）、media.cpp（Impl：解封装/软硬解码/SwsScale/SwrResample/
│          PTS 时钟/队列/epoch）、mfplayer.h/mfplayer.cpp（MFPlayer：Media Foundation
│          Source Reader，视频核心）、directsound.h、directsound.cpp（二级缓冲区、Drain/Flush、音量）
├─ 3rdparty/ffmpeg/   FFmpeg 7.1.1 头文件（avcodec 61 / avformat 61 / avutil 59 / swscale 8 / swresample 5，另含 AMF、ffnvcodec、mfx、webp、zlib）
└─ Temp/video_verify/ 验证程序与素材，不参与工程编译
```

## 5. 公共接口

### 5.1 枚举与帧结构（`media.h`）

```cpp
enum class PixelFmt { Native, RGB24, BGR24, YUV420P };                          // Native 不转换
enum class HwFrameMode { DownloadToSystem, ZeroCopy, FallbackToSw };
enum class HwDeviceType { Auto, Cuda, Qsv, Vaapi, Vdpau, VideoToolbox, MediaCodec, D3D11Va, Dxva2 };
enum class AudioSampleFormat { S16, S16P, Float, FloatP };
struct VideoFrame {                     // data/linesize 仅在回调内有效
    const uint8_t* data[4] = {};  int linesize[4] = {};
    int width = 0, height = 0;  PixelFmt format = PixelFmt::Native;  int native_format = 0;
    bool hardware = false;  const void* hardware_frame = nullptr;   // ZeroCopy 时指向内部硬件帧
    int64_t pts_ms = 0;
};
struct AudioFrame {                     // PCM 仅在回调内有效
    const uint8_t* data[8] = {};  int linesize[8] = {};  int samples = 0;   // 每声道采样数
    int sample_rate = 0, channels = 0;  AudioSampleFormat format = AudioSampleFormat::S16;  int64_t pts_ms = 0;
};
using FrameCallback = std::function<void(const VideoFrame& frame, int64_t pts_ms)>;
using AudioCallback = std::function<void(const AudioFrame& frame, int64_t pts_ms)>;
```

### 5.2 `FFPlayer::Options`（默认值即代码默认）

| 字段 | 默认 | 语义与校验（`open()` 内联执行） |
| --- | --- | --- |
| `backend` | `FFmpeg` | `FFmpeg`（默认）、`MediaFoundation`（MF Source Reader）或 `Auto`（按扩展名选首选：MP4/MOV/AVI/ASF/3GP 等优先 MF，其余优先 FFmpeg；open 失败自动换另一个）；公开方法不变 |
| `out_fmt` / `out_width` / `out_height` | `Native` / 0 / 0 | `Native` 不转换、不缩放、不用外部缓冲；宽高 `0` 跟随源，负数（含 stride/size）被拒绝 |
| `sync_to_pts` / `loop` | `true` / `false` | PTS 墙钟节流（`false` 尽快解码投递）；EOF 后 `DoSeek(0)` |
| `external_buf` / `external_stride` / `external_size` | `nullptr` / 0 / 0 | RGB24/BGR24 时 stride 必须等于 `(out_width*3+3)&~3`；运行期需 `size >= stride*高`，否则回退内部帧 |
| `letterbox` | `false` | 仅 RGB24/BGR24：等比缩放居中 + 清零边框 |
| `enable_hw` / `hw_mode` | `true` / `DownloadToSystem` | 默认尝试硬解；`open()` 用真实解码探测，设备创建 / 解码 / 下载到系统内存任一失败即回退软解；`ZeroCopy` 原样回调硬件帧；`FallbackToSw` 完全不试硬件 |
| `hw_device_type` | `HwDeviceType::Auto` | `Auto` 按 CUDA→QSV→VAAPI→VDPAU→VideoToolbox→MediaCodec→D3D11VA→DXVA2 优先 |
| `enable_audio` / `enable_audio_output` | `true` / `true` | `false` 时不打开音频流、不建音频线程；无音频回调时用 DirectSound 直接出声 |
| `audio_sample_rate` / `audio_channels` | `int` 0 / 0 | `0` 跟随源；采样率允许 `0` 或 `1..384000`，声道允许 `0` 或 `1..8`（源 >8 截到 8） |
| `audio_format` / `audio_volume` | `S16` / `1.0f` | S16 / S16P / Float / FloatP；音量 0..8 线性，拒绝负数与非有限值，内部夹到 [0,8] |

### 5.3 `FFPlayer` 方法（真实签名）

```cpp
class FFPlayer {
public:
    class ResizeGuard {                 // 持 frame_write_mtx 独占锁；拷贝 delete，仅可移动
        explicit ResizeGuard(FFPlayer* player);  ~ResizeGuard();  ResizeGuard(ResizeGuard&&) noexcept;
        void set_output(int w, int h, int stride, size_t size, void* buf);
    };
    ResizeGuard begin_resize();
    FFPlayer();  ~FFPlayer();  FFPlayer(const FFPlayer&) = delete;  FFPlayer& operator=(const FFPlayer&) = delete;   // 析构调用 close()
    bool open(const char* url, Options opt = Options{});
    void close();
    Backend active_backend() const;   // Auto 解析后的实际后端
    bool start();  void stop();  bool is_running() const;  void seek(int64_t ms);
    void set_frame_callback(FrameCallback cb);  void set_audio_callback(AudioCallback cb);
    int width() const;  int height() const;  double duration_sec() const;  double frame_rate() const;
    const char* last_error() const;  bool is_hardware() const;  int hw_pixel_format() const;
    void pause();  void resume();  bool is_paused() const;  void set_loop(bool on);  bool is_loop() const;
    bool has_audio() const;  int audio_sample_rate() const;  int audio_channels() const;
    bool has_audio_output() const;  bool is_audio_output_playing() const;
    void set_volume(float volume);  float volume() const;  void set_muted(bool muted);  bool is_muted() const;
};
```

`open()` 先按 `Options::backend` 选择后端（默认 FFmpeg；切到 `MediaFoundation` 时创建内部 `MFPlayer`），再校验参数并隐式 `Close()`（可重复调用换片）；门面保存 `set_frame_callback` / `set_audio_callback` 的回调，切换后端后自动迁移，调用方仍只需在 `open` 前设置回调。`start()` 在 `fmt_ctx` 为空或音视频流都为 -1 时返回 `false`，否则重置队列、清 abort/paused、自增 epoch、启动时钟、建 1~3 个线程；`stop()` 后可再次 `start()` 从头播放；`close()` 释放全部 FFmpeg 对象并自增 epoch。

### 5.4 `DirectSoundPlayer`（`directsound.h`）

```cpp
class DirectSoundPlayer {
public:
    DirectSoundPlayer();  ~DirectSoundPlayer();     // 析构调用 Close()；拷贝构造/赋值 delete
    bool Open(int sample_rate, int channels, int bits_per_sample = 16);
    void Close();  bool IsOpen() const;
    bool Play();  void Pause();  void Stop();  void Flush();  void Drain(int timeout_ms);
    bool IsPlaying() const;
    bool Write(const void* data, size_t bytes);     // 阻塞；失败返回 false
    size_t BufferedBytes();  void SetVolume(float volume);  float Volume() const;  const std::string& LastError() const;
};
```

- `Open`：校验采样率 8000..192000、声道 1..8、`bits_per_sample == 16`；`CoInitializeEx(COINIT_MULTITHREADED)`（`RPC_E_CHANGED_MODE` 继续）、`DirectSoundCreate8`、`SetCooperativeLevel(GetDesktopWindow(), DSSCL_PRIORITY→DSSCL_NORMAL)`；二级缓冲区 `avgBytesPerSec/2`（≥4096、按 block_align 对齐），标志 `DSBCAPS_GETCURRENTPOSITION2 | DSBCAPS_GLOBALFOCUS | DSBCAPS_CTRLVOLUME`；清零后立即 `Play(0,0,DSBPLAY_LOOPING)` —— 打开即循环播放静音。
- `Write` 要求 `bytes` 为 block_align 整数倍；满/暂停/未 `Play` 时以 5 ms 粒度等待或返回；`Stop`/`Close` 唤醒并返回 `false`。`Stop` = 停播 + 游标归零 + 清零缓冲；从未开始时 `Play` 也先清空再播。`Drain` 轮询 `queued_bytes` 到 0 或超时（EOF 尾音）。`Flush` = 停播/归零/清零，原本在播则恢复 `Play`。`SetVolume` 把线性 0..1（NaN→0）映射为 `2000*log10(v)` 百分贝并夹到 `DSBVOLUME_MIN..MAX`。

### 5.5 Media Foundation 后端（`MFPlayer`，内部）

`FFPlayer` 在 `Options::backend == FFPlayer::Backend::MediaFoundation` 时内部创建
`MFPlayer`（`mfplayer.h/.cpp` 实现 `player_backend.h` 的 `IPlayerBackend`），
调用方仍只使用 `FFPlayer` 的公开接口，因此 `VideoFrame::data/linesize` 像素指针
契约不变。切换后端时门面把已保存的帧/音频回调迁移到新后端。

音频：MF Source Reader 输出 16-bit PCM 或 32-bit float，按 `audio_format`
提供 `S16` / `S16P` / `Float` / `FloatP`（平面格式由后端拆分），支持音频回调
或 `DirectSoundPlayer` 输出，音量 / 静音在 PCM 上缩放。视频支持 RGB32
（BGR24/RGB24/Native）与 I420（YUV420P，由 MF Video Processor 缩放），支持
运行期 `begin_resize`（视频线程重新协商输出类型）。

第一版限制：ZeroCopy 不支持（MF 需要 DXGI 资源，与 CPU 像素指针契约冲突；
`Open` 返回错误，`Auto` 会自动回退 FFmpeg）；`HwDeviceType` 硬解设备选择不适用
（MF 一版为软解，`is_hardware()` 固定 false）；外部 DIB 缓冲仅 RGB24/BGR24；
格式覆盖受系统 MF 限制（MP4/MOV/M4A/AVI/ASF/3GP 等，不含 MKV/FLV/TS）。
`open()` 用 `MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING` 请求 RGB32 或
I420；音频用独立的 Source Reader 协商 PCM/Float。

硬解/ZeroCopy 可行性验证（2026-12）：D3D11 设备 + `IMFDXGIDeviceManager` +
`MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS` 可以让 MF 走硬件解码并输出 DXGI RGB32
texture（`QI IMFDXGIBuffer`、`GetResource(ID3D11Texture2D)` 成功）；但同步
`ReadSample` 在 `Stop` 时无法被 `IMFSourceReader::Flush` 唤醒，ZeroCopy 的停止
不可靠；`IMF2DBuffer::Lock2D` 在硬件 DXGI buffer 上返回全零，CPU 下载也不可用。
因此 MF 后端保持软解、ZeroCopy 显式拒绝（`Auto` 回退 FFmpeg）；要启用需改为异步
Source Reader（`IMFSourceReaderCallback` + `Flush`）并单独验证。

## 6. 关键实现与线程模型

### 6.1 线程与队列

```
调用线程（open/start/seek/pause/stop/close/begin_resize）；start() 建线程，active_threads 计数
  ├─► demux_thread  av_read_frame → PacketQueue::Push
  │      video_queue(128 包) → video_thread(DecodeVideo) → DispatchVideo → FrameCallback
  │      audio_queue(256 包) → audio_thread(DecodeAudio) → DispatchAudio → AudioCallback / DirectSoundPlayer::Write
  └─► MediaClock（单一 PTS 墙钟，音视频共用）
```

- `PacketQueue`：`Push` 队列满时阻塞，`Pop` 取包后 `notify_all()` 唤醒生产者（`media.cpp:236-237`），长视频不会因队列满冻结 demux；`PushEof/WaitEof/AckEof` 用 epoch 协商「EOF 前的帧已解码并 flush 完」。
- EOF：`AVERROR_EOF` → 视频队列 `PushEof`+`WaitEof` → 音频队列同样 → `loop` 为真则 `DoSeek(0)` 继续，否则 `Finish()` 两队列并 `ThreadExit()`；后者在 `active_threads` 减到 0 时先 `Drain(1000)` 播完尾音，再 `Stop()` 并置 `running=false`，故 `is_running()` 表示「所有解码线程已退出」。
- 解码线程发现 epoch 变化即 `avcodec_flush_buffers`；音频侧还 `swr_free`、清 `audio_configured`、`next_audio_pts_ms=0`。

### 6.2 PTS 时钟

`MediaClock` 保存 `base_pts_ms`、`base_wall_ms` 与内部 `epoch`；`Start/Seek` 重设基准，`PauseShift` 在恢复时把墙钟基准后移暂停时长（`pause_begin_ms`）。`Wait(pts)` 在 `sync_to_pts=false` 时直接通过，否则按「差值 ≤5 ms 切片」等待、暂停时 5 ms 轮询；`abort` 或自身 epoch 变化返回 `false`，调用方丢帧。时刻换算为 `av_rescale_q(best_effort_timestamp|pts, time_base, {1,1000})`，音频无时间戳时用 `next_audio_pts_ms = pts + samples*1000/rate` 递推。音频在 `swr_convert` 与音量处理之后、投递之前等 PTS（`media.cpp:1446`）；视频在 ZeroCopy / Native / 转换三条路径上都在回调前等待。

### 6.3 epoch 与音频 transition

| 机制 | 位置 | 行为 |
| --- | --- | --- |
| `Impl::epoch` | `Start()`、`DoSeek()`、`Close()` 自增 | 包入队时记录 epoch；解码与投递都用它比对，不符即丢包/丢帧（含 EOF flush 出的帧） |
| `audio_transition` | `DoSeek()` | 置 true → `Stop()`（唤醒阻塞在 `Write` 的音频线程）→ 在 `audio_write_mtx` 内按 `paused` 决定 `Play()` → 置 false |
| `audio_write_mtx` / 尾音收尾 | `DispatchAudio`、`DoSeek`、音频 EOF、`ThreadExit` | 投递与清空串行化，锁内二次校验 `audio_transition`、`frame_epoch == epoch`、`abort`，旧 epoch 尾音不会写回；EOF 后非循环 `Drain(1000)`+`Stop()`，循环 `Drain(1000)`+`Pause()` 等 seek 重启 |

### 6.4 回调约束

回调运行在 `video_thread` / `audio_thread`；`std::function` 先在 `cb_mtx` 内拷出再在锁外调用，异常被 `catch (...)` 吞掉。禁止在回调内 `close()` / `stop()` / 析构：`JoinThreads()` 对「自己 join 自己」改为 `detach()`，但 `Close()` 随后释放 `AVFormatContext`/`AVCodecContext`/`SwsContext`，仍属未定义行为。可调用 `seek()` / `pause()` / `resume()` / `set_volume()` / `set_muted()` / `set_loop()`（只写原子量或请求位）；长时间阻塞会填满队列并反压 demux。与 UI 交互请自行 `PostMessageW`（`Core\main\modifyvideostream.cpp:237-240`）。

### 6.5 硬解探测与回退

`enable_hw` 默认 `true`。`open()` 内 `OpenVideo()` 先 `TryOpenHw`（按 `hw_device_type` 或 Auto 优先级创建设备并 `avcodec_open2`），成功后 `ProbeHardwareDecode()` 用**真实解码**验证：最多读 64 个视频包，解出硬件帧并 `av_hwframe_transfer_data` 下载到系统内存，成功 1 帧（尽量 3 帧）即认为硬解可用；期间 `send/receive` 失败、解码器输出非硬件帧、或下载失败，都判定硬解不可用。探测结束无论成败都 `av_seek_frame(...,0,AVSEEK_FLAG_BACKWARD)` 回卷并 `avcodec_flush_buffers`，失败时 `CloseHwDecoder()` 后 `OpenVideoSw()` 回退软解。这样虚拟机 WARP / 驱动异常下 `is_hardware()` 为 false，但画面仍由软解输出，不再黑屏。

运行期若已通过探测的硬解帧在 `DispatchVideo` 中下载失败，或解码线程 `send/receive` 失败，`DecodeVideo` 调用 `SwitchVideoToSoftware()`：释放硬解上下文、重建软件解码器，并按最近一帧 pts 请求 demux 回到关键帧；在 epoch 变化前丢弃队列里的旧包，避免软解从 GOP 中间开始花屏。结果是短暂停顿但继续播放、不黑屏，`is_hardware()` 变为 false，`last_error()` 记录 `hardware decode failed at runtime, switched to software`。

## 7. 依赖与运行期 DLL

| 类别 | 内容 |
| --- | --- |
| 头文件 / 模块 | `3rdparty/ffmpeg` 的 libavcodec(61)、libavformat(61)、libavutil(59)、libswscale(8)、libswresample(5)，`FFMPEG_VERSION "7.1.1"`；avformat 解封装、avcodec 软解与 `av_hwdevice_ctx_create` 硬解、avutil（channel_layout/error/frame/hwcontext/imgutils/pixfmt/samplefmt）、swscale、swresample |
| 许可证 | 当前 FFmpeg 7.1.1 构建未启用 `--enable-gpl` / `--enable-version3` / `--enable-nonfree`，未链接 x264/x265/libvpx 等 GPL 库，适用 **LGPL v2.1 or later**；文本在 `3rdparty/ffmpeg/LICENSE.md`、`COPYING.LGPLv2.1`（`COPYING.GPLv2/3` 为官方说明引用的参考文本，本构建不适用 GPL） |
| 系统库 / 导入库 | `dsound.lib`、`ole32.lib`（`#pragma comment`），头 `windows.h`、`mmsystem.h`、`dsound.h`、`objbase.h`；导入库 `Lib\<Platform>[_d>\avcodec.lib` 等与 `Media.lib` 同目录，`Media` 自身不链接 |
| 运行期 DLL | `avcodec-61.dll`、`avformat-61.dll`、`avutil-59.dll`、`swscale-8.dll`、`swresample-5.dll`（`Run\<配置>\` 另有 avfilter-10、libwebp*、zlib1 等同套产物） |
| 使用方链接 | `Media.lib` + 上述 5 个导入库 + `dsound.lib`；`Main` 再把 5 个 DLL 加入 `DelayLoadDLLs`（`Main\Main.vcxproj:217` 起共 8 处）；延迟加载只在 exe 侧配置 |
| MFPlayer | `mfplat.lib`、`mfreadwrite.lib`、`mfuuid.lib`（`mfplayer.cpp` 内 `#pragma comment`），系统 `mfplat.dll` / `mfreadwrite.dll`；Windows SDK 头 `mfapi.h` / `mfidl.h` / `mfreadwrite.h`；音频输出复用 `DirectSoundPlayer`（`dsound.lib` / `ole32.lib` 由 `directsound.cpp` 的 `#pragma comment` 传递）；无需随程序分发 MF DLL |

## 8. 构建与验证

构建：`机房工具箱2.0.sln` 选四种配置编 `Media`（或 `msbuild Media\Media.vcxproj /p:Configuration=Release /p:Platform=x64`），输出 `Lib\x64\Media.lib`、`Lib\x64_d\Media.lib`（Win32 同理）。

验证程序不参与工程编译：`Media\Temp\video_verify\` 含 `test_video.cpp`（25 个用例，只包含 `media.h`/`directsound.h`）、`build_test.cmd`、`fixtures\`（av.mp4、audio.m4a、video.mp4、test0/1.mp4、test0/1-10s.mp4）。
`build_test.cmd [x64|Win32] [Debug|Release]`（默认 x64 Debug）调 `VsDevCmd`，以 `/MT(d) /std:c++17 /utf-8 /I F:\proj\JK2` 编译并链接 `Media.lib avcodec.lib avformat.lib avutil.lib swscale.lib swresample.lib dsound.lib ole32.lib ws2_32.lib crypt32.lib advapi32.lib user32.lib gdi32.lib shell32.lib bcrypt.lib`。
产物 `test_video_<arch>_<config>.exe`，必须在 `video_verify` 目录内运行（用例走相对路径）；全通过打印 `ALL VIDEO TESTS PASSED`，否则 `N VIDEO TEST(S) FAILED` 并非 0 退出。

| 覆盖项 | 用例 | 关键断言 |
| --- | --- | --- |
| 音视频 / 纯音频 / 纯视频 | `TestAudioVideo`、`TestAudioOnly`、`TestVideoOnly` | ≥20 帧；160×120、44100Hz/2ch、时长 1.5~2.6s；纯音频视频帧为 0；纯视频音频帧为 0 |
| 元数据 / 静音 / 错误 / 外部缓冲 | `TestMetadataAndMute`、`TestExternalBuffer`、`TestExternalBufferLoop` | 采样率 22050/单声道/duration/无视频时宽高为 0/静音后样本和 == 0/缺失文件报错；`data[0]==buffer`、`linesize==stride` 且循环中地址不变；`begin_resize().set_output()` 可用 |
| seek（播放前/中/暂停态） | `TestSeek`、`TestSeekWhilePlaying`、`TestSeekWhilePausedOutput` | 首帧 pts ≥ 800；seek(1500) 后最大 pts ≥ 1300；暂停 + seek 后仍 `is_running()` |
| 格式与重采样 | `TestPlanarAudio`、`TestYuvAndNative` | S16P 双平面非空；44100→22050 单声道、48000 双声道；YUV420P 三平面、Native `native_format >= 0` |
| 循环 / 暂停恢复 / 音量 / 节流 | `TestLoop`、`TestAudioVideoLoop`、`TestPauseResume`、`TestVolume`、`TestSyncTiming` | 3~4s 内帧数越过阈值；暂停期帧数几乎不增、恢复后增长；0.25 增益样本和落在 15%~35%；2s 素材耗时 ≥1500ms |
| `DirectSoundPlayer` 直用 | `TestDirectSound` | Write / `BufferedBytes()>0` / Volume≈0.5 / Pause→Play→Flush→Stop→Close；打不开则 SKIP |
| FFPlayer 自动输出与重播 | `TestAudioOutputIntegration`、`TestAudioOutputNaturalEnd`、`TestAudioOutputRestart`、`TestAudioOutputLoop`、`TestAudioVideoLoopOutput`、`TestLongLoopOutput` | `has_audio_output()` 为真；自然结束后 `!is_audio_output_playing()`；连续两轮重播正常；循环 6s/12s 后仍在播放且帧数达标（旧音频不混入） |
| 长视频队列压力 | `TestLongQueue` | `test0/test1.mp4` 5s 内 >200 视频帧且 >200 音频帧（队列满不得冻结 demux） |
| 硬件解码 | `TestHardwareDecode` | 默认 `enable_hw=true` 时能出帧（有可用硬解则 `is_hardware()` 为真并打印像素格式，否则软解回退）；`FallbackToSw` 时 `is_hardware()==false` |

README 记录：四种配置均 `ALL VIDEO TESTS PASSED`；DirectSound 不可用环境自动 SKIP。2026-12 新增 `TestHardwareDecode` 后，物理机 Release x64 全 25 个用例通过（硬解 `on`，CUDA `fmt=117`）；另用 IAT 故障注入强制 `av_hwframe_transfer_data` 失败，验证运行期切软解（243 帧、`is_hardware=false`、`is_running=true`、无 abort）。

`FFPlayer` 后端切换验证（2026-12）：同一个 `FFPlayer` 先 `backend=MediaFoundation` 播放 `av.mp4`（160×120 / 25fps → 1920×1080 BGR24 外部 DIB + letterbox，50 帧、pts=0、指针/stride/居中正确、`is_hardware=false`），再切回默认 FFmpeg（50 帧、`is_hardware=true`），回调自动迁移；默认 FFmpeg 的 25 个用例仍全部通过。

MF 音频验证（2026-12）：`av.mp4`（AAC 44100/2ch）音频回调 88 帧 / 90112 样本 / 44100Hz / 2ch；DirectSound 输出 `has_audio_output=true`、播放中 `is_audio_output_playing=true`、停止后 `false`。

MF 音频格式（2026-12）：`S16` / `S16P` / `Float` / `FloatP` 各 88 帧、44100/2ch；平面格式 `data[1]` 非空。

MF YUV420P（2026-12）：`YUV420P` 640×480、`y_stride=640`、`u_stride=320`、三平面 `data[0..2]` 正常。

MF 运行期 resize（2026-12）：`test1.mp4` 播放中 640×480 → 800×600，回调尺寸变为 800×600，新旧外部缓冲指针均命中。

Auto 后端（2026-12）：`av.mp4` → MF；`auto.mkv`（扩展名 mkv）→ FFmpeg；`ZeroCopy + Auto` → MF 拒绝后回退 FFmpeg（`backend=FFmpeg`、`hw=1`、ZeroCopy 帧正常）。

MF 硬解/ZeroCopy（2026-12，未启用）：D3D11 硬件设备 + DXGI texture 可获取；同步 Source Reader 的停止/CPU 下载不稳定，故未纳入产品路径。

## 9. 注意事项

### 9.1 线程与生命周期

1. 回调内禁止 `close()` / `stop()` / 析构（析构即 `close()`）。
2. `seek()` 异步：只写 `seek_request`（取负表示无请求），由 demux 线程下一轮 `exchange(-1)` 执行 `DoSeek`；`fmt_ctx` 为空时静默忽略，未 `open()` 的 seek 不报错也不生效。
3. `stop()` 不自增 epoch，但会 abort 队列、`Stop` 音频、join 线程、清空队列并 flush 解码器；再次 `start()` 才自增 epoch 并从 `start_pts_ms` 重新计时。
4. `open()` 内部先 `Close()`，支持复用同一对象换片；`last_error()` 返回线程局部快照，同线程下次调用即失效，需留存请拷贝。

### 9.2 语义与格式限制

1. **队列/epoch**：不符 epoch 的包与帧一律丢弃，seek/loop 后无旧画面旧声音；`audio_transition` 期间（Stop→Play 之间）音频被跳过，seek 瞬间可能极短静音，属预期。
2. **音量**：0..8 增益在重采样后、投递前用软件乘法实现（S16 夹到 [-32768,32767]），因此**回调收到的 PCM 也已被缩放/静音**；`FFPlayer` 不调用 `DirectSoundPlayer::SetVolume`，DirectSound 缓冲音量保持 0 dB。
3. `DirectSoundPlayer` 仅 16-bit、8000..192000 Hz、1..8 声道；`FFPlayer` 允许采样率到 384000，超过 192000 时音频输出打不开（有回调仍有声，无回调则静音）。
4. `Native` / `ZeroCopy` 不缩放、不 letterbox、不写外部缓冲；`ZeroCopy` 只在硬解帧上成立，`hardware=true`、`hardware_frame` 仅在回调内有效；`letterbox` 仅 RGB24/BGR24。
5. `external_stride` 校验只在 RGB24/BGR24、`external_buf != nullptr` 且 `out_width > 0` 时执行；运行期还要求 `external_size >= stride*容器高`，否则静默改用内部 `AVFrame`；播放中可用 `begin_resize().set_output()` 改尺寸/缓冲（独占锁，勿在高频路径反复调用）。
6. `native_format` 在转换路径下等于目标格式（`out_pix`），只有 Native/ZeroCopy 才表示源格式；硬解仅覆盖 `AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX` 类设备，设备创建、`avcodec_open2` 或真实解码探测失败即回退软解（见 §6.5）；只支持单视频流 + 单音频流。
7. `DirectSoundPlayer::Open` 成功后即循环播放（内容为清零缓冲），`Write` 前无需 `Play`；但 `Stop` 之后必须先 `Play` 才能 `Write`；`Drain` 在暂停/未开始时直接返回；`Open` 所在线程 `CoInitializeEx`、`Close` 时 `CoUninitialize`（`RPC_E_CHANGED_MODE` 时跳过）。
8. **硬解探测**：`enable_hw` 默认 `true`，`open()` 会先用真实解码探测硬解（最多 3 帧、64 个视频包），设备创建 / 解码 / 下载到系统内存任一失败即回退软解，因此虚拟机 WARP 或驱动异常下不会黑屏；代价是 `open()` 多一次短解码 + `av_seek_frame(0)` 开销（本地文件几毫秒到几十毫秒），不可 seek 的流探测回卷失败也会回退软解。`is_hardware()` 反映探测结果：回退软解后为 `false`。运行期偶发失败也会原地切软解并回到最近关键帧（短暂停顿）。

### 9.3 与 `Media/README.md` 的差异（以代码为准）

| README 说法 | 实际情况 |
| --- | --- |
| 「解决方案中 `Core` 与 `Main` 都依赖 `Media`」 | `Core\Core.vcxproj` 既无 `ProjectReference` 也无 `Media.lib`，只靠 include 路径 `..\` 编到 `Media/media/media.h`（`Core\main\main.h:20`）；`Media.lib` 由 `Main` 链接（`Main\Main.vcxproj:215` 起共 8 处）。真实关系是「Main 链接 Media」 |
| 「`Main` 的 … DelayLoad 加入 `swresample-5.dll`」 | 实为 5 个：`avcodec-61;avformat-61;avutil-59;swscale-8;swresample-5`（`Main\Main.vcxproj:217/256/298/338/374/410/449/489`） |
| 「`Media` 不链接 FFmpeg / DirectSound」 | 工程确无 `<AdditionalDependencies>`，但 `directsound.cpp:23-24` 的 `#pragma comment(lib,…)` 会把 dsound/ole32 的 defaultlib 记录写进 `Media.lib`，最终链接自动生效（`Main` 又显式写一次，不冲突） |
| 「`Write` 在 Stop/Close 时被唤醒并返回」 | 返回 `false`；从未 `Play`（含 `Stop` 之后）时直接返回 `false`，暂停期间则等待 |
| 未提及 `begin_resize()` / `ResizeGuard`；未提及「`Open` 即开始循环播放」「`set_volume` 也作用于回调 PCM」 | 均为真实行为，见 §5.3、§9.2 |

另：`Media\Temp\video_verify\build_test.cmd:17,22,28,31` 硬编码 `F:\proj\JK2`（指向本仓库的符号链接）与 `F:\Program\MSVS\2022\Community`，换路径/VS 版本后需自行修改。

## 10. 参考文件清单

| 文件 | 关注点 |
| --- | --- |
| `Media\media\media.h` / `directsound.h` | 公共类型、`Options` 默认值、回调与格式契约 |
| `Media\media\player_backend.h` / `mfplayer.h` / `mfplayer.cpp` | 内部 `IPlayerBackend` 接口；`MFPlayer` 作为 `FFPlayer` 的可选后端：视频 Source Reader RGB32 / 缩放 / letterbox / 外部 DIB / PTS；音频 Source Reader PCM 16-bit + DirectSound、音量/静音、暂停/seek/循环 |
| `Media\media\media.cpp` | `Impl` `:341`；`PacketQueue` `:185`；`MediaClock` `:282`；`open` `:621`；`TryOpenHw` `:988`；`SwitchVideoToSoftware` `:1092`；`ProbeHardwareDecode` `:1112`；`DispatchVideo` `:1284`；`DecodeVideo` `:1687`；`DoSeek` `:1909`；`Start` `:2056`；`Stop` `:2104`；公共门面 `:2160` 起 |
| `Media\media\directsound.cpp` | `Open` `:172-276`、`Play/Pause/Stop/Flush` `:310-375`、`Drain` `:383-402`、`Write` `:404-470`、`SetVolume` `:479-490` |
| `Media\Media.vcxproj` / `.filters`、`README.md`、`Temp\video_verify\test_video.cpp` / `build_test.cmd` | 构建属性、include 路径、输出目录、源文件；模块自述（差异见 §9.3）；25 个用例与断言（`main` `:714-745`）；手工构建与链接库清单 |
| `Main\Main.vcxproj`、`Core\main\main.h` / `vars.cpp` / `modifyvideostream.cpp` | `Media.lib;dsound.lib`、FFmpeg 导入库、`DelayLoadDLLs`；真实调用方：全局 player/opt、BGR24+letterbox+共享内存缓冲、回调内 `PostMessageW` |