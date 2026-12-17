#include "SearchService.h"
#include <iostream>
#include <numeric>
using namespace std;
int main(int argc, char **argv)
{
    SearchEngine engine;
    if (!engine.loadDocuments("documents.txt"))
    {
        cout << "Error: could not open documents.txt\n";
        return 1;
    }
    cout << "Loaded " << engine.documentCount() << " documents. next / exit / stats / all / any\n";
    int k = 3;
    if (argc > 1)
    {
        try
        {
            size_t used;
            k = stoi(argv[1], &used);
            if (used != string(argv[1]).size() || k < 1 || k > 1000)
                return 2;
        }
        catch (...)
        {
            return 2;
        }
    }
    Mode mode = Mode::Any;
    for (int stage = 0; stage < 4; ++stage)
    {
        auto algo = stage == 1   ? Algorithm::LEAKY_BUCKET
                    : stage == 2 ? Algorithm::FIXED_WINDOW
                                 : Algorithm::TOKEN_BUCKET;
        cout << array<const char *, 4>{"Token Bucket", "Leaky Bucket", "Fixed Window",
                                       "Demo complete. Token Bucket"}[stage]
             << endl;
        SearchService service(engine, 2, 32, 5, algo, 3, stage == 2 ? 5 : 1);
        string query;
        while (true)
        {
            cout << "Enter query: ";
            if (!getline(cin, query) || query == "exit")
            {
                cout << "Goodbye!\n";
                return 0;
            }
            if (query == "next" && stage < 3)
                break;
            if (query.empty())
                continue;
            if (query == "all" || query == "any")
            {
                mode = query == "all" ? Mode::All : Mode::Any;
                continue;
            }
            if (query == "stats")
            {
                auto m = service.snapshot();
                cout << "total " << accumulate(m.counts.begin(), m.counts.end(), size_t{}) << " ok "
                     << m.counts[0] << " invalid " << m.counts[1] << " limited " << m.counts[2]
                     << " full " << m.counts[3] << " stopped " << m.counts[4] << " failed "
                     << m.counts[5] << " workers " << m.workers << " depth " << m.depth
                     << " hits/misses " << m.hits << "/" << m.misses << " hit% "
                     << 100. * m.hits / max(size_t(1), m.hits + m.misses) << " QPS " << m.qps
                     << " us wait/exec/avg/p50/p95/p99 " << m.wait << " " << m.execution << " " << m.avg
                     << " " << m.p50 << " " << m.p95 << " " << m.p99 << endl;
                continue;
            }
            auto r = service.submit("user1", query, k, mode).get();
            if (r.status != Status::Ok)
            {
                cout << array<const char *, 6>{"",           "invalid query", "rate limit hit",
                                               "queue full", "stopped",       "internal failure"}[size_t(
                            r.status)]
                     << endl;
                continue;
            }
            cout << (r.hit ? "[CACHE HIT]" : "[CACHE MISS]") << endl;
            if (r.results.empty())
                cout << "No relevant document found.\n";
            for (auto &hit : r.results)
                cout << hit.id << " " << hit.score << " " << hit.text << endl;
        }
    }
}
