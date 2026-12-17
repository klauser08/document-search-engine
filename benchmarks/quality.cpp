#include "SearchEngine.h"
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
using namespace std;
int main()
{
    SearchEngine e;
    if (!e.loadDocuments("documents.txt"))
        return 1;
    cout << "rank,queries,p3,r3,mrr,ndcg3\n";
    for (auto rank : {Rank::Overlap, Rank::BM25})
    {
        ifstream file("datasets/judgments.tsv");
        string line;
        double precision = 0, recall = 0, rr = 0, dcg = 0;
        int n = 0;
        while (getline(file, line))
        {
            auto tab = line.find('\t');
            if (tab == string::npos)
                return 2;
            istringstream ids(line.substr(tab + 1));
            set<unsigned> relevant;
            unsigned id;
            while (ids >> id)
                relevant.insert(id);
            if (relevant.empty() || *relevant.rbegin() >= unsigned(e.documentCount()))
                return 3;
            auto r = e.ranked(e.parse(line.substr(0, tab), e.documentCount(), Mode::Any, rank));
            double found = 0, gain = 0, ideal = 0;
            bool first = true;
            for (size_t i = 0; i < r.size(); ++i)
                if (relevant.count(r[i].id))
                {
                    if (first)
                        rr += 1. / (i + 1);
                    first = false;
                    if (i < 3)
                    {
                        ++found;
                        gain += 1 / log2(i + 2);
                    }
                }
            for (size_t i = 0; i < min<size_t>(3, relevant.size()); ++i)
                ideal += 1 / log2(i + 2);
            precision += found / 3;
            recall += found / relevant.size();
            dcg += gain / ideal;
            ++n;
        }
        if (!n)
            return 4;
        cout << (rank == Rank::BM25 ? "bm25" : "overlap") << "," << n << "," << precision / n << ","
             << recall / n << "," << rr / n << "," << dcg / n << "\n";
    }
}
