#pragma once

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace Griddy
{

/**
 * Lightweight worker pool initialized in GlobalSetup and torn down in GlobalSetdown
 * (outside Windows DLL loader lock). Supports safe reentrant/nested ParallelFor calls
 * without deadlock by helping execute work on the calling thread.
 */
class ThreadPool
{
public:
    static ThreadPool& Instance()
    {
        static ThreadPool pool;
        return pool;
    }

    void Initialize()
    {
        std::lock_guard<std::mutex> lock(mInitMutex);
        if (!mWorkers.empty())
        {
            return;
        }

        const unsigned hw = std::thread::hardware_concurrency();
        const unsigned count = std::max(1u, hw == 0 ? 4u : hw);
        const unsigned workerCount = (count > 1) ? (count - 1) : 0;

        mStopping.store(false, std::memory_order_release);
        for (unsigned i = 0; i < workerCount; ++i)
        {
            mWorkers.emplace_back([this]() { WorkerLoop(); });
        }
    }

    void Shutdown()
    {
        {
            std::lock_guard<std::mutex> lock(mInitMutex);
            if (mWorkers.empty())
            {
                return;
            }
            {
                std::lock_guard<std::mutex> qLock(mQueueMutex);
                mStopping.store(true, std::memory_order_release);
            }
            mQueueCV.notify_all();
            for (auto& w : mWorkers)
            {
                if (w.joinable())
                {
                    w.join();
                }
            }
            mWorkers.clear();
        }
    }

    template <typename Fn>
    void ParallelFor(int count, int minChunkWork, Fn&& fn)
    {
        if (count <= 0)
        {
            return;
        }

        const int totalThreads = static_cast<int>(mWorkers.size()) + 1;
        if (totalThreads <= 1 || count < minChunkWork)
        {
            fn(0, count);
            return;
        }

        const int numTasks = std::min(count, totalThreads * 2);
        const int chunkSize = (count + numTasks - 1) / numTasks;

        std::atomic<int> remaining{numTasks - 1};
        std::mutex doneMutex;
        std::condition_variable doneCV;

        {
            std::lock_guard<std::mutex> qLock(mQueueMutex);
            for (int t = 1; t < numTasks; ++t)
            {
                const int begin = t * chunkSize;
                const int end = std::min(count, begin + chunkSize);
                if (begin >= end)
                {
                    remaining.fetch_sub(1, std::memory_order_acq_rel);
                    continue;
                }
                mTasks.push([&fn, begin, end, &remaining, &doneMutex, &doneCV]() {
                    fn(begin, end);
                    if (remaining.fetch_sub(1, std::memory_order_acq_rel) == 1)
                    {
                        std::lock_guard<std::mutex> dLock(doneMutex);
                        doneCV.notify_one();
                    }
                });
            }
        }
        mQueueCV.notify_all();

        // Calling thread executes chunk 0
        fn(0, std::min(count, chunkSize));

        // Help drain queue while waiting so nested ParallelFor calls never deadlock
        while (remaining.load(std::memory_order_acquire) > 0)
        {
            std::function<void()> task;
            {
                std::lock_guard<std::mutex> qLock(mQueueMutex);
                if (!mTasks.empty())
                {
                    task = std::move(mTasks.front());
                    mTasks.pop();
                }
            }
            if (task)
            {
                task();
            }
            else
            {
                std::unique_lock<std::mutex> dLock(doneMutex);
                doneCV.wait_for(dLock, std::chrono::microseconds(100), [&]() {
                    return remaining.load(std::memory_order_acquire) <= 0;
                });
            }
        }
    }

private:
    ThreadPool() = default;
    ~ThreadPool() { Shutdown(); }

    void WorkerLoop()
    {
        for (;;)
        {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(mQueueMutex);
                mQueueCV.wait(lock, [this]() {
                    return mStopping.load(std::memory_order_acquire) || !mTasks.empty();
                });
                if (mStopping.load(std::memory_order_acquire) && mTasks.empty())
                {
                    return;
                }
                task = std::move(mTasks.front());
                mTasks.pop();
            }
            if (task)
            {
                task();
            }
        }
    }

    std::mutex mInitMutex;
    std::vector<std::thread> mWorkers;
    std::mutex mQueueMutex;
    std::condition_variable mQueueCV;
    std::queue<std::function<void()>> mTasks;
    std::atomic<bool> mStopping{false};
};

} // namespace Griddy
