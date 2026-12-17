# Résumé bullets and evidence

* Reduced median trial-mean BM25 Top-5 latency by 41.2% on popular queries across 100,000 synthetic documents by selecting candidates with a bounded heap instead of fully sorting them.
* Increased median throughput from 108,878 to 296,014 successful queries/s in 1,024-request synthetic bursts over 10,000 documents by scaling a bounded C++17 worker pool from one to eight workers.
* Reduced mean service latency by 85.1% on a four-key-heavy synthetic workload, from 5.10 to 0.76 ms across median trials, by caching ranked results in a synchronized 128-entry LRU.
* Cut median startup time for 100,000 synthetic documents from 129.6 to 89.2 ms by restoring a checksummed positional index with structural validation.

## Evidence for all four

Tested source 00894f57113c31fb68fe9d718e99d1bd895b96ce. Use [benchmark.cpp](../benchmarks/benchmark.cpp), [trials.csv](../benchmarks/trials.csv), [environment](../benchmarks/environment.txt) and [methodology](benchmark-methodology.md). Run from the repository root.

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release -j4
build/release/benchmark > build/trials.csv
python3 benchmarks/summary.py build/trials.csv > build/summary.csv
python3 benchmarks/summary.py benchmarks/trials.csv
```

| Bullet | CSV filters and statistic across trials 1–5 |
|---|---|
| Heap | docs 100000, popular, sort vs heap, median mean_us 6465.44 vs 3802.29 |
| Pool | docs 10000, burst, service, queue 1024, cache 0, workers 1 vs 8, median ops_s. Eight-worker range 133067–354104. No rejections |
| Cache | docs 10000, hot, service, queue 1024, one worker, cache 0 vs 128, median mean_us 5104.03 vs 761.866. Includes queue wait |
| Startup | docs 100000, index, build vs load, median wall_us 129611 vs 89182.6 |

Keep the synthetic and short-burst qualifiers. These figures do not estimate production traffic. The low-reuse workload slowed down with caching. The quality comparison tied.
