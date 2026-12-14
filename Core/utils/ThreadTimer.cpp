#include "Core/utils/ThreadTimer.h"
ThreadTimer::ThreadTimer(std::function<void()> callback, int arg_interval, bool arg_pause)
    : stop(false)
    , paused(false)
    , interval(arg_interval)
    , worker()
    , m_Callback(callback)
{
    worker = std::thread([this]() { Loop(); });
    arg_pause ? pause() : resume();
}
ThreadTimer::~ThreadTimer() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        stop = true;          // 设置停止标志
    }
    cv.notify_all();          // 唤醒线程（无论是定时期待还是暂停等待）
    if (worker.joinable()) worker.join();        // 等待线程真正退出
}

void ThreadTimer::pause() {
    std::lock_guard<std::mutex> lock(mutex);
    paused = true;
    cv.notify_all();
}

void ThreadTimer::resume() {
    std::lock_guard<std::mutex> lock(mutex);
    if (!paused) return;   // 已经处于运行状态
    paused = false;
    cv.notify_one();           // 唤醒等待的线程
}

void ThreadTimer::setWorkStatus(bool val) {
    val ? resume() : pause();
}

void ThreadTimer::trigger() {
    std::lock_guard<std::mutex> lock(mutex);
    triggered = true;
    cv.notify_all();
}

void ThreadTimer::Loop() {
    std::unique_lock<std::mutex> lock(mutex);
    while (!stop) {
        if (paused) if (cv.wait(lock, [this]() { return !paused || stop; }); stop) break;
        if (cv.wait_for(lock, interval, [this]() { return stop || paused || triggered; }); !stop && !paused) {
            triggered = false;
            if (lock.unlock(); m_Callback) m_Callback();
            lock.lock();
        }
    }
}
