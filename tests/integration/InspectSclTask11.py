"""Explicit local, read-only planning inventory; not a product semantic validator."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
from xml.parsers import expat


def inspect(path):
    data = path.read_bytes()
    parser = expat.ParserCreate(namespace_separator="|")
    nodes, stack = [], []

    def start(tag, attrs):
        node = dict(tag=tag, attrs=attrs, line=parser.CurrentLineNumber, children=[], text="")
        if stack:
            nodes[stack[-1]]["children"].append(len(nodes))
        stack.append(len(nodes))
        nodes.append(node)

    def end(_tag):
        stack.pop()

    def text(value):
        if stack:
            nodes[stack[-1]]["text"] += value

    def reject(*_args):
        raise ValueError("DTD/external entities are disabled")

    parser.StartElementHandler, parser.EndElementHandler = start, end
    parser.CharacterDataHandler = text
    parser.StartDoctypeDeclHandler = reject
    parser.ExternalEntityRefHandler = reject
    parser.Parse(data, True)
    namespace = "http://www.iec.ch/61850/2003/SCL|"
    result = {"bytes": len(data), "sha256": hashlib.sha256(data).hexdigest(),
              "rootVersion": {k: nodes[0]["attrs"].get(k) for k in ("version", "revision", "release")},
              "fields": {}, "definitions": []}
    for field in ("SIUnit", "multiplier"):
        selected = [n for n in nodes if n["tag"] == namespace + "DAI" and n["attrs"].get("name") == field]
        values, flags = Counter(), Counter()
        missing = 0
        for node in selected:
            vals = [nodes[c]["text"] for c in node["children"] if nodes[c]["tag"] == namespace + "Val"]
            missing += not vals
            values.update(vals)
            flags.update([str((node["attrs"].get("valKind"), node["attrs"].get("valImport")))])
        result["fields"][field] = {"instances": len(selected), "noVal": missing,
                                   "values": dict(values), "flags": dict(flags)}
    for node in nodes:
        if node["tag"] in (namespace + "DA", namespace + "BDA") and node["attrs"].get("name") in ("units", "SIUnit", "multiplier"):
            result["definitions"].append({"line": node["line"], "attrs": node["attrs"],
                                          "vals": [nodes[c]["text"] for c in node["children"] if nodes[c]["tag"] == namespace + "Val"]})
    if hashlib.sha256(path.read_bytes()).hexdigest() != result["sha256"]:
        raise ValueError("Source changed during inventory")
    return result


if __name__ == "__main__":
    args = argparse.ArgumentParser()
    args.add_argument("--source", required=True)
    args.add_argument("--output", required=True)
    options = args.parse_args()
    output = Path(options.output)
    if output.exists():
        raise ValueError("Preserve existing evidence; choose another output")
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(inspect(Path(options.source)), ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
