#include "SearchService.h"
#define SearchEngine OriginalEngine
#include "Legacy.h"
#undef SearchEngine
#include <filesystem>
#include <iostream>
#include <numeric>
#include <random>
using namespace std;
using Timer = chrono::steady_clock;
double us(Timer::time_point start)
{
    return chrono::duration<double, micro>(Timer::now() - start).count();
}
void verify(bool b)
{
    if (!b)
        throw runtime_error("benchmark validation failed");
}
struct Corpus
{
    int n;
    vector<string> docs;
    vector<unordered_set<string>> tokens;
    OriginalEngine original;
    SearchEngine engine;
    string path;
    Corpus(int n) : n(n)
    {
        mt19937 rng(42);
        path = (filesystem::temp_directory_path() /
                ("dsebench-" + to_string(Timer::now().time_since_epoch().count())))
                   .string();
        ofstream file(path);
        for (int i = 0; i < n; ++i)
        {
            string s = "common group" + to_string(i % 50) + " id" + to_string(i);
            for (int j = 0; j < 6; ++j)
                s += " t" + to_string(rng() % 2000);
            docs.push_back(s);
            file << s << '\n';
            auto w = SearchEngine::tokenize(s);
            tokens.emplace_back(w.begin(), w.end());
        }
        file.close();
        verify(original.loadDocuments(path) && engine.loadDocuments(path) &&
               engine.documentCount() == n && engine.save(path + ".idx"));
    }
    ~Corpus()
    {
        error_code ec;
        filesystem::remove(path, ec);
        filesystem::remove(path + ".idx", ec);
    }
    pair<string, int> scan(const string &text) const
    {
        auto w = SearchEngine::tokenize(text);
        unordered_set<string> terms(w.begin(), w.end());
        int best = 0, id = -1;
        for (int i = 0; i < n; ++i)
        {
            int score = 0;
            for (auto &t : terms)
                score += tokens[i].count(t);
            if (score > best)
            {
                best = score;
                id = i;
            }
        }
        return {id < 0 ? "" : docs[id], best};
    }
};
struct Row
{
    int n, trial;
    string workload, method;
    int workers = 0, queue = 0, cache = 0;
    size_t hits = 0, rejected = 0;
    double wait = 0, exec = 0;
    vector<double> times{};
    void print(double wall)
    {
        sort(times.begin(), times.end());
        auto ok = times.size();
        verify(ok > 0);
        auto pct = [&](int p) { return times[(ok * p - 1) / 100]; };
        cout << n << ',' << trial << ',' << workload << ',' << method << ',' << workers << ',' << queue
             << ',' << cache << ',' << ok << ',' << rejected << ',' << hits << ',' << wall << ','
             << ok * 1e6 / wall << ',' << accumulate(times.begin(), times.end(), 0.) / ok << ','
             << pct(50) << ',' << pct(95) << ',' << pct(99) << ',' << wait / ok << ',' << exec / ok
             << '\n';
    }
};
template <class F, class T> void direct(Row row, const Words &queries, const vector<T> &expected, F f)
{
    for (int i = 0; i < 3; ++i)
        verify(f(queries[i]) == expected[i]);
    vector<T> out(queries.size());
    row.times.reserve(out.size());
    auto start = Timer::now();
    for (size_t i = 0; i < out.size(); ++i)
    {
        auto tick = Timer::now();
        out[i] = f(queries[i]);
        row.times.push_back(us(tick));
    }
    double wall = us(start);
    verify(out == expected);
    row.print(wall);
}
void serve(Row row, const Corpus &c, const Words &queries, const vector<Results> &expected)
{
    SearchService service(c.engine, row.workers, row.queue, row.cache, Algorithm::TOKEN_BUCKET, 1000000,
                          1);
    for (int i = 0; i < 16; ++i)
        verify(service.submit("u", queries[i]).get().results == expected[i]);
    vector<future<Response>> pending;
    pending.reserve(queries.size());
    vector<Response> out;
    out.reserve(queries.size());
    auto start = Timer::now();
    for (auto &text : queries)
    {
        pending.push_back(service.submit("u", text));
        if (row.workload == "serial")
            out.push_back(pending.back().get());
    }
    if (out.empty())
        for (auto &f : pending)
            out.push_back(f.get());
    double wall = us(start);
    for (size_t i = 0; i < out.size(); ++i)
    {
        auto &r = out[i];
        if (r.status == Status::Full)
        {
            ++row.rejected;
            continue;
        }
        verify(r.status == Status::Ok && r.results == expected[i]);
        row.times.push_back(r.end);
        row.hits += r.hit;
        row.wait += r.wait;
        row.exec += r.execution;
    }
    verify(!row.rejected || row.workload == "overload");
    row.print(wall);
}
int main()
{
    cout << "docs,trial,workload,method,workers,queue,cache,ok,rejected,hits,wall_us,ops_s,mean_us,p50_"
            "us,p95_us,p99_us,wait_us,exec_us\n";
    for (int n : {1000, 10000, 100000})
    {
        Corpus c(n);
        for (int trial = 1; trial <= 5; ++trial)
        {
            for (int j = 0; j < 2; ++j)
            {
                bool load = (trial + j) % 2;
                SearchEngine fresh;
                auto tick = Timer::now();
                verify(load ? fresh.restore(c.path + ".idx") : fresh.loadDocuments(c.path));
                auto time = us(tick);
                verify(fresh.documentCount() == n && fresh.search("id42") == c.engine.search("id42"));
                Row row{n, trial, "index", load ? "load" : "build"};
                row.times.push_back(time);
                row.print(time);
            }
        }
        for (string workload : {"rare", "popular", "mixed"})
        {
            mt19937 rng(43);
            Words queries;
            vector<pair<string, int>> overlap;
            vector<Results> ranked;
            for (int i = 0; i < (n == 100000 ? 12 : 48); ++i)
            {
                string id = "id" + to_string(rng() % n);
                string term = "t" + to_string(rng() % 2000);
                string q = workload == "rare"      ? id
                           : workload == "popular" ? "common group" + to_string(i % 50)
                                                   : array<string, 4>{id + " " + term, "absent", term,
                                                                      "group3 " + term}[i % 4];
                queries.push_back(q);
                overlap.push_back(c.scan(q));
                ranked.push_back(c.engine.ranked(c.engine.parse(q), true));
            }
            for (int t = 1; t <= 5; ++t)
            {
                for (int j = 0; j < 5; ++j)
                    switch ((j + t) % 5)
                    {
                    case 0:
                        direct({n, t, workload, "scan"}, queries, overlap,
                               [&](auto &q) { return c.scan(q); });
                        break;
                    case 1:
                        direct({n, t, workload, "original"}, queries, overlap,
                               [&](auto &q) { return c.original.search(q); });
                        break;
                    case 2:
                        direct({n, t, workload, "overlap"}, queries, overlap,
                               [&](auto &q) { return c.engine.search(q); });
                        break;
                    case 3:
                        direct({n, t, workload, "heap"}, queries, ranked,
                               [&](auto &q) { return c.engine.ranked(c.engine.parse(q)); });
                        break;
                    case 4:
                        direct({n, t, workload, "sort"}, queries, ranked,
                               [&](auto &q) { return c.engine.ranked(c.engine.parse(q), true); });
                        break;
                    }
            }
            cout.flush();
        }
        if (n != 10000)
            continue;
        for (string workload : {"burst", "hot", "cold", "serial", "overload"})
        {
            mt19937 rng(44);
            Words queries;
            vector<Results> expected;
            for (int i = 0; i < 1024; ++i)
            {
                string q = "group" + to_string(rng() % 50) + " t" + to_string(rng() % 2000);
                if (workload == "hot" && i % 10 != 0)
                    q = "group" + to_string(i % 4);
                if (workload == "overload")
                    q = "common";
                if (workload == "burst" && i % 5 == 0)
                    q = i % 10 ? "absent" : "id42";
                queries.push_back(q);
                expected.push_back(c.engine.ranked(c.engine.parse(q), true));
            }
            for (int t = 1; t <= 5; ++t)
            {
                if (workload == "burst")
                {
                    for (int j = 0; j < 5; ++j)
                        serve({n, t, workload, "service", 1 << ((j + t) % 5), 1024, 0}, c, queries,
                              expected);
                }
                else if (workload == "hot" || workload == "cold")
                {
                    for (int j = 0; j < 3; ++j)
                        serve(
                            {n, t, workload, "service", 1, 1024, array<int, 3>{0, 5, 128}[(j + t) % 3]},
                            c, queries, expected);
                }
                else
                    serve({n, t, workload, "service", 1, workload == "serial" ? 1024 : 8, 0}, c, queries,
                          expected);
            }
            cout.flush();
        }
    }
}
