// A fixed pool that runs one parallel loop at a time: body(worker, k) for every k, the calling thread being worker 0.
#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace sbr {

class Workers {
public:
    explicit Workers(int threads) {
        for (int w = 1; w < threads; w++) helpers_.emplace_back([this, w] { loop(w); });
    }
    ~Workers() {
        {
            std::lock_guard<std::mutex> l(m_);
            stop_ = true;
            gen_++;
        }
        cv_.notify_all();
        for (auto& t : helpers_) t.join();
    }
    Workers(const Workers&) = delete;

    int threads() const { return int(helpers_.size()) + 1; }

    void run(int count, const std::function<void(int, int)>& body) {
        if (helpers_.empty() || count <= 1) {
            for (int k = 0; k < count; k++) body(0, k);
            return;
        }
        {
            std::lock_guard<std::mutex> l(m_);
            body_ = &body;
            count_ = count;
            next_.store(0);
            busy_ = int(helpers_.size());
            gen_++;
        }
        cv_.notify_all();
        work(0);
        std::unique_lock<std::mutex> l(m_);
        done_.wait(l, [this] { return busy_ == 0; });
        body_ = nullptr;
    }

private:
    void work(int w) {
        for (;;) {
            int k = next_.fetch_add(1);
            if (k >= count_) break;
            (*body_)(w, k);
        }
    }
    void loop(int w) {
        long seen = 0;
        for (;;) {
            {
                std::unique_lock<std::mutex> l(m_);
                cv_.wait(l, [&] { return gen_ != seen; });
                seen = gen_;
                if (stop_) return;
            }
            work(w);
            std::lock_guard<std::mutex> l(m_);
            if (--busy_ == 0) done_.notify_one();
        }
    }

    std::vector<std::thread> helpers_;
    std::mutex m_;
    std::condition_variable cv_, done_;
    const std::function<void(int, int)>* body_ = nullptr;
    int count_ = 0;
    std::atomic<int> next_{0};
    int busy_ = 0;
    long gen_ = 0;
    bool stop_ = false;
};

}  // namespace sbr
