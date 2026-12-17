#include "SearchService.h"
#include <atomic>
#include <iostream>
using namespace std;
using Timer = chrono::steady_clock;
template <class F> void measure(string label, int trial, int reps, int threads, F f)
{
    promise<void> gate;
    auto signal = gate.get_future().share();
    vector<future<size_t>> work;
    atomic<int> ready{0};
    for (int i = 0; i < threads; ++i)
        work.push_back(async(launch::async, [&] {
            ++ready;
            signal.wait();
            size_t sum = 0;
            for (int j = 0; j < reps; ++j)
                sum += f(j);
            return sum;
        }));
    while (ready != threads)
        this_thread::yield();
    auto begin = Timer::now();
    gate.set_value();
    size_t sum = 0;
    for (auto &w : work)
        sum += w.get();
    cout << label << "," << trial << "," << threads << "," << reps << ","
         << chrono::duration<double, micro>(Timer::now() - begin).count() / reps / threads << "," << sum
         << "\n";
}
int main()
{
    SearchEngine e;
    for (int i = 0; i < 10000; ++i)
        e.add("common word id" + to_string(i));
    auto &list = e.postings("common");
    auto result = e.ranked(e.parse("common"));
    Cache<Results> cache(5);
    cache.put("common", result);
    RateLimiter limiter(Algorithm::TOKEN_BUCKET, 10000000, 1);
    ThreadPool pool(1, 32);
    cout << "operation,trial,threads,reps_per_thread,wall_us_per_op,check\n";
    for (int t = 0; t <= 5; ++t)
    {
        measure("tokenize", t, 20000, 1,
                [](int) { return SearchEngine::tokenize("Common, word id1").size(); });
        measure("lookup", t, 20000, 1, [&](int) { return e.postings("common").size(); });
        measure("iterate", t, 500, 1, [&](int) {
            size_t n = 0;
            for (auto &p : list)
                n += p.positions.size();
            return n;
        });
        for (int j = 0; j < 2; ++j)
        {
            bool reserve = (j + t) % 2;
            measure(reserve ? "reserve" : "grow", t, 80, 1, [&](int) {
                unordered_map<uint32_t, double> scores;
                if (reserve)
                    scores.reserve(list.size());
                for (auto &p : list)
                    scores[p.id] += p.positions.size();
                return scores.size();
            });
        }
        measure("copy", t, 20000, 1, [&](int) {
            auto copy = result;
            return copy.size();
        });
        for (int threads : {1, 8})
        {
            measure("cache", t, 10000, threads, [&](int) {
                Results r;
                return cache.get("common", r);
            });
            measure("limiter", t, 10000, threads, [&](int) { return limiter.allowRequest("u"); });
        }
        measure("dispatch", t, 1000, 1, [&](int) { return pool.submit([] { return 1; }).second.get(); });
    }
}
