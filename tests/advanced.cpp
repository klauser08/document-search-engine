#include "SearchEngine.h"
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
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

    SearchEngine normalized;
    normalized.add("cat x x x");
    normalized.add("cat");
    auto pair = normalized.ranked(normalized.parse("cat"));
    assert(pair.size() == 2 && pair.front().id == 1);
    // N = df = 2, avg length = 2.5, short document norm = 0.55.
    assert(abs(pair.front().score - log(1.2) * 2.2 / 1.66) < 1e-12);
    invalid([] { SearchEngine bad(NAN, 0.75); });
    invalid([] { SearchEngine bad(1.2, INFINITY); });
    invalid([&] { e.parse("a", 1001); });
    SearchEngine x, y;
    auto path = (filesystem::temp_directory_path() /
                 ("dse-" + to_string(chrono::steady_clock::now().time_since_epoch().count())))
                    .string();
    assert(!y.restore(path) && x.save(path) && y.restore(path) && y.documentCount() == 0);
    x.add("a,b a a");
    x.add("b x a");
    x.add("a c");
    x.add("b");
    assert(x.save(path) && y.restore(path));
    for (string text : {"\"a b\"", "\"a a\"", "\"b a\" c", "a b", "\"a a a\"", "a unknown"})
    {
        for (auto mode : {Mode::All, Mode::Any})
        {
            auto q = x.parse(text, 5, mode);
            assert(x.ranked(q) == y.ranked(q, true));
        }
    }
    assert(x.ranked(x.parse("\"a b\"")).size() == 1);
    assert(x.ranked(x.parse("\"a a\"")).size() == 1);
    assert(x.ranked(x.parse("\"a a a\"")).empty());
    assert(x.ranked(x.parse("a b", 5, Mode::All)).size() == 2);
    assert(x.ranked(x.parse("a unknown", 5, Mode::All)).empty());
    assert(x.ranked(x.parse("\"b a\" c")).size() == 2);
    assert(x.ranked(x.parse("\"b a\" c", 5, Mode::All)).empty());
    invalid([&] { x.parse("\"a"); });
    invalid([&] { x.parse("\"!\""); });
    ifstream input(path, ios::binary);
    string bytes((istreambuf_iterator<char>(input)), {});
    input.close();
    auto reject = [&](string data) {
        ofstream(path, ios::binary).write(data.data(), data.size());
        assert(!y.restore(path) && y.documentCount() == 4);
    };
    reject(bytes.substr(0, bytes.size() - 1));
    bytes[12] ^= 1;
    reject(bytes);
    bytes[12] ^= 1;
    bytes[4] = 2;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < bytes.size() - 4; ++i)
        hash = (hash ^ (unsigned char)bytes[i]) * 16777619u;
    for (int i = 0; i < 4; ++i)
        bytes[bytes.size() - 4 + i] = char(hash >> (8 * i));
    reject(bytes);
    filesystem::remove(path);
}
