"""Summarize local probe logs only; does not open engineering files."""
import argparse
import json
import math
from pathlib import Path
import re
import statistics


def stats(values):
    values = sorted(values)
    if not values:
        return {"n": 0}
    return {"n": len(values), "median": statistics.median(values),
            "p95": values[math.ceil(.95 * len(values)) - 1], "min": values[0], "max": values[-1]}


def native(folder):
    records = [json.loads(p.read_text(encoding="utf-8")) for p in sorted(folder.glob("Scd-??.json"))]
    if not records:
        raise ValueError(f"No native records: {folder}")
    if len({r["sha256"] for r in records}) != 1 or len({r["qt"] for r in records}) != 1:
        raise ValueError("Native source/toolchain mismatch")
    fields = [f for r in records for c in r["cases"] for f in c["attributes"]]
    visible = [f for f in fields if f["returnCurrentValid"] and f["returnCurrentVisible"]]
    return {"rounds": len(records), "sha256": records[0]["sha256"], "qt": records[0]["qt"],
            "readyMs": stats([r["readyMs"] for r in records]),
            "peakWorkingSetBytes": stats([r["peakWorkingSet"] for r in records]),
            "returnIdentityUs": stats([v for r in records for v in r["returnUs"]]),
            "returnVisibleUsSuccessfulOnly": stats([f["returnVisibilityUs"] for f in visible]),
            "returns": len(fields), "visible": len(visible),
            "advancedTiming": "not collected by the frozen probe; functional assertions only"}


def unit_ui(folder):
    batch = json.loads((folder / "batch.json").read_text(encoding="utf-8-sig"))
    records = []
    for path in sorted(folder.glob("scale-*-round-??.log")):
        content = path.read_text(encoding="utf-8")
        if "0 failed" not in content or "FAIL!" in content:
            raise ValueError(f"Incomplete unit UI log: {path}")
        records.extend(json.loads(m) for m in re.findall(r"(\{[^\r\n]+\})", content) if '"detailVisibleUs"' in m)
    if len(records) != batch["Rounds"] * len(batch["Scales"]) * 2:
        raise ValueError(f"Expected both window sizes for every unit UI run: {folder}")
    groups = {}
    for record in records:
        if batch["ScdSha256"] and record["sha256"].lower() != batch["ScdSha256"].lower():
            raise ValueError("Unit UI source fingerprint mismatch")
        key = (record["local"], record["scale"], record["windowWidth"], record["windowHeight"])
        groups.setdefault(key, []).append(record)
    return {"batch": str(folder), "binarySha256": batch["ExecutableSha256"], "cases": [
        {"local": key[0], "scale": key[1], "width": key[2], "height": key[3], "sha256": rows[0]["sha256"],
         **{name: stats([r[name] for r in rows]) for name in
            ("detailVisibleUs", "graphVisibleUs", "returnVisibleUs", "summaryVisibleUs")}}
        for key, rows in groups.items()]}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--native", type=Path, required=True)
    parser.add_argument("--units", type=Path)
    parser.add_argument("--unit-ui", type=Path, nargs="+")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists():
        raise ValueError("Preserve previous summary; choose another output")
    result = {"percentile": "nearest rank ceil(0.95*n)", "current": native(args.native / "current")}
    if (args.native / "baseline").exists():
        result["baseline"] = native(args.native / "baseline")
        if any(result["current"][k] != result["baseline"][k] for k in ("sha256", "qt", "rounds")):
            raise ValueError("Comparison inputs differ")
        result["incrementPercent"] = {}
        for metric in ("readyMs", "peakWorkingSetBytes", "returnVisibleUsSuccessfulOnly"):
            result["incrementPercent"][metric] = {key: 100 * (result["current"][metric][key]
                / result["baseline"][metric][key] - 1) for key in ("median", "p95")}
    if args.units:
        units = []
        for p in sorted(args.units.glob("round-??.log")):
            entries = [json.loads(m) for m in re.findall(r"(\{[^\r\n]+\})", p.read_text(encoding="utf-8"))]
            units.extend(e for e in entries if "sha256" in e)
        if len(units) != 10 or any(e["sha256"] != result["current"]["sha256"] for e in units):
            raise ValueError("Expected ten matching completed unit probes")
        result["units"] = {"workerUs": stats([e["workerUs"] for e in units]),
                           "workUsed": stats([e["workUsed"] for e in units])}
    if args.unit_ui:
        result["unitUi"] = [unit_ui(folder) for folder in args.unit_ui]
    args.output.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps(result, ensure_ascii=True, indent=2))
