"""Summarize aggregate T10.5 logs; never opens engineering input files."""
import json
import math
import statistics
import sys
from pathlib import Path


def stats(values):
    values = sorted(values)
    if not values:
        return {"n": 0}
    return {"n": len(values), "min": values[0], "median": statistics.median(values),
            "p95": values[math.ceil(len(values) * .95) - 1], "max": values[-1]}


root = Path(sys.argv[1])
record = json.loads((root / "Acceptance.json").read_text(encoding="utf-8"))
if not record["runs"] or any(run["exitCode"] != 0 for run in record["runs"]):
    raise SystemExit("Acceptance contains incomplete or failed workflows; inspect raw logs.")
result = {"version": 1, "percentile": "nearest-rank ceil(0.95*n); no discarded runs",
          "timing": "Initial successful property OfflineCheck per window, worker only; not UI navigation latency or an old-path comparison",
          "executableSha256": record["executableSha256"], "successfulProcesses": len(record["runs"]), "samples": {}}
for label in ("Scd", "Icd"):
    runs = [run for run in record["runs"] if run["label"].startswith(label + "-Offline-")]
    if not runs or any(len(run["checks"]) != 2 for run in runs):
        raise SystemExit("Missing normal/narrow worker observations: " + label)
    windows = {}
    for index, name in enumerate(("normal", "narrow")):
        checks = [run["checks"][index] for run in runs]
        if any(check["workUsed"] < 1 or check["workUsed"] > 100000 for check in checks):
            raise SystemExit("Worker budget invalid: " + label)
        windows[name] = {"elapsedUs": stats([check["elapsedUs"] for check in checks]),
                         "workUnits": stats([check["workUsed"] for check in checks])}
    result["samples"][label] = {"freshProcesses": len(runs), "windows": windows}
(root / "Summary.json").write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
print(json.dumps(result, ensure_ascii=True, indent=2))
