#include "SearchService.h"
#include <cassert>
using namespace std;
int main()
{
    ThreadPool pool(1, 1);
    promise<void> started, gate;
    auto blocked = pool.submit([&] {
        started.set_value();
        gate.get_future().wait();
    });
    started.get_future().wait();
    auto bad = pool.submit([]() -> int { throw runtime_error("test"); });
    assert(pool.submit([] {}).first == Status::Full);
    gate.set_value();
    pool.shutdown();
    blocked.second.get();
    try
    {
        bad.second.get();
        assert(false);
    }
    catch (const runtime_error &)
    {
    }
    assert(pool.submit([] {}).first == Status::Stopped);
    for (auto algo : {Algorithm::TOKEN_BUCKET, Algorithm::LEAKY_BUCKET, Algorithm::FIXED_WINDOW})
    {
        RateLimiter::Clock::time_point now{};
        RateLimiter limiter(algo, 3, 1, [&] { return now; }, 1);
        LRUCache cache(4);
        vector<future<bool>> calls;
        promise<void> go;
        auto signal = go.get_future().share();
        for (int i = 0; i < 16; i++)
            calls.emplace_back(async(launch::async, [&] {
                signal.wait();
                string s;
                cache.put("a", "x");
                assert(cache.get("a", s) && s == "x");
                return limiter.allowRequest("a");
            }));
        go.set_value();
        int accepted = 0;
        for (auto &f : calls)
            accepted += f.get();
        assert(accepted == 3 && cache.stats().first == 16);
        now -= chrono::seconds(1);
        assert(!limiter.allowRequest("a"));
        assert(limiter.cleanup() == 0 && !limiter.allowRequest("b"));
        now += chrono::seconds(5);
        assert(limiter.cleanup() == 1 && limiter.allowRequest("b"));
    }
    SearchEngine e;
    e.add("one two");
    e.add("two");
    SearchService service(e, 8, 512, 4, Algorithm::TOKEN_BUCKET, 100000, 1);
    assert(service.submit("u", "!!!").get().status == Status::Invalid);
    assert(!service.submit("u", "one").get().hit);
    assert(service.submit("u", "ONE!").get().hit);
    assert(!service.submit("u", "one", 1).get().hit);
    assert(!service.submit("u", "one", 1, Mode::All).get().hit);
    assert(!service.submit("u", "one", 1, Mode::All, Rank::Overlap).get().hit);
    vector<thread> clients;
    for (int i = 0; i < 8; ++i)
        clients.emplace_back([&, i] {
            for (int n = 0; n < 1250; n++)
            {
                auto text = to_string(n % 17) + (i % 2 ? " one" : " two");
                auto r = service.submit("u", text).get();
                assert(r.status == Status::Ok && r.results == e.ranked(e.parse(text)));
            }
        });
    for (auto &t : clients)
        t.join();
    vector<future<Response>> pending;
    for (int i = 0; i < 256; ++i)
        pending.push_back(service.submit("u", "one"));
    service.shutdown();
    for (auto &f : pending)
        assert(f.get().status == Status::Ok);
    assert(service.submit("u", "one").get().status == Status::Stopped);
    assert(service.snapshot().counts[0] == 10261);
    SearchService other(SearchEngine{}, 1, 1, 2, Algorithm::TOKEN_BUCKET, 1, .001);
    assert(other.submit("u", "one").get().results.empty());
    assert(other.submit("u", "one").get().status == Status::Limited);
}
