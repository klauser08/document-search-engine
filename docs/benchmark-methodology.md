# Benchmark record

## Reproduction

Use the Release build and commands in the [README](../README.md). [Environment](../benchmarks/environment.txt) records the 17 December 2026 WSL2 run, 14 visible CPUs and 7,872,828 KiB RAM. The tested code is commit 00894f57113c31fb68fe9d718e99d1bd895b96ce. Measurements preceded the commit with the same sources. The profile and quality runs preceded the two-line reserve change. No CPU affinity, frequency control or isolated host. No external traffic or downloaded dataset.

Raw [trials](../benchmarks/trials.csv) contain 64 configurations with five timed passes each, in one process. [summary.py](../benchmarks/summary.py) checks the trial matrix and reports medians and ranges. Trials share OS caches and are not independent machine restarts. All timings use steady_clock. Reported percentages use ratios of medians. Latency reduction is 100 × (1 − new/old), throughput increase is 100 × (new/old − 1), and time speedup is old/new.

### Historical baseline

Before editing, the clean LF checkout at 6cd0311 passed 71 checks and five Python tests. [baseline.csv](../benchmarks/baseline.csv) is the fresh run of the original harness. The inherited results.csv is historical. To repeat in a separate empty directory with the original files, run from the current repository root on Linux.

```sh
mkdir -p build/baseline
git archive 6cd0311 | tar -x -C build/baseline
g++ -O2 -std=c++17 build/baseline/benchmarks/search_bench.cpp -o build/base
build/base
```

Three repetitions, seed 42, 100 queries per retrieval workload. At 10k documents the selective index and scan medians were 4.18 and 1,034.20 µs. The old cache benchmark used 50k requests. Compare engines using the new side-by-side harness below, since the historical data generator and flags differ.

### Controlled comparisons

[benchmark.cpp](../benchmarks/benchmark.cpp) generates 1k, 10k and 100k documents with mt19937 seed 42 reset per size. Each line has common, group(ID mod 50), id(ID) and six draws from 2,000 terms. The seed fixes inputs on the recorded compiler. Two random draws in a concatenation may evaluate in a different order on another compiler. Generated files live in temporary storage.

* Direct search uses seed 43, three warm-up calls per method and 48 timed queries per pass (12 at 100k). Methods rotate order. Rare selects unique IDs. Popular pairs a universal term with a group. Mixed cycles through a random ID plus term, a miss, a random term and group3 plus term. Each search includes parsing and result construction. Per-call timing overhead matters for tiny queries.
* Scan uses pre-tokenized document sets. Original uses the unchanged header blob 493cb346079de8982faca9613333f02708b780ec in Legacy.h. Overlap uses the new index. All return the earliest highest-overlap document and score. Outputs are compared to the scan outside timing. Heap and sort use the same BM25 scorer and compare complete Top-5 results. This tests selection independently of ranking. Small analytical tests check the scorer itself.
* Index rows measure one complete text build or validated snapshot restore, alternating order after initial corpus setup. Both read local files, likely page cached. Saving and destruction are excluded. Verify document count and an ID query after each. For these rows ops_s means indexes per second.
* Service rows use 10k documents, seed 44, BM25 Top-5, one submitting client, fresh service and 16 completed warm-ups. One producer starts the measured batch after warm-up, so no producer start skew. Serial waits after each submit. Burst queues 1,024 requests as fast as possible, using random group plus random term with every fifth query alternating miss and id42. Hot replaces roughly 90% of random pairs with four groups. Cold keeps all random pairs. Overload uses common and eight waiting slots. Other queues hold 1,024. A single user has a million-token allowance to isolate queue behavior. Results are checked against sequential full sorting. Only explicit Full is tolerated in overload. No silent drops.
* Wall time includes submission and collecting futures, excludes validation. QPS is successful responses divided by wall seconds. Wait starts just before pool submission and includes enqueue overhead. Execution covers cache and retrieval. End-to-end service time starts before validation and ends at metrics recording, excluding future handoff and client scheduling. Latencies include successes only. Per-trial p95 is sorted value at one-based ceiling(0.95 × count). Percentiles on short direct runs are coarse. All benchmark samples are retained only for the bounded trial.

## Results

| Workers | Burst QPS median | Min–max | Median p95 ms | Mean wait µs, median across trials |
|---:|---:|---:|---:|---:|
| 1 | 108,878 | 103,384–116,228 | 8.50 | 4,312 |
| 2 | 213,014 | 175,228–248,141 | 3.81 | 2,146 |
| 4 | 247,363 | 180,703–357,430 | 2.04 | 1,107 |
| 8 | 296,014 | 133,067–354,104 | 1.24 | 500 |
| 16 | 131,769 | 94,879–267,270 | 1.43 | 500 |

No burst rejections. The short tests are sensitive to scheduling. Serial p95 was 39.4 µs. Overload rejected a median 1,014 of 1,024 and completed 9–10 per pass. Never quote the burst as sustained network throughput.

One worker with 128 cache entries hit 924 of 1,024 hot requests and median service latency (trial mean) fell from 5.104 to 0.762 ms. Cold produced 16 hits and throughput fell from 94,134 to 72,968 QPS. Five entries reached 541,281 hot QPS versus 547,634 for 128. Extra capacity offered little on four hot keys.

100k popular overlap in ms per query had medians of 9.32 scan, 4.77 original and 4.06 upgraded. The upgraded range was 3.92–4.38. Rare queries regressed from 1.27 to 1.43 µs. Popular BM25 heap took 3.70–3.84 ms versus 6.16–6.74 for sorting. Heap selection lost on 10k mixed queries at 3.85 versus 3.64 µs. Snapshot restoration at 100k took 67.98–121.16 ms versus 125.68–195.39 ms from text.

### Profiling and quality

[profile.csv](../benchmarks/profile.csv) uses trial zero as warm-up and five passes. The 10k-posting map microbenchmark alternates growing and reserving, including allocation and destruction. Medians were 477 and 444 µs. The engine reserves when the first nonempty plain OR list has at least 1,024 entries. The threshold is heuristic. The whole-engine comparison cannot isolate this change. Tokenization, lookup, iteration, copies, dispatch, shared cache and limiter probes are directional wall times per operation. Eight callers contend on one key or identity. This does not establish that sharding would help actual requests. Exact global eviction and single locks remain simpler.

Linux memory diagnostic

```sh
g++ -std=c++17 -O3 -DNDEBUG -I. benchmarks/memory.cpp src/SearchEngine.cpp -o build/memory
build/memory
```

[Peak process RSS](../benchmarks/memory.csv) rose from 3,364 to 90,676 KiB at 100k. This includes runtime, allocator and construction overhead.

[Judgments](../datasets/judgments.tsv) pair queries with zero-based relevant IDs chosen by topic in documents.txt. For example prefix tree seeks the trie, first in first out seeks queue semantics, and binary search accepts the array and tree documents. Common words like first can match unrelated topics. Length and term rarity can change tie order. Binary precision divides hits by three, recall by relevant count, MRR uses the first relevant rank over all results, and nDCG@3 uses log2(rank+1) discounts divided by ideal gain. [Quality results](../benchmarks/quality.csv) tied at 0.416667 precision, 1 recall, 0.958333 MRR and 0.969244 nDCG. Single-author labels and a tiny educational collection limit inference. A larger independently judged corpus remains future work.

### Verification boundaries

Release and Debug CTest, GNU Make and GCC AddressSanitizer with UndefinedBehaviorSanitizer passed locally. The sanitizer run used Debug, -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie and linker -no-pie with UBSAN_OPTIONS=halt_on_error=1. Separate GCC ThreadSanitizer runs with and without PIE stopped before tests with unexpected memory mapping. Windows Application Control prevented native execution. [GitHub Actions on 24028b3](https://github.com/klauser08/document-search-engine/actions/runs/50128460741) passed all five jobs, including Windows, Linux GCC, Clang, ThreadSanitizer and the combined AddressSanitizer and UndefinedBehaviorSanitizer build. These checks apply to that revision.
