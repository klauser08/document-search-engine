#include "SearchEngine.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <fstream>
#include <queue>
#include <stdexcept>
using namespace std;

SearchEngine::SearchEngine(double k, double weight) : k1(k), b(weight)
{
    if (!isfinite(k) || k <= 0 || !isfinite(b) || b < 0 || b > 1)
        throw invalid_argument("invalid BM25 parameters");
}
Words SearchEngine::tokenize(const string &text)
{
    Words words;
    string word;
    for (unsigned char c : text)
    {
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            word += char(c);
        else if (!word.empty())
        {
            words.push_back(word);
            word.clear();
        }
    }
    if (!word.empty())
        words.push_back(move(word));
    return words;
}
void SearchEngine::add(string line)
{
    if (!line.empty() && line.back() == '\r')
        line.pop_back();
    auto words = tokenize(line);
    if (words.empty())
        return;
    if (documents.size() >= INT_MAX || words.size() > UINT32_MAX)
        throw length_error("index too large");
    uint32_t id = documents.size();
    documents.push_back(move(line));
    lengths.push_back(words.size());
    total += words.size();
    for (uint32_t i = 0; i < words.size(); ++i)
    {
        auto &list = invertedIndex[words[i]];
        if (list.empty() || list.back().id != id)
            list.push_back({id, {}});
        list.back().positions.push_back(i);
    }
}
bool SearchEngine::loadDocuments(const string &path)
{
    ifstream file(path);
    if (!file)
        return false;
    SearchEngine next(k1, b);
    string line;
    while (getline(file, line))
        next.add(move(line));
    if (!file.eof() || file.bad())
        return false;
    *this = move(next);
    return true;
}
const vector<Posting> &SearchEngine::postings(const string &term) const
{
    static const vector<Posting> empty;
    auto it = invertedIndex.find(term);
    return it == invertedIndex.end() ? empty : it->second;
}
Query SearchEngine::parse(const string &text, int k, Mode mode, Rank rank)
{
    if (k <= 0 || k > 1000 || (mode != Mode::Any && mode != Mode::All) ||
        (rank != Rank::BM25 && rank != Rank::Overlap))
        throw invalid_argument("invalid search options");
    Query q{{}, {}, mode, rank, k};
    bool quoted = false;
    size_t begin = 0;
    for (size_t i = 0; i <= text.size(); ++i)
    {
        if (i < text.size() && text[i] != '"')
            continue;
        auto words = tokenize(text.substr(begin, i - begin));
        if (quoted && (words.empty() || i == text.size()))
            throw invalid_argument("empty or unmatched phrase");
        if (quoted)
            q.clauses.push_back(words);
        else
            for (auto &word : words)
                q.clauses.push_back({word});
        q.terms.insert(q.terms.end(), words.begin(), words.end());
        quoted = !quoted;
        begin = i + 1;
    }
    sort(q.clauses.begin(), q.clauses.end());
    q.clauses.erase(unique(q.clauses.begin(), q.clauses.end()), q.clauses.end());
    sort(q.terms.begin(), q.terms.end());
    q.terms.erase(unique(q.terms.begin(), q.terms.end()), q.terms.end());

    return q;
}
string Query::key() const
{
    string out = to_string(k) + ":" + to_string(int(mode)) + ":" + to_string(int(rank));
    for (auto &clause : clauses)
    {
        out += '|';
        for (auto &t : clause)
            out += " " + t;
    }
    return out;
}
static vector<uint32_t> matches(const SearchEngine &engine, const Words &clause)
{
    vector<uint32_t> ids;
    if (clause.empty())
        throw invalid_argument("empty clause");
    const auto &first = engine.postings(clause.front());
    for (auto &p : first)
        ids.push_back(p.id);
    for (size_t i = 1; i < clause.size() && !ids.empty(); ++i)
    {
        const auto &list = engine.postings(clause[i]);
        auto it = list.begin();
        ids.erase(remove_if(ids.begin(), ids.end(),
                            [&](uint32_t id) {
                                while (it != list.end() && it->id < id)
                                    ++it;
                                return it == list.end() || it->id != id;
                            }),
                  ids.end());
    }
    if (clause.size() == 1)
        return ids;
    ids.erase(remove_if(ids.begin(), ids.end(),
                        [&](uint32_t id) {
                            vector<const vector<uint32_t> *> positions;
                            for (auto &term : clause)
                            {
                                auto &list = engine.postings(term);
                                positions.push_back(
                                    &lower_bound(list.begin(), list.end(), id, [](auto &p, uint32_t d) {
                                         return p.id < d;
                                     })->positions);
                            }
                            for (auto start : *positions[0])
                            {
                                size_t i = 1;
                                while (
                                    i < positions.size() &&
                                    binary_search(positions[i]->begin(), positions[i]->end(), start + i))
                                    ++i;
                                if (i == positions.size())
                                    return false;
                            }
                            return true;
                        }),
              ids.end());
    return ids;
}
Results SearchEngine::ranked(const Query &q, bool fullSort) const
{
    if (q.k <= 0 || q.k > 1000)
        throw invalid_argument("invalid K");
    // Plain OR uses the score map itself as the union.
    bool filter = q.mode == Mode::All ||
                  any_of(q.clauses.begin(), q.clauses.end(), [](auto &c) { return c.size() != 1; });
    unordered_map<uint32_t, double> scores;
    if (filter)
    {
        vector<uint32_t> candidates;
        bool initial = true;
        for (auto &clause : q.clauses)
        {
            auto ids = matches(*this, clause);
            vector<uint32_t> merged;
            if (initial)
                merged = move(ids);
            else if (q.mode == Mode::All)
                set_intersection(ids.begin(), ids.end(), candidates.begin(), candidates.end(),
                                 back_inserter(merged));
            else
                set_union(ids.begin(), ids.end(), candidates.begin(), candidates.end(),
                          back_inserter(merged));
            candidates = move(merged);
            initial = false;
            if (candidates.empty() && q.mode == Mode::All)
                return {};
        }
        for (auto id : candidates)
            scores.emplace(id, 0);
    }
    for (auto &term : q.terms)
    {
        auto &list = postings(term);
        if (!filter && scores.empty() && list.size() >= 1024)
            scores.reserve(list.size());
        double idf = log1p((documents.size() - list.size() + .5) / (list.size() + .5));
        for (auto &p : list)
        {
            if (filter && !scores.count(p.id))
                continue;
            double tf = p.positions.size();
            double norm = 1 - b + b * lengths[p.id] / average();
            scores[p.id] += q.rank == Rank::Overlap ? 1 : idf * ((1 + k1) / (1 + k1 * (norm / tf)));
        }
    }
    using Hit = pair<uint32_t, double>;
    auto better = [](Hit a, Hit b) {
        return a.second == b.second ? a.first < b.first : a.second > b.second;
    };
    priority_queue<Hit, vector<Hit>, decltype(better)> heap(better);
    vector<Hit> hits;
    for (auto &entry : scores)
    {
        if (fullSort)
            hits.push_back(entry);
        else if (heap.size() < size_t(q.k))
            heap.push(entry);
        else if (better(entry, heap.top()))
        {
            heap.pop();
            heap.push(entry);
        }
    }
    if (fullSort)
    {
        sort(hits.begin(), hits.end(), better);
        if (hits.size() > size_t(q.k))
            hits.resize(q.k);
    }
    else
    {
        while (!heap.empty())
        {
            hits.push_back(heap.top());
            heap.pop();
        }
        reverse(hits.begin(), hits.end());
    }
    Results out;
    out.reserve(hits.size());
    for (auto [id, score] : hits)
        out.push_back({id, score, documents[id]});
    return out;
}
pair<string, int> SearchEngine::search(const string &text) const
{
    auto results = ranked(parse(text, 1, Mode::Any, Rank::Overlap));
    if (results.empty())
        return {};
    return {move(results.front().text), int(results.front().score)};
}
