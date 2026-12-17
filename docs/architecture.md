# Design and invariants

## Starting point

Main at 28c6cda1086b0302f2a5146d11f1070b46ef849f and the benchmark branch at 6cd0311cdcd84b1d0c06ba132baf58e1ef638c32 shared the same engine. The latter added a benchmark, results and README notes. Both are ancestors of this branch. The original README accurately described single-threaded overlap ranking. Its example benchmark numbers came from another machine. The sample leaky-bucket document describes pacing while the implemented limiter admits or denies immediately.

The original loader tokenized each accepted line twice. Sets discarded frequency and order. Index space was proportional to text, vocabulary and distinct document-term pairs. A query visited P matching postings and M candidates with expected O(P + M) work after tokenization, plus result copies. It copied the current winner repeatedly. Raw-string keys missed equivalent queries. Cache mutation and per-user maps lacked synchronization, and user state never expired. Tests covered overlap, ties, replacement, eviction, quota boundaries and CLI termination. Running the Windows CRLF checkout on Linux exposed a retained carriage return. The loader now removes it and tests cover it.

## Retrieval

SearchEngine.h declares the API. src/SearchEngine.cpp stores each searchable line once. IDs are input order after skipping tokenless lines. They remain stable through serialization, and can change after editing the source corpus. Hash lookup finds contiguous posting vectors ordered by ID. Each posting stores increasing zero-based positions. Frequency is the vector size. Corpus token count divided by document count gives average length. Build takes expected linear time in input bytes and space proportional to text, vocabulary, postings and positions.

Use SearchEngine::parse to construct queries. Unquoted words form individual clauses. A quoted string forms one ordered clause with repetitions preserved. Clauses are sorted and deduplicated. A separate sorted set of scoring terms fixes floating-point addition order. Mixed quoted and unquoted clauses use one global mode. Plain OR accumulates a union in the score map. Other queries merge sorted IDs with intersection or union. Phrase checks intersect token lists and binary-search for offsets from each first-token position. This adds list merges, posting lookups and positional probes. A document passing any clause in OR mode receives credit for all matching query terms, even terms in another phrase that only partially matches.

For each distinct query term with frequency f in a document of length L, sum

```text
idf = log(1 + (N - df + 0.5) / (df + 0.5))
norm = 1 - b + b * L / avgLength
contribution = idf * f * (1 + k1) / (f + k1 * norm)
```

The implementation divides numerator and denominator by f. Defaults k1 = 1.2 and b = 0.75 are untuned. k1 must be finite and positive, b finite in [0,1]. BM25 rewards rare terms, saturates repeated occurrences and accounts for length. Overlap gives each present term one point. The compatibility search wrapper uses overlap Top-1. Higher scores win, then smaller IDs. No matches yield an empty vector.

For Q tokens, sorting query terms costs O(Q log Q) comparisons. Expected score accumulation is O(P) with O(M) map entries. Full sorting costs O(M log M). The heap keeps the worst retained hit at its root, using O(K) additional space and O(M log(K+1)) selection. Popping and reversing costs O(K log(K+1)). Only the winners copy document text. Hash costs and copied bytes are additional.

## Request lifecycle

SearchService owns one const engine by value. Move an engine into it to avoid copying a large index. Build or restore another engine separately, then construct a new service. Cache lifetime defines the generation. No in-place reload API exists. Stop producers before destroying a service. Call shutdown from an owner thread. It closes submissions under the queue mutex, wakes sleepers and joins after draining. Workers release the mutex before invoking tasks. Packaged tasks deliver exceptions through futures. Service retrieval exceptions become Failed. Allocation failures during submission may throw directly.

Service limits are 128 user bytes, 4,096 query bytes and K up to 1,000. Empty normalized requests are invalid. Admission precedes queue submission, so an overloaded request spends its token. Full and Stopped are explicit responses. One queue bounds waiting jobs in addition to the fixed number running. A client must still bound retained futures. Cache capacity counts entries and does not bound bytes.

LRUCache.h retains the list and iterator map. One mutex protects both and the counters. Reads splice nodes to the front. Keys include normalized clause boundaries, mode, rank and K. Empty results are cached. Duplicate misses can compute concurrently. Expected constant-time list and map operations exclude hashing and copying under the lock. Capacity zero disables caching in the service.

RateLimiter.h serializes each check and update, clamps backwards time and supports injected clocks. Token credit refills, leaky occupancy drains, and fixed counts reset at expiry. Leaky admission never paces work. Fixed windows permit clustered bursts across boundaries. The default 10,000-user table sweeps on pressure or explicit cleanup. A full recovery interval or expired window allows removal. New identities are denied if no slot is safe. Pressure scans cost O(users). All three policies are process-local.

Service counters track completed outcomes. Lifetime means and successful QPS include idle time in the QPS denominator. Percentiles use the latest 4,096 successes. Cache and queue snapshots use separate locks, so concurrent readings may differ slightly in time. The CLI displays the stage totals.

## Local snapshot v1

Use engine.save(path) and engine.restore(path). The binary layout starts with ASCII DSEI and unsigned little-endian 32-bit version 1. All integers use that encoding. Strings use a byte count then raw bytes. Document count precedes ordered (text, token count) records. Vocabulary count precedes (term, posting count, postings) records. Each posting contains ID, frequency and that many positions. A final FNV-1a 32-bit checksum covers every preceding byte. Vocabulary iteration order may vary. Document frequency and average length are reconstructed. Ranking parameters belong to the receiving engine.

The reader caps files at 256 MiB, checks lengths, counts, sorted IDs, position coverage, checksum and trailing data before replacing the old index. It never tokenizes the saved corpus. Saving writes a sibling temporary file, closes it and renames it. Use one writer in a trusted local directory. There is no fsync durability guarantee, authentication or malicious-file defense beyond validation. File bytes and decoded objects coexist during loading. A checksum cannot prove that text and terms agree.
