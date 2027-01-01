// A few threads for what a frame can do side by side (the soldiers' skinning).
#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace obf {

// run(n, f) calls f(0) to f(n - 1), each once, on these threads and the caller's, and returns when all are done.
// f must not throw, and two calls must not write the same thing.
class Workers {
public:
    Workers() {
        for (unsigned k = std::min(4u, std::max(1u, std::thread::hardware_concurrency())) - 1; k > 0; --k)
            threads_.emplace_back([this] {
                uint64_t seen = 0;
                std::unique_lock<std::mutex> l(m_);
                for (;;) {
                    wake_.wait(l, [&] { return quit_ || round_ != seen; });
                    if (quit_) return;
                    seen = round_;
                    l.unlock(), work(), l.lock();
                    if (--busy_ == 0) done_.notify_one();
                }
            });
    }
    ~Workers() {
        { std::lock_guard<std::mutex> l(m_); quit_ = true; }
        wake_.notify_all();
        for (std::thread& t : threads_) t.join();
    }
    void run(size_t n, const std::function<void(size_t)>& f) {
        if (n == 0) return;
        { std::lock_guard<std::mutex> l(m_); f_ = &f, n_ = n, next_ = 0, busy_ = threads_.size(), ++round_; }
        wake_.notify_all();
        work();
        std::unique_lock<std::mutex> l(m_);
        done_.wait(l, [&] { return busy_ == 0; });
    }

private:
    void work() { for (size_t i; (i = next_.fetch_add(1)) < n_;) (*f_)(i); }
    std::vector<std::thread> threads_;
    std::mutex m_;
    std::condition_variable wake_, done_;
    const std::function<void(size_t)>* f_ = nullptr;
    size_t n_ = 0, busy_ = 0;
    std::atomic<size_t> next_{0};
    uint64_t round_ = 0;
    bool quit_ = false;
};

}  // namespace obf
