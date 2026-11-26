# Media

`JK2/Media` 是独立的媒体模块（`StaticLibrary`，`Media.lib`），提供：

- FFmpeg 视频 / 音频解码与播放封装（`FFPlayer`，pimpl，公共头不含 FFmpeg 类型）；
- 16-bit PCM 的 DirectSound 声音输出（`DirectSoundPlayer`）；
- FFmpeg 头文件与解码库位置（`Media/3rdparty/ffmpeg`）。

## 目录结构

```
Media/
├─ Media.vcxproj / .filters       Media 静态库工程
├─ media/
│   ├─ media.h / media.cpp        FFPlayer：视频 + 音频、硬件解码、pimpl
│   └─ directsound.h / .cpp       DirectSound 16-bit PCM 输出
├─ 3rdparty/
│   └─ ffmpeg/                    FFmpeg 7.x 头文件（avcodec/avformat/avutil/
│                                  swresample/swscale 等）
└─ Temp/video_verify/             验证程序与测试素材（不参与工程编译）
```

## FFPlayer

`media.h` 只声明公共接口，**不包含任何 FFmpeg 头文件**，也不暴露
`AVFrame`、`AVCodecContext`、`AVRational`、`AVPixelFormat` 等类型；所有
FFmpeg 状态、解码线程、音视频队列、PTS 时钟和硬件设备都在
`media.cpp` 的 `FFPlayer::Impl` 中。

能力：

- 视频：软解 / 硬解（下载到系统内存或 ZeroCopy）、RGB24 / BGR24 / YUV420P /
  Native、缩放、letterbox、外部 DIB 缓冲、PTS 节流、暂停 / 恢复、seek、循环；
- 音频：FFmpeg 解码，libswresample 重采样为 S16 / S16P / Float / FloatP；
  可指定输出采样率 / 声道数（最多 8），音量 0..8、静音；
- 未设置 `AudioCallback` 且 `Options::enable_audio_output` 为 `true` 时，
  `FFPlayer` 自动通过 `DirectSoundPlayer` 输出声音；
- 设置 `AudioCallback` 后由调用方消费 PCM，`FFPlayer` 不再打开 DirectSound，
  避免重复出声；
- 纯音频、纯视频文件均可打开；
- 音视频共用一条 PTS 媒体时钟；EOF 时先 flush 解码器再循环 / 结束。
- 有界 PacketQueue 的 `Pop` 在取出包后唤醒等待中的 demux 生产者，避免长视频
  队列满后 demux 永久阻塞（表现为画面冻结、声音缓冲区继续循环）。
- seek / loop 时先递增 epoch，再进入音频 transition：先 Stop（唤醒可能阻塞在
  Write 中的音频线程），在 `audio_write_mtx` 内清空并按需 Play；音频投递
  在同一把锁内校验 epoch，旧 epoch 的尾音不会在 seek 之后写回，避免循环 /
  重播开始时的回音、沙哑。

典型用法：

```cpp
FFPlayer player;
FFPlayer::Options options;
options.out_fmt = FFPlayer::PixelFmt::BGR24;
options.enable_audio_output = true;   // 无回调时自动 DirectSound 输出

player.set_frame_callback([](const FFPlayer::VideoFrame& frame, int64_t pts) {
    // frame.data / linesize 仅在此回调内有效
});
player.open("video.mp4", options);
player.start();
// ...
player.stop();
player.close();
```

如需自行播放音频：

```cpp
player.set_audio_callback([](const FFPlayer::AudioFrame& frame, int64_t pts) {
    // 交错 S16 时：frame.data[0]，长度 frame.samples * frame.channels * 2
});
```

回调运行在内部解码线程；不要在回调中调用 `close()` / `stop()` 或析构
`FFPlayer`，可以调用 `seek()` / `pause()` / `resume()` / `set_volume()`。

## DirectSoundPlayer

`Media/media/directsound.*` 是独立的 16-bit PCM 输出封装，头文件不包含
`<dsound.h>`：

```cpp
DirectSoundPlayer output;
if (output.Open(48000, 2, 16)) {
    output.Write(pcm16, bytes);   // 阻塞；缓冲区满时等待播放
    output.Pause();
    output.Play();
    output.Flush();
    output.Drain(1000);           // 等待尾音播完（EOF 时使用）
    output.Stop();
    output.Close();
}
```

- 只支持 16-bit PCM，采样率 8000..192000，声道 1..8；
- `Write` 按 block align 校验，内部用 DirectSound 二级缓冲区循环播放；
- `Pause` / `Play` / `Stop` / `Flush` 线程安全，`Write` 在 Stop/Close 时被唤醒并返回；
- `Stop` 会停止并清空二级缓冲区；从停止状态 `Play` 时也先清空，避免重播时
  先循环上一段旧数据；
- `Drain` 等待已排队 PCM 播完（或超时）；非循环播放时，音频流自然结束后
  先 Drain 再 Stop；循环播放时先 Drain 再 Pause，等视频 EOF 后由 seek 的
  `Flush` + `Play` 重新开始，避免等待视频收尾期间循环尾音。
- `SetVolume` 线性增益 0..1，映射到 DirectSound 百分贝；
- 依赖 `dsound.lib`、`ole32.lib`（源码内已 `#pragma comment`，最终链接仍需库路径）。

## 构建

- `Media.vcxproj` 输出到 `Lib/<Platform>[_d]/Media.lib`；
- include 目录：`Media/`、解决方案根、`Media/3rdparty/ffmpeg`；
- `Media` 不链接 FFmpeg / DirectSound；最终可执行程序需要链接
  `Media.lib`、FFmpeg 导入库（avcodec/avformat/avutil/swscale/swresample）、
  `dsound.lib`、`ole32.lib`；
- 解决方案中 `Core` 与 `Main` 都依赖 `Media`；`Main` 的
  `AdditionalDependencies` 已加入 `Media.lib;dsound.lib`，DelayLoad 加入
  `swresample-5.dll`；
- 运行目录中的 `avcodec-61.dll` / `avformat-61.dll` / `avutil-59.dll` /
  `swscale-8.dll` / `swresample-5.dll` 必须齐全。

## 验证

验证程序位于 `Media/Temp/video_verify/`：

- `fixtures/av.mp4`：2 秒 MPEG-4 + AAC 音视频；
- `fixtures/audio.m4a`：纯音频；
- `fixtures/video.mp4`：纯视频；
- `test_video.cpp`：音视频同步、纯音频、纯视频、采样率 / 声道数、S16 / Float /
  S16P、静音 / 音量缩放、外部 DIB、YUV420P / Native、pause/resume、
  seek（播放前 / 播放中）、循环（含音视频 / 外部缓冲）、PTS 节流、
  DirectSound 输出、自然 EOF 停止输出、`FFPlayer` 无回调自动输出、
  重播与循环时的 DirectSound 清空 / epoch 串行化、暂停状态下 seek，
  以及长视频 `test0.mp4` / `test1.mp4`、`test0-10s.mp4` / `test1-10s.mp4`
  （队列满后 demux 必须继续读取，循环 / 重播不产生旧音频混入）；
- `build_test.cmd`：x64 / Win32 × Debug / Release；测试只包含
  `Media/media/media.h` 与 `Media/media/directsound.h`，不包含 FFmpeg 头文件。

已验证：四种配置全部 `ALL VIDEO TESTS PASSED`；DirectSound 在不可用环境下
自动跳过，不影响解码 / 回调测试。
