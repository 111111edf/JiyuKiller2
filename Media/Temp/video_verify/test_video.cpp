#include "Media/media/media.h"
#include "Media/media/directsound.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

namespace {

int g_failures = 0;

void Check(const char* name, bool condition) {
    if (!condition) {
        std::printf("FAIL %s\n", name);
        ++g_failures;
    }
}

struct Stats {
    int video_frames = 0;
    int audio_frames = 0;
    int64_t audio_samples = 0;
    int64_t audio_abs_sum = 0;
    int audio_rate = 0;
    int audio_channels = 0;
    int video_width = 0;
    int video_height = 0;
    int64_t first_video_pts = -1;
    int64_t first_audio_pts = -1;
    bool video_data_ok = true;
    bool audio_data_ok = true;
    bool video_format_ok = true;
    bool audio_format_ok = true;
};

void VideoCallback(Stats* stats,
                   const FFPlayer::VideoFrame& frame,
                   int64_t pts) {
    ++stats->video_frames;
    stats->video_width = frame.width;
    stats->video_height = frame.height;
    if (stats->first_video_pts < 0) stats->first_video_pts = pts;
    if (frame.data[0] == nullptr || frame.linesize[0] <= 0) {
        stats->video_data_ok = false;
    }
    if (frame.format != FFPlayer::PixelFmt::BGR24) {
        stats->video_format_ok = false;
    }
}

void AudioCallback(Stats* stats,
                   const FFPlayer::AudioFrame& frame,
                   int64_t pts) {
    ++stats->audio_frames;
    stats->audio_rate = frame.sample_rate;
    stats->audio_channels = frame.channels;
    if (stats->first_audio_pts < 0) stats->first_audio_pts = pts;
    if (frame.data[0] == nullptr || frame.samples <= 0 ||
        frame.channels <= 0 || frame.sample_rate <= 0) {
        stats->audio_data_ok = false;
        return;
    }
    if (frame.format != FFPlayer::AudioSampleFormat::S16 &&
        frame.format != FFPlayer::AudioSampleFormat::Float) {
        stats->audio_format_ok = false;
    }

    const int64_t count =
        static_cast<int64_t>(frame.samples) * frame.channels;
    int64_t sum = 0;
    if (frame.format == FFPlayer::AudioSampleFormat::Float) {
        const auto* samples =
            reinterpret_cast<const float*>(frame.data[0]);
        for (int64_t i = 0; i < count; ++i) {
            sum += static_cast<int64_t>(std::fabs(samples[i]) * 1000.0f);
        }
    } else {
        const auto* samples =
            reinterpret_cast<const int16_t*>(frame.data[0]);
        for (int64_t i = 0; i < count; ++i) {
            sum += std::abs(static_cast<int>(samples[i]));
        }
    }
    stats->audio_samples += count;
    stats->audio_abs_sum += sum;
}

bool WaitFinished(FFPlayer* player, int timeout_ms) {
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(timeout_ms);
    while (player->is_running()) {
        if (std::chrono::steady_clock::now() >= deadline) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
}

FFPlayer::Options BaseOptions(bool sync) {
    FFPlayer::Options options;
    options.out_fmt = FFPlayer::PixelFmt::BGR24;
    options.sync_to_pts = sync;
    options.enable_audio = true;
    return options;
}

Stats Run(const char* path,
          const FFPlayer::Options& options,
          int timeout_ms,
          FFPlayer** out_player = nullptr,
          const std::function<void(FFPlayer*)>& before_start = {}) {
    Stats stats;
    auto* player = new FFPlayer();
    player->set_frame_callback(
        [&stats](const FFPlayer::VideoFrame& frame, int64_t pts) {
            VideoCallback(&stats, frame, pts);
        });
    player->set_audio_callback(
        [&stats](const FFPlayer::AudioFrame& frame, int64_t pts) {
            AudioCallback(&stats, frame, pts);
        });
    std::string error;
    if (!player->open(path, options)) {
        error = player->last_error();
    }
    Check("open media", error.empty());
    if (error.empty()) {
        if (before_start) before_start(player);
        Check("start media", player->start());
        Check("wait media", WaitFinished(player, timeout_ms));
        player->stop();
    }
    if (out_player != nullptr) {
        *out_player = player;
    } else {
        delete player;
    }
    return stats;
}

void TestAudioVideo() {
    Stats stats = Run("fixtures/av.mp4", BaseOptions(false), 10000);
    Check("av video frames", stats.video_frames >= 20);
    Check("av audio frames", stats.audio_frames >= 20);
    Check("av video data", stats.video_data_ok);
    Check("av audio data", stats.audio_data_ok);
    Check("av format", stats.video_format_ok && stats.audio_format_ok);
    Check("av width", stats.video_width == 160);
    Check("av height", stats.video_height == 120);
    Check("av audio rate", stats.audio_rate == 44100);
    Check("av audio channels", stats.audio_channels == 2);
    const double seconds =
        static_cast<double>(stats.audio_samples) / (44100.0 * 2.0);
    Check("av audio duration", seconds > 1.5 && seconds < 2.6);
    Check("av audio not silent", stats.audio_abs_sum > 100000);
}

void TestAudioOnly() {
    Stats stats = Run("fixtures/audio.m4a", BaseOptions(false), 10000);
    Check("audio only no video", stats.video_frames == 0);
    Check("audio only frames", stats.audio_frames >= 20);
    Check("audio only rate", stats.audio_rate == 48000);
    Check("audio only channels", stats.audio_channels == 2);
    Check("audio only data", stats.audio_data_ok);
    Check("audio only not silent", stats.audio_abs_sum > 100000);
}

void TestVideoOnly() {
    Stats stats = Run("fixtures/video.mp4", BaseOptions(false), 10000);
    Check("video only frames", stats.video_frames >= 20);
    Check("video only no audio", stats.audio_frames == 0);
}

void TestMetadataAndMute() {
    FFPlayer player;
    FFPlayer::Options options = BaseOptions(false);
    options.audio_sample_rate = 22050;
    options.audio_channels = 1;
    options.audio_format = FFPlayer::AudioSampleFormat::Float;
    Check("metadata open", player.open("fixtures/audio.m4a", options));
    Check("metadata has audio", player.has_audio());
    Check("metadata audio rate", player.audio_sample_rate() == 22050);
    Check("metadata audio channels", player.audio_channels() == 1);
    Check("metadata duration", player.duration_sec() > 1.5 &&
                                    player.duration_sec() < 2.5);
    Check("metadata no video", player.width() == 0 && player.height() == 0);
    Check("metadata frame rate", player.frame_rate() == 0.0);

    Stats stats;
    player.set_audio_callback(
        [&stats](const FFPlayer::AudioFrame& frame, int64_t pts) {
            AudioCallback(&stats, frame, pts);
        });
    player.set_muted(true);
    Check("metadata start", player.start());
    Check("metadata wait", WaitFinished(&player, 10000));
    Check("mute zero samples",
          stats.audio_samples > 0 && stats.audio_abs_sum == 0);

    player.close();
    Check("missing open", !player.open("fixtures/missing.mp4"));
    Check("missing error", player.last_error()[0] != '\0');
}

void TestExternalBuffer() {
    const int width = 160;
    const int height = 120;
    const int stride = (width * 3 + 3) & ~3;
    std::vector<uint8_t> buffer(static_cast<size_t>(stride) * height, 0xCD);

    FFPlayer::Options options = BaseOptions(false);
    options.out_width = width;
    options.out_height = height;
    options.external_buf = buffer.data();
    options.external_stride = stride;
    options.external_size = buffer.size();

    FFPlayer player;
    std::atomic<bool> same_buffer{true};
    player.set_frame_callback(
        [&](const FFPlayer::VideoFrame& frame, int64_t) {
            if (frame.data[0] != buffer.data() ||
                frame.linesize[0] != stride ||
                frame.width != width || frame.height != height) {
                same_buffer.store(false);
            }
        });
    Check("external open", player.open("fixtures/video.mp4", options));
    Check("external start", player.start());
    Check("external wait", WaitFinished(&player, 10000));
    Check("external buffer", same_buffer.load());

    auto guard = player.begin_resize();
    guard.set_output(width, height, stride, buffer.size(), buffer.data());
}

void TestSeek() {
    FFPlayer player;
    FFPlayer::Options options = BaseOptions(false);
    std::atomic<int64_t> first_video_pts{-1};
    std::atomic<int64_t> first_audio_pts{-1};
    player.set_frame_callback(
        [&](const FFPlayer::VideoFrame&, int64_t pts) {
            if (first_video_pts.load() < 0) first_video_pts.store(pts);
        });
    player.set_audio_callback(
        [&](const FFPlayer::AudioFrame&, int64_t pts) {
            if (first_audio_pts.load() < 0) first_audio_pts.store(pts);
        });
    Check("seek open", player.open("fixtures/av.mp4", options));
    player.seek(1000);
    Check("seek start", player.start());
    Check("seek wait", WaitFinished(&player, 10000));
    Check("seek video pts", first_video_pts.load() >= 800);
    Check("seek audio pts", first_audio_pts.load() >= 800);
}

void TestPlanarAudio() {
    FFPlayer player;
    FFPlayer::Options options = BaseOptions(false);
    options.audio_format = FFPlayer::AudioSampleFormat::S16P;
    options.audio_sample_rate = 48000;
    options.audio_channels = 2;
    std::atomic<int> frames{0};
    std::atomic<bool> planes_ok{true};
    player.set_audio_callback(
        [&](const FFPlayer::AudioFrame& frame, int64_t) {
            ++frames;
            if (frame.format != FFPlayer::AudioSampleFormat::S16P ||
                frame.data[0] == nullptr || frame.data[1] == nullptr ||
                frame.linesize[0] <= 0 || frame.linesize[1] <= 0 ||
                frame.samples <= 0 || frame.channels != 2) {
                planes_ok.store(false);
            }
        });
    Check("planar open", player.open("fixtures/audio.m4a", options));
    Check("planar start", player.start());
    Check("planar wait", WaitFinished(&player, 10000));
    Check("planar frames", frames.load() >= 20);
    Check("planar planes", planes_ok.load());
}

void TestLoop() {
    FFPlayer player;
    FFPlayer::Options options = BaseOptions(false);
    options.loop = true;
    std::atomic<int> frames{0};
    player.set_frame_callback(
        [&](const FFPlayer::VideoFrame&, int64_t) { ++frames; });
    Check("loop open", player.open("fixtures/video.mp4", options));
    Check("loop start", player.start());
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::seconds(3);
    while (frames.load() < 60 &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    player.stop();
    Check("loop frames", frames.load() >= 60);
    Check("loop stopped", !player.is_running());
}

void TestSeekWhilePlaying() {
    FFPlayer player;
    FFPlayer::Options options = BaseOptions(true);
    std::atomic<int64_t> max_after_seek{-1};
    std::atomic<bool> seek_started{false};
    player.set_frame_callback(
        [&](const FFPlayer::VideoFrame&, int64_t pts) {
            if (seek_started.load() && pts > max_after_seek.load()) {
                max_after_seek.store(pts);
            }
        });
    Check("seek playing open", player.open("fixtures/av.mp4", options));
    Check("seek playing start", player.start());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    seek_started.store(true);
    player.seek(1500);
    Check("seek playing wait", WaitFinished(&player, 10000));
    Check("seek playing pts", max_after_seek.load() >= 1300);
}

void TestYuvAndNative() {
    {
        FFPlayer player;
        FFPlayer::Options options = BaseOptions(false);
        options.out_fmt = FFPlayer::PixelFmt::YUV420P;
        std::atomic<bool> ok{true};
        player.set_frame_callback(
            [&](const FFPlayer::VideoFrame& frame, int64_t) {
                if (frame.format != FFPlayer::PixelFmt::YUV420P ||
                    frame.data[0] == nullptr || frame.data[1] == nullptr ||
                    frame.data[2] == nullptr || frame.width != 160 ||
                    frame.height != 120) {
                    ok.store(false);
                }
            });
        Check("yuv open", player.open("fixtures/video.mp4", options));
        Check("yuv start", player.start());
        Check("yuv wait", WaitFinished(&player, 10000));
        Check("yuv frames", ok.load());
    }
    {
        FFPlayer player;
        FFPlayer::Options options = BaseOptions(false);
        options.out_fmt = FFPlayer::PixelFmt::Native;
        std::atomic<bool> ok{true};
        player.set_frame_callback(
            [&](const FFPlayer::VideoFrame& frame, int64_t) {
                if (frame.format != FFPlayer::PixelFmt::Native ||
                    frame.data[0] == nullptr || frame.native_format < 0) {
                    ok.store(false);
                }
            });
        Check("native open", player.open("fixtures/video.mp4", options));
        Check("native start", player.start());
        Check("native wait", WaitFinished(&player, 10000));
        Check("native frames", ok.load());
    }
}

void TestPauseResume() {
    FFPlayer player;
    std::atomic<int> frames{0};
    player.set_frame_callback(
        [&](const FFPlayer::VideoFrame&, int64_t) { ++frames; });
    Check("pause open", player.open("fixtures/av.mp4", BaseOptions(true)));
    Check("pause start", player.start());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    player.pause();
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    const int paused_count = frames.load();
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    Check("pause stopped frames", frames.load() <= paused_count + 2);
    player.resume();
    Check("pause wait", WaitFinished(&player, 10000));
    Check("pause resumed frames", frames.load() > paused_count + 5);
}

void TestVolume() {
    Stats full = Run("fixtures/audio.m4a", BaseOptions(false), 10000);
    Stats quiet = Run(
        "fixtures/audio.m4a", BaseOptions(false), 10000, nullptr,
        [](FFPlayer* player) { player->set_volume(0.25f); });
    Check("volume full nonzero", full.audio_abs_sum > 100000);
    Check("volume quiet nonzero", quiet.audio_abs_sum > 0);
    Check("volume scaled", quiet.audio_abs_sum < full.audio_abs_sum * 35 / 100 &&
                              quiet.audio_abs_sum >
                                  full.audio_abs_sum * 15 / 100);
}

void TestDirectSound() {
    DirectSoundPlayer output;
    if (!output.Open(48000, 2, 16)) {
        std::printf("SKIP DirectSound output: %s\n",
                    output.LastError().c_str());
        return;
    }
    Check("ds open", output.IsOpen());
    std::vector<int16_t> samples(4800 * 2);
    for (size_t index = 0; index < samples.size() / 2; ++index) {
        const double phase =
            2.0 * 3.14159265358979323846 * 440.0 * index / 48000.0;
        const int16_t value =
            static_cast<int16_t>(std::sin(phase) * 12000.0);
        samples[index * 2] = value;
        samples[index * 2 + 1] = value;
    }
    Check("ds write", output.Write(samples.data(),
                                   samples.size() * sizeof(int16_t)));
    Check("ds buffered", output.BufferedBytes() > 0);
    output.SetVolume(0.5f);
    Check("ds volume", std::fabs(output.Volume() - 0.5f) < 0.001f);
    output.Pause();
    output.Play();
    output.Flush();
    output.Stop();
    output.Close();
    Check("ds closed", !output.IsOpen());
}

void TestAudioOutputIntegration() {
    FFPlayer player;
    FFPlayer::Options options = BaseOptions(false);
    Check("output open", player.open("fixtures/audio.m4a", options));
    if (!player.has_audio_output()) {
        std::printf("SKIP FFPlayer DirectSound output\n");
        player.close();
        return;
    }
    Check("output active", player.has_audio_output());
    Check("output start", player.start());
    Check("output wait", WaitFinished(&player, 10000));
    player.stop();
    Check("output stopped", !player.is_running());
}

void TestAudioVideoLoop() {
    FFPlayer player;
    FFPlayer::Options options = BaseOptions(false);
    options.loop = true;
    std::atomic<int> video_frames{0};
    std::atomic<int> audio_frames{0};
    player.set_frame_callback(
        [&](const FFPlayer::VideoFrame&, int64_t) { ++video_frames; });
    player.set_audio_callback(
        [&](const FFPlayer::AudioFrame&, int64_t) { ++audio_frames; });
    Check("av loop open", player.open("fixtures/av.mp4", options));
    Check("av loop start", player.start());
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::seconds(4);
    while ((video_frames.load() < 120 || audio_frames.load() < 120) &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    player.stop();
    Check("av loop video frames", video_frames.load() >= 120);
    Check("av loop audio frames", audio_frames.load() >= 120);
}

void TestAudioVideoLoopOutput() {
    FFPlayer player;
    FFPlayer::Options options = BaseOptions(false);
    options.loop = true;
    std::atomic<int> video_frames{0};
    player.set_frame_callback(
        [&](const FFPlayer::VideoFrame&, int64_t) { ++video_frames; });
    Check("av output loop open", player.open("fixtures/av.mp4", options));
    if (!player.has_audio_output()) {
        std::printf("SKIP av DirectSound loop\n");
        player.close();
        return;
    }
    Check("av output loop start", player.start());
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::seconds(8);
    while (video_frames.load() < 120 &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    const bool still_playing = player.is_audio_output_playing();
    player.stop();
    Check("av output loop video frames", video_frames.load() >= 120);
    Check("av output loop audio playing", still_playing);
}

void TestAudioOutputNaturalEnd() {
    FFPlayer player;
    FFPlayer::Options options = BaseOptions(false);
    Check("natural open", player.open("fixtures/audio.m4a", options));
    if (!player.has_audio_output()) {
        std::printf("SKIP natural DirectSound end\n");
        player.close();
        return;
    }
    Check("natural start", player.start());
    Check("natural wait", WaitFinished(&player, 10000));
    Check("natural audio stopped", !player.is_audio_output_playing());
    player.close();
}

void TestExternalBufferLoop() {
    const int width = 160;
    const int height = 120;
    const int stride = (width * 3 + 3) & ~3;
    std::vector<uint8_t> buffer(static_cast<size_t>(stride) * height, 0xCD);

    FFPlayer::Options options = BaseOptions(true);
    options.loop = true;
    options.letterbox = true;
    options.out_width = width;
    options.out_height = height;
    options.external_buf = buffer.data();
    options.external_stride = stride;
    options.external_size = buffer.size();

    FFPlayer player;
    std::atomic<int> frames{0};
    std::atomic<bool> same_buffer{true};
    player.set_frame_callback(
        [&](const FFPlayer::VideoFrame& frame, int64_t) {
            ++frames;
            if (frame.data[0] != buffer.data() ||
                frame.linesize[0] != stride) {
                same_buffer.store(false);
            }
        });
    Check("external loop open", player.open("fixtures/video.mp4", options));
    Check("external loop start", player.start());
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::seconds(5);
    while (frames.load() < 60 &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    player.stop();
    Check("external loop frames", frames.load() >= 60);
    Check("external loop buffer", same_buffer.load());
}

void TestLongQueue() {
    const char* files[] = {"fixtures/test0.mp4", "fixtures/test1.mp4"};
    for (const char* path : files) {
        FILE* file = std::fopen(path, "rb");
        if (file == nullptr) {
            std::printf("SKIP long queue %s (missing)\n", path);
            continue;
        }
        std::fclose(file);

        FFPlayer player;
        FFPlayer::Options options = BaseOptions(false);
        options.loop = false;
        std::atomic<int> video_frames{0};
        std::atomic<int> audio_frames{0};
        player.set_frame_callback(
            [&](const FFPlayer::VideoFrame&, int64_t) { ++video_frames; });
        player.set_audio_callback(
            [&](const FFPlayer::AudioFrame&, int64_t) { ++audio_frames; });
        Check("long queue open", player.open(path, options));
        Check("long queue start", player.start());
        std::this_thread::sleep_for(std::chrono::seconds(5));
        player.stop();
        Check("long queue video", video_frames.load() > 200);
        Check("long queue audio", audio_frames.load() > 200);
    }
}

void TestAudioOutputRestart() {
    FFPlayer player;
    FFPlayer::Options options = BaseOptions(false);
    Check("restart open", player.open("fixtures/audio.m4a", options));
    if (!player.has_audio_output()) {
        std::printf("SKIP restart DirectSound\n");
        player.close();
        return;
    }
    for (int round = 0; round < 2; ++round) {
        Check("restart start", player.start());
        Check("restart wait", WaitFinished(&player, 10000));
        Check("restart stopped", !player.is_audio_output_playing());
    }
    player.close();
}

void TestAudioOutputLoop() {
    FFPlayer player;
    FFPlayer::Options options = BaseOptions(false);
    options.loop = true;
    Check("audio loop open", player.open("fixtures/audio.m4a", options));
    if (!player.has_audio_output()) {
        std::printf("SKIP audio DirectSound loop\n");
        player.close();
        return;
    }
    Check("audio loop start", player.start());
    std::this_thread::sleep_for(std::chrono::seconds(6));
    Check("audio loop playing", player.is_audio_output_playing());
    player.stop();
    Check("audio loop stopped", !player.is_audio_output_playing());
    player.close();
}

void TestLongLoopOutput() {
    const char* files[] = {"fixtures/test0-10s.mp4",
                           "fixtures/test1-10s.mp4"};
    for (const char* path : files) {
        FILE* file = std::fopen(path, "rb");
        if (file == nullptr) {
            std::printf("SKIP long loop output %s (missing)\n", path);
            continue;
        }
        std::fclose(file);

        FFPlayer player;
        FFPlayer::Options options = BaseOptions(false);
        options.loop = true;
        std::atomic<int> video_frames{0};
        player.set_frame_callback(
            [&](const FFPlayer::VideoFrame&, int64_t) { ++video_frames; });
        Check("long loop open", player.open(path, options));
        if (!player.has_audio_output()) {
            std::printf("SKIP long DirectSound loop\n");
            player.close();
            continue;
        }
        Check("long loop start", player.start());
        std::this_thread::sleep_for(std::chrono::seconds(12));
        const bool playing = player.is_audio_output_playing();
        player.stop();
        Check("long loop frames", video_frames.load() > 200);
        Check("long loop audio", playing);
        player.close();
    }
}

void TestSeekWhilePausedOutput() {
    FFPlayer player;
    FFPlayer::Options options = BaseOptions(false);
    Check("paused output seek open",
          player.open("fixtures/av.mp4", options));
    if (!player.has_audio_output()) {
        std::printf("SKIP paused DirectSound seek\n");
        player.close();
        return;
    }
    Check("paused output seek start", player.start());
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    player.pause();
    player.seek(1000);
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    Check("paused output seek running", player.is_running());
    player.resume();
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    player.stop();
    player.close();
}

void TestSyncTiming() {
    const auto begin = std::chrono::steady_clock::now();
    Stats stats = Run("fixtures/av.mp4", BaseOptions(true), 10000);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - begin)
                             .count();
    Check("sync frames",
          stats.video_frames >= 20 && stats.audio_frames >= 20);
    Check("sync elapsed", elapsed >= 1500);
}

}  // namespace

int main() {
    TestAudioVideo();
    TestAudioOnly();
    TestVideoOnly();
    TestMetadataAndMute();
    TestExternalBuffer();
    TestSeek();
    TestPlanarAudio();
    TestLoop();
    TestSeekWhilePlaying();
    TestYuvAndNative();
    TestPauseResume();
    TestVolume();
    TestDirectSound();
    TestAudioOutputIntegration();
    TestAudioVideoLoop();
    TestAudioVideoLoopOutput();
    TestAudioOutputNaturalEnd();
    TestAudioOutputRestart();
    TestAudioOutputLoop();
    TestLongLoopOutput();
    TestSeekWhilePausedOutput();
    TestExternalBufferLoop();
    TestLongQueue();
    TestSyncTiming();

    if (g_failures == 0) {
        std::printf("ALL VIDEO TESTS PASSED\n");
        return 0;
    }
    std::printf("%d VIDEO TEST(S) FAILED\n", g_failures);
    return 1;
}
