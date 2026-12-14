#pragma once
#include <mutex>
#include <thread>
#include <functional>
// 线程时钟
class ThreadTimer {
public:
    ThreadTimer(std::function<void()> callback, int arg_interval = 5, bool arg_pause = true);
    ~ThreadTimer();
    void pause();
    void resume();
    void setWorkStatus(bool val);
    /// 立即唤醒工作线程执行一次回调，并重置下一次周期等待（用于防抖动后的主动刷新）
    void trigger();
    bool stop;
    bool paused;   // true = 暂停，false = 运行
private:
    std::function<void()> m_Callback;
    std::thread worker;
    mutable std::mutex mutex;
    std::condition_variable cv;
    std::chrono::milliseconds interval;
    std::chrono::steady_clock::time_point next = std::chrono::steady_clock::now();
    bool triggered = false;
    void Loop();
};