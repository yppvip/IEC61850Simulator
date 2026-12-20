"""Independent, read-only XML reconciliation for the Task5 local SCD gate.

The project trace is produced with IEC61850_VIRTUAL_TRACE_EVIDENCE=1.
This script checks the lexical candidate profile of that local file; it does
not implement the production resolver or establish an explicit binding.
The JSON output contains engineering identities and stays in local build/.
"""

import argparse
from collections import Counter, defaultdict
from dataclasses import dataclass, field
import hashlib
import json
from pathlib import Path
import re
from xml.parsers import expat


SCL = "http://www.iec.ch/61850/2003/SCL"


@dataclass
class Node:
    tag: str
    attrs: dict
    line: int
    parent: "Node | None"
    children: list = field(default_factory=list)

    def ancestor(self, *tags):
        node = self
        while node and node.tag not in tags:
            node = node.parent
        return node

    def children_of(self, tag):
        return [child for child in self.children if child.tag == tag]


def parse_xml(data):
    parser = expat.ParserCreate(namespace_separator="|")
    stack, nodes = [], []

    def start(qname, attrs):
        namespace, _, tag = qname.rpartition("|")
        node = Node(tag if namespace == SCL else qname, attrs, parser.CurrentLineNumber,
                    stack[-1] if stack else None)
        if stack:
            stack[-1].children.append(node)
        stack.append(node)
        nodes.append(node)

    def end(_):
        stack.pop()

    def reject_doctype(*_):
        raise ValueError("DTD is outside this local reconciliation profile")

    parser.StartElementHandler = start
    parser.EndElementHandler = end
    parser.StartDoctypeDeclHandler = reject_doctype
    parser.ExternalEntityRefHandler = lambda *_: 0
    parser.Parse(data, True)
    return [node for node in nodes if not node.ancestor("Private")]


def owner_identity(node):
    ied = node.ancestor("IED")
    ap = node.ancestor("AccessPoint")
    server = node.ancestor("Server")
    ld = node.ancestor("LDevice")
    ln = node.ancestor("LN0", "LN")
    return {
        "ied": ied.attrs["name"], "ap": ap.attrs["name"], "serverLine": server.line,
        "ld": ld.attrs["inst"], "ln": "".join(ln.attrs.get(k, "") for k in ("prefix", "lnClass", "inst")),
        "lnLine": ln.line,
    }


def source_key(attrs, ied):
    return (ied, *(attrs.get(key, "") for key in ("ldInst", "prefix", "lnClass", "lnInst", "doName", "daName")))


def only(nodes):
    if len(nodes) != 1:
        raise ValueError(f"Expected one structural declaration, observed {len(nodes)}")
    return nodes[0]


def template_evidence(ln, member, templates):
    ln_type = only(templates[("LNodeType", ln.attrs["lnType"])])
    do_names = member.attrs["doName"].split(".")
    current = only([node for node in ln_type.children_of("DO") if node.attrs.get("name") == do_names[0]])
    trace = [{"tag": "LNodeType", "line": ln_type.line}, {"tag": "DO", "line": current.line}]
    for name in do_names[1:]:
        object_type = only(templates[("DOType", current.attrs["type"])])
        current = only([node for node in object_type.children_of("SDO") if node.attrs.get("name") == name])
        trace.append({"tag": "SDO", "line": current.line})
    object_type = only(templates[("DOType", current.attrs["type"])])
    trace.append({"tag": "DOType", "line": object_type.line, "cdc": object_type.attrs.get("cdc", "")})
    da_names = member.attrs.get("daName", "").split(".")
    if da_names != [""]:
        current = only([node for node in object_type.children_of("DA") if node.attrs.get("name") == da_names[0]])
        trace.append({"tag": "DA", "line": current.line, "fc": current.attrs.get("fc", ""), "bType": current.attrs.get("bType", "")})
        for name in da_names[1:]:
            data_type = only(templates[("DAType", current.attrs["type"])])
            current = only([node for node in data_type.children_of("BDA") if node.attrs.get("name") == name])
            trace.append({"tag": "BDA", "line": current.line, "bType": current.attrs.get("bType", "")})
    return trace


def reconcile(nodes):
    by_tag = defaultdict(list)
    for node in nodes:
        by_tag[node.tag].append(node)
    logical_nodes, templates, network = defaultdict(list), defaultdict(list), defaultdict(list)
    for ln in by_tag["LN"] + by_tag["LN0"]:
        identity = owner_identity(ln)
        key = (identity["ied"], identity["ld"], ln.attrs.get("prefix", ""),
               ln.attrs.get("lnClass", ""), ln.attrs.get("inst", ""))
        logical_nodes[key].append(ln)
    for tag in ("LNodeType", "DOType", "DAType"):
        for node in by_tag[tag]:
            templates[(tag, node.attrs["id"])].append(node)
    for tag, service in (("GSE", "GOOSE"), ("SMV", "SV")):
        for node in by_tag[tag]:
            ap = node.ancestor("ConnectedAP")
            if ap:
                network[(ap.attrs["iedName"], ap.attrs["apName"], node.attrs["ldInst"],
                         node.attrs["cbName"], service)].append(node)

    occurrences, missing_network = Counter(), []
    by_signal = defaultdict(list)
    streams = [node for node in by_tag["GSEControl"] if node.attrs.get("type") == "GOOSE"] + by_tag["SampledValueControl"]
    for control in streams:
        service = "GOOSE" if control.tag == "GSEControl" else "SV"
        identity = owner_identity(control)
        endpoints = network[(identity["ied"], identity["ap"], identity["ld"], control.attrs["name"], service)]
        if not endpoints:
            missing_network.append({"publisher": identity, "controlLine": control.line,
                                    "control": control.attrs["name"], "service": service})
        ln = control.ancestor("LN0", "LN")
        dataset = only([node for node in ln.children_of("DataSet") if node.attrs["name"] == control.attrs["datSet"]])
        for ordinal, member in enumerate(dataset.children_of("FCDA"), 1):
            key = source_key(member.attrs, identity["ied"])
            source_ln = only([candidate for candidate in logical_nodes[key[:5]]
                              if candidate.ancestor("Server") is control.ancestor("Server")])
            occurrences[service] += 1
            by_signal[key].append((control, dataset, member, ordinal, service, source_ln, endpoints))

    rows = []
    for ext in by_tag["ExtRef"]:
        if ext.attrs.get("serviceType") or any(ext.attrs.get(key) for key in ("srcLDInst", "srcPrefix", "srcLNClass", "srcLNInst", "srcCBName")):
            raise ValueError("This independent candidate profile expects no explicit service/source control")
        key = source_key(ext.attrs, ext.attrs["iedName"])
        only(logical_nodes[key[:5]])
        control, dataset, member, ordinal, service, ln, endpoints = only(by_signal[key])
        rows.append({"inputLine": ext.line, "memberLine": member.line, "controlLine": control.line,
                     "ordinal": ordinal, "service": service, "publisherFc": member.attrs["fc"],
                     "receiver": owner_identity(ext), "publisher": owner_identity(control),
                     "signal": owner_identity(ln), "extRef": ext.attrs, "fcda": member.attrs,
                     "dataSetLine": dataset.line, "controlName": control.attrs["name"],
                     "dataSetName": dataset.attrs["name"], "templateEvidence": template_evidence(ln, member, templates),
                     "networkLines": [node.line for node in endpoints], "expectedState": "unique candidate"})
    return rows, missing_network, occurrences, by_tag


def manual_checklist(rows, missing_network):
    selected = {row["inputLine"]: row for row in rows if row["inputLine"] in (9429, 10663, 117328)}
    groups = defaultdict(list)
    for row in rows:
        groups[(row["controlLine"], row["memberLine"], row["ordinal"])].append(row)
    fans = []
    for service in ("GOOSE", "SV"):
        candidates = [group for group in groups.values() if len(group) > 1 and group[0]["service"] == service]
        group = next((group for group in candidates if any(row["inputLine"] in selected for row in group)), None)
        if group is None:
            group = min(candidates, key=lambda item: (len(item), item[0]["inputLine"]))
        for row in group:
            selected[row["inputLine"]] = row
        fans.append([row["inputLine"] for row in group])
    for service in ("GOOSE", "SV"):
        while sum(row["service"] == service for row in selected.values()) < 4:
            choices = [row for row in rows if row["service"] == service and row["inputLine"] not in selected]
            row = max(choices, key=lambda item: (item["receiver"]["ap"] not in {r["receiver"]["ap"] for r in selected.values()},
                                                item["publisher"]["ap"] not in {r["publisher"]["ap"] for r in selected.values()}))
            selected[row["inputLine"]] = row
    while len(selected) < 12:
        row = next(row for row in rows if row["inputLine"] not in selected)
        selected[row["inputLine"]] = row
    return {"status": "pending independent human review", "inputs": [
        {**row, "review": "pending"} for row in sorted(selected.values(), key=lambda row: row["inputLine"])],
        "fanoutInputLines": fans, "missingNetworkControls": [{**row, "review": "pending"} for row in missing_network]}


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("source", type=Path)
    args.add_argument("trace", type=Path)
    args.add_argument("output", type=Path)
    options = args.parse_args()
    source_bytes = options.source.read_bytes()
    sha = hashlib.sha256(source_bytes).hexdigest()
    rows, missing, occurrences, by_tag = reconcile(parse_xml(source_bytes))
    pattern = r"virtual trace (\d+) (\d+) (\d+) (\d+) (GOOSE|SV) (\w+)"
    text = options.trace.read_text(encoding="utf-8-sig")
    project = Counter((int(a), int(b), int(c), int(d), e, f) for a, b, c, d, e, f in re.findall(pattern, text))
    independent = Counter((row["inputLine"], row["memberLine"], row["controlLine"], row["ordinal"], row["service"], row["publisherFc"]) for row in rows)
    project_missing = {int(line) for line in re.findall(r"virtual missing endpoint (\d+)", text)}
    independent_missing = {row["controlLine"] for row in missing}
    pairs = {(row["publisher"]["ied"], row["receiver"]["ied"], row["service"]) for row in rows}
    summary = {"sha256": sha, "ied": len(by_tag["IED"]), "accessPoint": len(by_tag["AccessPoint"]),
               "server": len(by_tag["Server"]), "extRef": len(rows), "candidateCounts": dict(Counter(row["service"] for row in rows)),
               "outputOccurrences": dict(occurrences), "devicePairs": len(pairs), "networkDeclarations": len(by_tag["GSE"]) + len(by_tag["SMV"]),
               "missingNetwork": sorted(independent_missing), "matched": sum((project & independent).values()),
               "projectRows": sum(project.values()), "xmlRows": len(rows), "sameRelationKeys": project == independent,
               "sameMissingNetwork": project_missing == independent_missing,
               "sourceUnchanged": hashlib.sha256(options.source.read_bytes()).hexdigest() == sha}
    output = {"summary": summary, "reviewChecklist": manual_checklist(rows, missing)}
    with options.output.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(output, stream, ensure_ascii=False, indent=2)
        stream.write("\n")
    print(json.dumps(summary, ensure_ascii=False))
    if not all((summary["sameRelationKeys"], summary["sameMissingNetwork"], summary["sourceUnchanged"], len(rows) == 190)):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
