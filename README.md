# High-Performance Concurrent Search Engine

C++17 full-text search for a local collection. Each searchable line is a document. The engine ranks matches with BM25, supports exact token phrases and returns the best K results. A bounded worker pool lets clients share a read-only index without creating threads per request.

## Try a search

From the repository root on Linux or WSL, build only the CLI with CMake 3.16+, a C++17 compiler and Make. This path does not require Python.

```sh
cmake -S . -B build/demo -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build/demo --target search_engine -j4
build/demo/search_engine 1 --all --query '"binary search" tree'
```

The first field is the document ID and the second is its BM25 score.

```text
8 5.29783 A binary search tree maintains the property that left children are smaller and right children are larger than the parent node
```

Use `--file notes.txt` to search your own collection, with one document per line. Omit `--query` for an interactive session. Run `build/demo/search_engine --help` for options.

## How a request runs

```mermaid
flowchart LR
  CLI[CLI or batch client] --> S[Validate and normalize]
  S --> L[Per-user limiter]
  L --> Q[Bounded queue]
  Q --> W[Workers]
  W --> C{LRU hit?}
  C -->|yes| R[Metrics and future]
  C -->|no| I[Posting lists and phrase checks]
  I --> B[BM25 or overlap]
  B --> K[Top-K heap]
  K --> U[Update LRU]
  U --> R
  L -->|denied| X[Explicit rejection]
  Q -->|full or stopped| X
```

## Build all targets and run tests

From the repository root on Linux or WSL, use CMake 3.16+, a C++17 compiler, Make and Python 3 for CLI tests. The core uses the standard library.

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release -j4
ctest --test-dir build/release --output-on-failure
build/release/search_engine 3
```

Try the following input. The first query requires both a contiguous phrase and a separate term. Repeating it should hit the cache.

```text
all
"binary search" tree
"binary search" tree
stats
exit
```

The optional argument sets K from 1 through 1000, default 3. Results show zero-based ID, score and text. Use `any` for OR (default), `all` for AND, and double quotes for adjacent tokens. Operators apply to all clauses. Inline AND and OR are ordinary words. Empty or unclosed phrases are invalid. ASCII letters and digits form tokens, case folds to lowercase, and punctuation and non-ASCII bytes separate tokens. No Unicode segmentation or stemming.

Use `next` to try token bucket, leaky bucket, fixed window and then normal token bucket mode in sequence. Each stage starts with a new cache and three requests of allowance. Buckets recover one request per second. Fixed windows last five seconds. The CLI waits for each response. The simulator submits up to 256 lines before draining responses in input order.

```sh
build/release/simulator < tests/documents.txt
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug -j4
ctest --test-dir build/debug --output-on-failure
make -j4 test
```

CMake runs the original 71 unit checks and eight Python CLI tests, additional ranking, storage and concurrency checks, and a relevance evaluation smoke test. Make covers the C++ and CLI tests. Assertions remain enabled for Release tests.

## Reproduce measurements

```sh
build/release/benchmark > build/trials.csv
python3 benchmarks/summary.py build/trials.csv > build/summary.csv
build/release/quality
build/release/profile > build/profile.csv
```

Five-trial medians on GCC 11.4, Ubuntu WSL2, Intel Core Ultra 5 225H. Direct search figures are medians of trial means. Each row compares identical output requirements.

| Synthetic workload | Reference | Alternative |
|---|---:|---:|
| 100k docs, popular, overlap Top-1 | Original 4.77 ms | Positional index 4.06 ms |
| 100k docs, rare, overlap Top-1 | Original 1.27 µs | Positional index 1.43 µs |
| 100k docs, popular, BM25 Top-5 | Full sort 6.47 ms | Heap 3.80 ms |
| 100k docs, index startup | Text 129.6 ms | Snapshot 89.2 ms |
| 10k docs, 1,024-request burst, cache off | 1 worker 108,878 QPS | 8 workers 296,014 QPS |
| 10k docs, low reuse, 1 worker | No cache 94,134 QPS | 128 entries 72,968 QPS |

Eight-worker throughput ranged from 133,067 to 354,104 QPS. These are short in-process bursts. On 12 manually judged queries against the included 20 documents, BM25 and overlap tied at 0.958 MRR. No general quality improvement is established.

See [method and results](docs/benchmark-methodology.md), [raw trials](benchmarks/trials.csv) and [architecture and file format](docs/architecture.md).

## Scope and origin

This extends [klauser08/document-search-engine](https://github.com/klauser08/document-search-engine). The sample corpus, original regression tests, cache design, limiter algorithms and historical benchmark come from that repository. The frozen benchmark header preserves the original engine for comparison. The new synthetic corpus is generated locally.

The index fits in RAM. Snapshots are local, with no live reload. Each service has its own quotas and cache. There is no network server, replication or distributed admission control. Positions consume memory, common words can touch every document, and returning full text makes copying costs sensitive to document size.
