#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

enum class Rank
{
    Overlap,
    BM25
};
enum class Mode
{
    Any,
    All
};
using Words = std::vector<std::string>;
struct Query
{
    std::vector<Words> clauses;
    Words terms;
    Mode mode;
    Rank rank;
    int k;
    std::string key() const;
};
struct Result
{
    uint32_t id;
    double score;
    std::string text;
    bool operator==(const Result &r) const
    {
        return id == r.id && score == r.score && text == r.text;
    }
};
using Results = std::vector<Result>;
struct Posting
{
    uint32_t id;
    std::vector<uint32_t> positions;
};
class SearchEngine
{
  public:
    explicit SearchEngine(double k1 = 1.2, double b = .75);
    static Words tokenize(const std::string &);
    static Query parse(const std::string &, int k = 5, Mode mode = Mode::Any, Rank rank = Rank::BM25);
    bool save(const std::string &) const;
    bool restore(const std::string &);
    bool loadDocuments(const std::string &);
    void add(std::string);
    int documentCount() const
    {
        return static_cast<int>(documents.size());
    }
    double average() const
    {
        return documents.empty() ? 0 : double(total) / documents.size();
    }
    const std::vector<Posting> &postings(const std::string &) const;
    Results ranked(const Query &, bool fullSort = false) const;
    std::pair<std::string, int> search(const std::string &) const;

  private:
    double k1, b;
    uint64_t total = 0;
    std::vector<std::string> documents;
    std::vector<uint32_t> lengths;
    std::unordered_map<std::string, std::vector<Posting>> invertedIndex;
};
