// Linux-only diagnostic. Build in a fresh process to isolate peak RSS.
#include "SearchEngine.h"
#include <iostream>
#include <random>
#include <sys/resource.h>
using namespace std;
long peak()
{
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0)
        throw runtime_error("getrusage failed");
    return usage.ru_maxrss;
}
int main()
{
    SearchEngine engine;
    mt19937 rng(42);
    cout << "docs,process_peak_KiB\n";
    cout << 0 << "," << peak() << "\n";
    for (int i = 0; i < 100000; ++i)
    {
        string s = "common group" + to_string(i % 50) + " id" + to_string(i);
        for (int j = 0; j < 6; ++j)
            s += " t" + to_string(rng() % 2000);
        engine.add(move(s));
        if (i == 999 || i == 9999 || i == 99999)
            cout << engine.documentCount() << "," << peak() << "\n";
    }
}
