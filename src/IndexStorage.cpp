#include "SearchEngine.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
using namespace std;
namespace
{
constexpr size_t maxBytes = 256u << 20;
uint32_t checksum(const string &bytes)
{
    uint32_t h = 2166136261u;
    for (unsigned char c : bytes)
        h = (h ^ c) * 16777619u;
    return h;
}
void require(bool ok)
{
    if (!ok)
        throw runtime_error("invalid index");
}
struct Reader
{
    const string &data;
    size_t offset = 0;
    uint32_t number()
    {
        require(data.size() - offset >= 4);
        uint32_t n = 0;
        for (int i = 0; i < 4; ++i)
            n |= uint32_t((unsigned char)data[offset++]) << (8 * i);
        return n;
    }
    string text()
    {
        auto n = number();
        require(n && n <= data.size() - offset);
        auto result = data.substr(offset, n);
        offset += n;
        return result;
    }
};
} // namespace
bool SearchEngine::save(const string &path) const
{
    auto temp = path + ".tmp." + to_string(chrono::steady_clock::now().time_since_epoch().count());
    try
    {
        string bytes = "DSEI";
        auto number = [&](size_t value) {
            require(value <= UINT32_MAX && bytes.size() + 4 <= maxBytes);
            for (int i = 0; i < 4; ++i)
                bytes += char((value >> (8 * i)) & 255);
        };
        auto text = [&](const string &s) {
            number(s.size());
            require(s.size() <= maxBytes - bytes.size());
            bytes += s;
        };
        number(1);
        number(documents.size());
        for (size_t i = 0; i < documents.size(); ++i)
        {
            text(documents[i]);
            number(lengths[i]);
        }
        number(invertedIndex.size());
        for (auto &[term, list] : invertedIndex)
        {
            text(term);
            number(list.size());
            for (auto &p : list)
            {
                number(p.id);
                number(p.positions.size());
                for (auto pos : p.positions)
                    number(pos);
            }
        }
        number(checksum(bytes));
        ofstream file(temp, ios::binary);
        file.write(bytes.data(), bytes.size());
        file.close();
        require(bool(file));
        filesystem::rename(temp, path);
        return true;
    }
    catch (const exception &)
    {
        error_code ec;
        filesystem::remove(temp, ec);
        return false;
    }
}
bool SearchEngine::restore(const string &path)
{
    try
    {
        ifstream file(path, ios::binary | ios::ate);
        auto size = file.tellg();
        require(size >= 20 && size <= streamoff(maxBytes));
        string data(size_t(size), '\0');
        file.seekg(0);
        require(bool(file.read(data.data(), size)));
        Reader r{data, data.size() - 4};
        auto expected = r.number();
        data.resize(data.size() - 4);
        require(data.compare(0, 4, "DSEI") == 0 && checksum(data) == expected);
        r.offset = 4;
        require(r.number() == 1);
        SearchEngine next(k1, b);
        auto count = r.number();
        require(count <= data.size() / 9);
        vector<size_t> starts;
        for (uint32_t i = 0; i < count; ++i)
        {
            next.documents.push_back(r.text());
            auto len = r.number();
            require(len && len <= next.documents.back().size());
            starts.push_back(next.total);
            next.total += len;
            next.lengths.push_back(len);
        }
        require(next.total <= (data.size() - r.offset) / 4);
        vector<bool> seen(next.total);
        auto vocab = r.number();
        require(vocab <= next.total);
        size_t positions = 0;
        for (uint32_t i = 0; i < vocab; ++i)
        {
            auto term = r.text();
            auto n = r.number();
            require(n && n <= count &&
                    term.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") == string::npos);
            auto &list = next.invertedIndex[term];
            require(list.empty());
            for (uint32_t j = 0; j < n; ++j)
            {
                auto id = r.number(), tf = r.number();
                require(id < count && tf && tf <= next.lengths[id] && (!j || id > list.back().id));
                list.push_back({id, {}});
                auto &values = list.back().positions;
                for (uint32_t k = 0; k < tf; ++k)
                {
                    auto pos = r.number();
                    require(pos < next.lengths[id] && (!k || pos > values.back()) &&
                            !seen[starts[id] + pos]);
                    seen[starts[id] + pos] = true;
                    values.push_back(pos);
                    ++positions;
                }
            }
        }
        require(positions == next.total && r.offset == data.size());
        *this = move(next);
        return true;
    }
    catch (const exception &)
    {
        return false;
    }
}
