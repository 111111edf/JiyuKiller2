// hook_guard.hpp
#pragma once
#include <atomic>
#include <thread>
#include <utility>

namespace hookrt {

    class Lifecycle {
    public:
        static Lifecycle& get() noexcept {
            static Lifecycle inst;
            return inst;
        }

        // ===== Hook 入口使用：RAII 门卫 =====
        // 全程（包括 fallback 调用 original）都在计数内，
        // 这样即使走 fallback 路径，unload 也不会在调用中途 FreeLibrary。
        class Guard {
        public:
            Guard() noexcept {
                in_flight_.fetch_add(1, std::memory_order_seq_cst);
                active_ = loaded_.load(std::memory_order_seq_cst);
            }
            ~Guard() {
                in_flight_.fetch_sub(1, std::memory_order_seq_cst);
            }
            Guard(const Guard&) = delete;
            Guard& operator=(const Guard&) = delete;

            // true  = DLL 已加载，可以执行业务逻辑
            // false = 正在卸载 / 尚未安装，请走 fallback
            bool active() const noexcept { return active_; }

        private:
            bool active_ = false;
        };

        static bool isLoaded() noexcept {
            return loaded_.load(std::memory_order_seq_cst);
        }

        // 安装完成后调用一次
        static void markLoaded() noexcept {
            loaded_.store(true, std::memory_order_seq_cst);
        }

        // 卸载前调用；返回后保证没有任何 hook 正在执行
        // 注意：应先取消 detour（不再有新调用进入），再调用本函数。
        static void disableAndDrain() noexcept {
            loaded_.store(false, std::memory_order_seq_cst);
            while (in_flight_.load(std::memory_order_seq_cst) != 0) {
                std::this_thread::yield();     // 或 Sleep(1)，视延迟要求
            }
        }

    private:
        Lifecycle() = default;
        static inline std::atomic<bool> loaded_{ false };
        static inline std::atomic<int>  in_flight_{ 0 };
    };

} // namespace hookrt