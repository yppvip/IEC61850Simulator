import argparse
import json
from pathlib import Path
import math
import re
import statistics


def summarize(directory):
    groups = {}
    for path in sorted(directory.glob("scale-*.log")):
        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
        for line in lines:
            match = re.search(r"IedSimScale\((warm-)?(\w+)\) Scale (\d+) SCL ms (\d+) compile/load ms (\d+) "
                              r"page ms (\d+) search/locate ms (\d+) max GUI heartbeat gap ms (\d+) "
                              r"working set bytes (\d+) delta (-?\d+) process peak (\d+)", line)
            if not match:
                continue
            kind = "warm" if match[1] else "fresh"
            row = list(map(int, match.groups()[2:]))
            groups.setdefault((kind, row[0]), []).append(row[1:])
    result = []
    columns = ("parse", "compile", "page", "search", "heartbeat", "working", "delta", "peak")
    for (kind, count), data in sorted(groups.items()):
        durations = [sum(row[:3]) for row in data]
        metrics = {}
        for name, values in zip((*columns, "firstPageTotal"), (*zip(*data), durations)):
            metrics[name] = {"p50": statistics.median(values),
                             "p95": sorted(values)[math.ceil(len(values)*.95)-1],
                             "max": max(values)}
        result.append({"profile": kind, "leaves": count, "rounds": len(data), "metrics": metrics})
    if len(result) != 6 or any(row["rounds"] != 5 for row in result):
        raise ValueError("five fresh and warm rounds required")
    with (directory / "scale-summary.json").open("x", encoding="utf-8") as output:
        json.dump(result, output, indent=2)
    for row in result:
        print(row["profile"], row["leaves"], row["metrics"]["firstPageTotal"], row["metrics"]["delta"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path)
    summarize(parser.parse_args().directory)
