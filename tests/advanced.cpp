#include "SearchEngine.h"
#include <cassert>
#include <cmath>
#include <stdexcept>
using namespace std;
template <class F> void invalid(F f)
{
    try
    {
        f();
    }
    catch (const invalid_argument &)
    {
        return;
    }
    throw runtime_error("expected invalid argument");
}
int main()
{
    SearchEngine e;
    assert(e.ranked(e.parse("a")).empty());
    e.add("!!!");
    e.add("A a\r");
    e.add("b 123");
    e.add("a a");
    assert(e.documentCount() == 3 && e.average() == 2);
    assert(e.postings("a").at(1).id == 2 && e.postings("a")[0].positions.at(1) == 1);
    assert(e.search("123").first == "b 123");
    auto r = e.ranked(e.parse("a A", 10));
    assert(r.size() == 2 && r[0].id == 0 && r[1].id == 2 && r[0].text == "A a");
    assert(abs(r[0].score - log(1.6) * 1.375) < 1e-12);
    assert(e.ranked(e.parse("missing")).empty() && e.ranked(e.parse("")).empty());
    invalid([] { SearchEngine bad(0); });
    invalid([] { SearchEngine bad(1, 1.2); });
    invalid([&] { e.parse("a", -1); });
    invalid([&] { e.parse("a", 0); });
    for (int i = 0; i < 200; ++i)
        e.add(i % 3 ? "a b c" : "b b");
    for (int k : {1, 2, 10, 100, 500})
    {
        auto q = e.parse("a b", k);
        assert(e.ranked(q) == e.ranked(q, true));
    }
}
