#include "SearchService.h"
#include <iostream>
using namespace std;
int main()
{
    SearchEngine e;
    if (!e.loadDocuments("documents.txt"))
        return 1;
    SearchService service(move(e), 4, 64, 16, Algorithm::TOKEN_BUCKET, 10000, 100);
    vector<future<Response>> requests;
    string query;
    auto drain = [&] {
        for (auto &f : requests)
        {
            auto r = f.get();
            cout << array<const char *,
                          6>{"ok", "invalid", "limited", "full", "stopped", "failed"}[size_t(r.status)]
                 << " " << r.end << " us";
            for (auto &hit : r.results)
                cout << " " << hit.id;
            cout << '\n';
        }
        requests.clear();
    };
    while (getline(cin, query))
    {
        requests.push_back(service.submit("batch", query));
        if (requests.size() == 256)
            drain();
    }
    drain();
}
