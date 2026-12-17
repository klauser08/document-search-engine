#pragma once
#include "LRUCache.h"
#include "RateLimiter.h"
#include "SearchEngine.h"
#include "ThreadPool.h"
#include <array>
#include <deque>
struct Response
{
    Status status;
    Results results{};
    bool hit = false;
    double wait = 0, execution = 0, end = 0;
};
struct Metrics
{
    std::array<size_t, 6> counts{};
    size_t hits = 0, misses = 0, workers = 0, depth = 0;
    double qps = 0, avg = 0, p50 = 0, p95 = 0, p99 = 0, wait = 0, execution = 0;
};
class SearchService
{
    using Clock = std::chrono::steady_clock;
    const SearchEngine engine;
    RateLimiter limiter;
    Cache<Results> cache;
    bool enabled;
    std::mutex lock;
    Metrics metrics;
    Clock::time_point start = Clock::now();
    std::deque<double> samples;
    ThreadPool pool; // destroyed first while task dependencies are alive
    Response record(Response r, Clock::time_point arrival);

  public:
    SearchService(SearchEngine index, size_t workers = 4, size_t queue = 128, int capacity = 64,
                  Algorithm algorithm = Algorithm::TOKEN_BUCKET, int burst = 100, double rate = 10);
    std::future<Response> submit(const std::string &user, const std::string &text, int k = 5,
                                 Mode mode = Mode::Any, Rank rank = Rank::BM25);
    Metrics snapshot();
    void shutdown()
    {
        pool.shutdown();
    }
};
