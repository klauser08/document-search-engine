"""Summarize five complete trials per configuration."""
import csv
import sys
from collections import defaultdict
from statistics import median

groups = defaultdict(list)
with open(sys.argv[1], newline="") as file:
    for row in csv.DictReader(file):
        key = tuple(row[k] for k in ("docs", "workload", "method", "workers", "queue", "cache"))
        groups[key].append(row)
if len(groups) != 64:
    raise ValueError("incomplete configuration matrix")
print("docs,workload,method,workers,queue,cache,mean_us,min_mean,max_mean,ops_s,min_ops,max_ops,p95_us,wait_us,exec_us,hits,rejected")
for key, rows in sorted(groups.items()):
    if sorted(int(r["trial"]) for r in rows) != list(range(1, 6)):
        raise ValueError(key)
    metrics = []
    for field in ("mean_us", "ops_s", "p95_us", "wait_us", "exec_us", "hits", "rejected"):
        values = [float(r[field]) for r in rows]
        metrics.append(median(values))
        if field in ("mean_us", "ops_s"):
            metrics.extend((min(values), max(values)))
    print(*key, *metrics, sep=",")
