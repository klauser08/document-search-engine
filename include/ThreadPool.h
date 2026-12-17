#pragma once
#include <condition_variable>
#include <future>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

enum class Status
{
    Ok,
    Invalid,
    Limited,
    Full,
    Stopped,
    Failed
};
class ThreadPool
{
    std::mutex lock, joining;
    std::condition_variable ready;
    std::queue<std::packaged_task<void()>> jobs;
    std::vector<std::thread> workers;
    size_t capacity;
    bool stopped = false;
    void run()
    {
        for (;;)
        {
            std::packaged_task<void()> job;
            {
                std::unique_lock<std::mutex> guard(lock);
                ready.wait(guard, [this] { return stopped || !jobs.empty(); });
                if (jobs.empty())
                    return;
                job = std::move(jobs.front());
                jobs.pop();
            }
            job();
        }
    }

  public:
    ThreadPool(size_t count, size_t capacity) : capacity(capacity)
    {
        if (!count || !capacity)
            throw std::invalid_argument("empty pool or queue");
        workers.reserve(count);
        try
        {
            while (count--)
                workers.emplace_back([this] { run(); });
        }
        catch (...)
        {
            shutdown();
            throw;
        }
    }
    template <class F> auto submit(F f)
    {
        using T = std::invoke_result_t<F>;
        std::packaged_task<T()> task(std::move(f));
        auto future = task.get_future();
        Status status = Status::Ok;
        {
            std::lock_guard<std::mutex> guard(lock);
            if (stopped)
                status = Status::Stopped;
            else if (jobs.size() >= capacity)
                status = Status::Full;
            else
                jobs.emplace([task = std::move(task)]() mutable { task(); });
        }
        if (status == Status::Ok)
            ready.notify_one();
        return std::make_pair(status, std::move(future));
    }
    size_t depth()
    {
        std::lock_guard<std::mutex> guard(lock);
        return jobs.size();
    }
    void shutdown()
    {
        std::lock_guard<std::mutex> joiningGuard(joining);
        {
            std::lock_guard<std::mutex> guard(lock);
            stopped = true;
        }
        ready.notify_all();
        for (auto &worker : workers)
            if (worker.joinable())
                worker.join();
    }
    ~ThreadPool()
    {
        shutdown();
    }
};
