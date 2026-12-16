#pragma once
// A small fixed pool of worker threads for the session analysis (hub thread only, never the audio thread).
// parallelFor (n, fn) runs fn (i, worker) for i in [0, n) spread over the workers plus the calling thread,
// and returns when all are done. `worker` (0..threads()-1) indexes per-thread scratch buffers.
// Each index is handled by exactly one thread, so anything an index owns is written by one thread only:
// results don't depend on the number of threads.

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace sa
{

class WorkerPool
{
public:
    explicit WorkerPool (int extraThreads = defaultExtra())
    {
        for (int t = 0; t < extraThreads; ++t)
            workers.emplace_back ([this, t] { loop (t + 1); });
    }
    ~WorkerPool()
    {
        { std::lock_guard<std::mutex> lk (mtx); quit = true; }
        cv.notify_all();
        for (auto& w : workers) w.join();
    }
    WorkerPool (const WorkerPool&) = delete;
    WorkerPool& operator= (const WorkerPool&) = delete;

    int threads() const { return (int) workers.size() + 1; }

    // leave a couple of cores for the DAW's audio threads; at most 8 helpers
    static int defaultExtra()
    {
       #ifdef SA_POOL_EXTRA
        return SA_POOL_EXTRA;   // tests: force a number of helper threads
       #endif
        const int hw = (int) std::thread::hardware_concurrency();
        return std::clamp (hw - 2, 0, 8);
    }

    void parallelFor (int n, const std::function<void (int, int)>& fn)
    {
        if (n <= 0) return;
        if (workers.empty() || n == 1) { for (int i = 0; i < n; ++i) fn (i, 0); return; }
        {
            std::lock_guard<std::mutex> lk (mtx);
            job = &fn; count = n; next.store (0); active = (int) workers.size(); ++generation;
        }
        cv.notify_all();
        run (0);
        std::unique_lock<std::mutex> lk (mtx);
        doneCv.wait (lk, [this] { return active == 0; });
        job = nullptr;
    }

private:
    void run (int worker)
    {
        for (int i = next.fetch_add (1); i < count; i = next.fetch_add (1)) (*job) (i, worker);
    }
    void loop (int worker)
    {
        long long seen = 0;
        for (;;)
        {
            {
                std::unique_lock<std::mutex> lk (mtx);
                cv.wait (lk, [&] { return quit || generation != seen; });
                if (quit) return;
                seen = generation;
            }
            run (worker);
            {
                std::lock_guard<std::mutex> lk (mtx);
                if (--active == 0) doneCv.notify_all();
            }
        }
    }

    std::vector<std::thread> workers;
    std::mutex mtx;
    std::condition_variable cv, doneCv;
    const std::function<void (int, int)>* job = nullptr;
    int count = 0, active = 0;
    std::atomic<int> next { 0 };
    long long generation = 0;
    bool quit = false;
};

} // namespace sa
