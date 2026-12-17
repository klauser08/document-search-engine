#include "SearchService.h"
#include <iostream>
#include <numeric>
using namespace std;

namespace
{
void usage(ostream &out)
{
    out << "Usage: search_engine [K] [--file PATH] [--all] [--query TEXT]\n"
           "  K             Return 1 to 1000 results (default 3).\n"
           "  --file PATH   Read one document per line (default documents.txt).\n"
           "  --all         Require every clause (default any).\n"
           "  --query TEXT  Search once and exit. Quote phrases inside TEXT.\n"
           "Without --query, start the interactive rate limiter demo.\n";
}
void printResults(const Results &results)
{
    if (results.empty())
        cout << "No relevant document found.\n";
    for (const auto &hit : results)
        cout << hit.id << " " << hit.score << " " << hit.text << '\n';
}
} // namespace
int main(int argc, char **argv)
{
    string path = "documents.txt", text;
    bool once = false, hasK = false, hasFile = false;
    int k = 3;
    Mode mode = Mode::Any;
    for (int i = 1; i < argc; ++i)
    {
        string arg = argv[i];
        if (arg == "--help")
        {
            usage(cout);
            return 0;
        }
        if (arg == "--all")
        {
            mode = Mode::All;
            continue;
        }
        if (arg == "--query" && !once && i + 1 < argc)
        {
            once = true;
            text = argv[++i];
            continue;
        }
        if (arg == "--file" && !hasFile && i + 1 < argc)
        {
            hasFile = true;
            path = argv[++i];
            continue;
        }
        if (!hasK && !arg.empty() && arg.size() <= 4 &&
            arg.find_first_not_of("0123456789") == string::npos)
        {
            k = stoi(arg);
            hasK = true;
            if (k >= 1 && k <= 1000)
                continue;
        }
        usage(cerr);
        return 2;
    }
    SearchEngine engine;
    if (!engine.loadDocuments(path))
    {
        cout << "Error: could not open " << path << "\n";
        return 1;
    }
    if (once)
    {
        SearchService service(move(engine), 1, 1, 0);
        auto response = service.submit("cli", text, k, mode).get();
        if (response.status == Status::Invalid)
        {
            cerr << "Invalid query. Check terms, phrase quotes and the 4096-byte limit.\n";
            return 2;
        }
        if (response.status != Status::Ok)
        {
            cerr << "Search failed.\n";
            return 1;
        }
        printResults(response.results);
        return 0;
    }
    cout << "Loaded " << engine.documentCount() << " documents. next / exit / stats / all / any\n";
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
            printResults(r.results);
        }
    }
}
