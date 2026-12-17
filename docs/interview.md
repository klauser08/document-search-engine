# Interview preparation

## 30 seconds

I extended my C++17 keyword search engine to return ranked documents and handle simultaneous requests. I added term positions, BM25 and a bounded worker pool, then checked results against simpler references. On a synthetic 100,000-document workload, selecting five results with a heap reduced mean search time by 41% compared with sorting every match. I also measured where the extra machinery hurt, including low-reuse caching.

## Two minutes

My original engine used a hash table from words to document IDs. It counted distinct matches and returned a single document. I kept that path for comparison and extended each posting with positions. This gives me both frequency for scoring and adjacency for phrases. The loader stores document lengths and a running token total. BM25 discounts common words and limits how much repeating a word helps. I use a bounded heap to keep the best results, breaking ties by document ID.

A request first gets parsed into clauses and distinct terms. Per-user admission happens before a worker accepts it. If the waiting queue is full, the client receives an explicit rejection. Workers share a const index. They check a synchronized LRU and release its lock before doing retrieval. I keep one cache per index lifetime. Shutdown lets workers finish accepted tasks. A failed snapshot load preserves the current collection.

I tested concurrency with a blocked worker and a controlled clock, then compared 10,000 client requests with sequential results. I measured the original algorithm, the new overlap implementation and pre-tokenized scanning on identical data. I compared BM25 heap selection separately with a full sort. On a 10,000-document burst benchmark eight workers delivered 2.72 times the one-worker throughput, but the results varied considerably. Sixteen workers slowed down. I would collect longer traces before choosing a deployment configuration. My small judged set showed no quality difference, and distributed operation remains outside this project.

## Code walkthrough and practice

Follow main.cpp or simulator.cpp into src/SearchService.cpp. Inspect include/ThreadPool.h for admission and draining, RateLimiter.h for clock-driven state, and LRUCache.h for recency. Trace SearchEngine.h and src/SearchEngine.cpp from parsing to heap selection. Read src/IndexStorage.cpp beside tests/advanced.cpp. Use tests/concurrent.cpp to see how a promise creates a reproducible full queue. Finish with benchmarks/benchmark.cpp and [measurement notes](benchmark-methodology.md).

Work through these questions before reading each answer. For the retrieval stage, draw the postings by hand. For concurrency, predict which thread owns each lock. For storage, corrupt a copy. For measurement, reproduce one CSV ratio.

### Retrieval

1. **Why build this instead of using Elasticsearch?** I wanted to implement scoring, indexing, scheduling and validation directly. A managed search platform would offer operational features this exercise lacks.
2. **Why C++17?** I can control ownership and memory layout while using portable futures, standard containers and RAII locks.
3. **How does indexing help?** A rare term touches its posting list. A scan checks every document even when no term matches.
4. **What did the original engine lose?** A set retained membership but discarded counts and positions. It could neither distinguish repetition nor verify order.
5. **What does A,a 12 produce?** Tokens a, a, 12. The first posting for a has positions 0 and 1. Document length is three.
6. **What happens to empty lines?** The loader skips tokenless lines. An empty corpus has average zero and no postings to score.
7. **Why vectors for postings?** Append order is already sorted by ID. Sequential traversal is simple. Separate position vectors cost allocations.
8. **How does BM25 work?** Multiply rarity by a saturating frequency factor and normalize for length. Add contributions from distinct query terms.
9. **Can you compute a score?** With N=3, df=2, f=2 and average length equal to document length, IDF is ln(1.6). The frequency factor is 4.4/3.2. Their product is about 0.6463.
10. **What happens if b is zero?** The length factor becomes one. Frequency saturation remains.
11. **Why sort terms?** Equivalent normalized inputs accumulate scores in the same order, avoiding floating-point summation differences.
12. **What breaks ties?** Smaller document ID. The comparison applies both during selection and final ordering.
13. **Why a heap?** For M candidates, selection takes O(M log(K+1)) plus O(K log(K+1)) to emit ordered results. Full sort takes O(M log M).
14. **What does the heap root hold?** The worst retained result. A better incoming score or earlier tied ID replaces it.
15. **Does Top-K bound all search memory?** Only the heap. The score map can hold M entries, plus query data and returned text.
16. **How is a repeated phrase checked?** For each first occurrence p, find each next word at p plus its offset. A single a cannot satisfy "a a".
17. **How do AND and OR differ?** AND intersects sorted clause matches. Plain OR accumulates all postings. OR with phrases merges matching clause IDs.
18. **Does quoting change scoring?** It restricts eligibility. Distinct terms still score individually without a phrase bonus.

### Concurrency and admission

19. **Why fixed workers?** They reuse threads and bound simultaneous retrieval. Queue capacity separately limits waiting work.
20. **What makes index reads safe?** SearchService owns a const engine. Each request builds its own score map and heap.
21. **Where does a worker sleep?** On a condition variable. The predicate checks shutdown or available work under the queue mutex.
22. **Why a predicate?** Wakeups may be spurious or another worker may already have taken the task.
23. **What happens when the queue fills?** Full is returned immediately through a ready service future. Earlier quota consumption remains.
24. **How did you force overload in tests?** Block the only worker after a started signal, fill the single waiting slot, then submit another task before releasing the worker.
25. **What happens if a task throws?** A packaged task stores its exception for future.get(). Service retrieval catches failures and reports Failed.
26. **How does shutdown drain?** Stop admission, notify all, process remaining jobs, then join. Call shutdown outside the pool to avoid self-join.
27. **Why is the pool declared last?** Members are destroyed in reverse order. Its destructor joins workers before their dependencies disappear.
28. **How do you prevent LRU races?** One mutex covers both list and map, including hit promotion and counter updates.
29. **Why store list iterators?** Splice preserves them. Lookup can locate a node directly without scanning.
30. **What causes cache contention?** Hits mutate global recency and copy results under one mutex. Large documents extend lock duration.
31. **Why avoid sharding for now?** Separate eviction orders change global LRU behavior. The profile did not measure a sharded end-to-end win.
32. **Can two misses compute the same query?** Yes. The lock is released during search. This trades duplicate computation for parallel progress.
33. **What makes cache keys safe?** Clause boundaries, sorted normalization, mode, ranking and K are included. Service ownership separates generations.
34. **What do the three limiters compare?** Refillable credit, draining occupancy and discrete windows. The first two can admit equivalent bursts under matched parameters.
35. **Does leaky bucket pace requests?** No. It rejects overflow immediately. Pacing would require scheduled release.
36. **Why a monotonic clock?** Wall-clock corrections should not replenish quotas. Injected clocks let tests move precisely across boundaries.
37. **When can user state disappear?** After guaranteed full recovery or window expiry. At capacity a new identity can be denied if all entries remain constrained.
38. **What protects against cleanup races?** A single limiter mutex covers both cleanup and admission. This also serializes unrelated users.
39. **How did you validate concurrent correctness?** Eight clients each compared 1,250 responses with sequential searches. This exercises scheduling but cannot prove race freedom.

### Persistence, measurement and scale

40. **What happens with a corrupted index?** The reader validates checksum, format and structure in a temporary engine. Failure returns false before publication.
41. **Why write a temporary file?** A partial write should leave the prior snapshot intact. Rename follows a successful close. Power-loss durability requires more work.
42. **Is this disk-based retrieval?** No. Restore reconstructs an in-memory index. Both file bytes and decoded structures can coexist during loading.
43. **How did you establish a fair baseline?** I froze the original header, used identical queries and earliest-ID overlap outputs, and verified against pre-tokenized scanning.
44. **How did you calculate p95?** Sort successful latencies and take rank ceiling(0.95 × count), starting at one. The live service retains at most 4,096 samples.
45. **Why can QPS rise while latency stays high?** Parallel execution completes more jobs per second, but arrivals can still wait behind previously submitted work.
46. **Why might more threads slow down?** Shared mutexes, scheduling, cache pressure and limited CPU can offset parallelism. The measurements alone do not isolate the cause.
47. **Did caching always help?** No. With 128 entries the cold workload produced 16 hits per 1,024 requests. Hashing, copying and eviction added work.
48. **What is the main bottleneck?** It depends on workload. Common words drive candidate accumulation, short bursts spend time queued, and repeated hits serialize recency updates.
49. **Did BM25 improve quality?** The 12-query evaluation tied. More diverse documents and independent judgments are needed.
50. **How would you scale across machines?** Partition documents, replicate shards, distribute corpus statistics for comparable BM25 scores and merge shard Top-K results with globally stable IDs. Define timeout and partial-result behavior. None of this is implemented.
51. **What would you test next?** Longer open-loop traffic, skewed document lengths, adversarially many identities and an environment where ThreadSanitizer starts successfully.
52. **How would you validate a résumé claim?** Locate the exact workload and method in trials.csv, group the five passes, calculate the median and compare identical output semantics.
