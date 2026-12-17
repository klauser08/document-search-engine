#include "SearchService.h"
using namespace std;
using Timer = chrono::steady_clock;
static double elapsed(Timer::time_point start)
{
    return chrono::duration<double, micro>(Timer::now() - start).count();
}
SearchService::SearchService(SearchEngine index, size_t workers, size_t queue, int capacity,
                             Algorithm algorithm, int burst, double rate)
    : engine(move(index)), limiter(algorithm, burst, rate), cache(capacity == 0 ? 1 : capacity),
      enabled(capacity != 0), pool(workers, queue)
{
    metrics.workers = workers;
}
Response SearchService::record(Response r, Clock::time_point arrival)
{
    lock_guard<mutex> guard(lock);
    r.end = elapsed(arrival);
    if (r.status == Status::Ok)
    {
        samples.push_back(r.end);
        if (samples.size() > 4096)
            samples.pop_front();
        metrics.avg += r.end;
        metrics.wait += r.wait;
        metrics.execution += r.execution;
    }
    ++metrics.counts[size_t(r.status)];
    return r;
}
future<Response> SearchService::submit(const string &user, const string &text, int k, Mode mode,
                                       Rank rank)
{
    auto arrival = Timer::now();
    auto reject = [&](Status status) {
        promise<Response> p;
        p.set_value(record({status}, arrival));
        return p.get_future();
    };
    if (user.empty() || user.size() > 128 || text.size() > 4096)
        return reject(Status::Invalid);
    Query q;
    try
    {
        q = engine.parse(text, k, mode, rank);
    }
    catch (const invalid_argument &)
    {
        return reject(Status::Invalid);
    }
    if (q.terms.empty())
        return reject(Status::Invalid);
    if (!limiter.allowRequest(user))
        return reject(Status::Limited);
    auto queued = Timer::now();
    auto pending = pool.submit([this, q = move(q), arrival, queued] {
        auto begin = Timer::now();
        Response r{Status::Ok};
        r.wait = chrono::duration<double, micro>(begin - queued).count();
        try
        {
            string key;
            if (enabled)
            {
                key = q.key();
                r.hit = cache.get(key, r.results);
            }
            if (!r.hit)
            {
                r.results = engine.ranked(q);
                if (enabled)
                    cache.put(key, r.results);
            }
        }
        catch (...)
        {
            r.status = Status::Failed;
        }
        r.execution = elapsed(begin);
        return record(move(r), arrival);
    });
    if (pending.first != Status::Ok)
        return reject(pending.first);
    return move(pending.second);
}
Metrics SearchService::snapshot()
{
    Metrics m;
    vector<double> window;
    {
        lock_guard<mutex> guard(lock);
        m = metrics;
        window.assign(samples.begin(), samples.end());
    }
    tie(m.hits, m.misses) = cache.stats();
    m.depth = pool.depth();
    if (!window.empty())
    {
        sort(window.begin(), window.end());
        auto percentile = [&](size_t p) { return window[(window.size() * p - 1) / 100]; };
        m.p50 = percentile(50);
        m.p95 = percentile(95);
        m.p99 = percentile(99);
        m.avg /= m.counts[0];
        m.wait /= m.counts[0];
        m.execution /= m.counts[0];
        m.qps = m.counts[0] * 1e6 / max(1., elapsed(start));
    }
    return m;
}
