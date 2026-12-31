"""Build the synthetic load model and time independent loopback clients."""
import argparse
import json
import math
import os
from pathlib import Path
import re
import socket
import sys
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "iedsim_p0"))
from RunProbe import Process, listeners, local_tcp_rows, require


def fixture(path, mixed):
    source = Path(__file__).resolve().parents[2] / "fixtures" / "iedsim"
    xml = (source / ("MixedModel.scd" if mixed else "LoopbackModel.scd")).read_text(encoding="utf-8")
    # Base models compile to 55 and 21 leaves respectively. Add distinct scalar
    # objects to exercise the wire directory without array expansion.
    full, remainder = divmod(10000 - (55 if mixed else 21), 100)
    nodes = [f'<LN lnClass="GGIO" inst="{n+2}" lnType="LoadT"/>' for n in range(full)]
    nodes.append(f'<LN lnClass="GGIO" inst="{full+2}" lnType="TailT"/>')
    types = []
    for kind, count in (("LoadT", 100), ("TailT", remainder)):
        objects = "".join(f'<DO name="Ind{i+1}" type="LoadPoint"/>' for i in range(count))
        types.append(f'<LNodeType id="{kind}" lnClass="GGIO">{objects}</LNodeType>')
    types.append('<DOType id="LoadPoint" cdc="SPS"><DA name="stVal" fc="ST" bType="BOOLEAN"><Val>false</Val></DA></DOType>')
    xml = xml.replace("</LDevice>", "\n".join(nodes) + "</LDevice>")
    xml = xml.replace("</DataTypeTemplates>", "\n".join(types) + "</DataTypeTemplates>")
    path.write_text(xml, encoding="utf-8", newline="\n")


def stats(values):
    if not values:
        return None
    ordered = sorted(values)
    return {f"p{p}Ms": ordered[math.ceil(len(values)*p/100)-1] / 1e6 for p in (50, 95, 99, 100)}


def run(args):
    root = args.evidence.resolve()
    root.mkdir()
    model = root / "Load.scd"
    fixture(model, args.clients == 2)
    system = Path(os.environ["SystemRoot"])
    clean = dict(os.environ, PATH=os.pathsep.join((str(system / "System32"), str(system))))
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    peers = []
    with Process([args.server, str(model), str(port), str(args.clients), str(args.seconds)],
                 root / "server.log", clean) as host:
        try:
            require(host.read(timeout=60) == "MODEL fields=10000", "10k leaves")
            require(host.read(timeout=60).startswith("READY "), "10k server startup")
            require(listeners(port) == [(f"127.0.0.1:{port}", host.process.pid)], "listener")
            for n in range(args.clients):
                peers.append(Process([args.java, "-cp", args.classpath, "LoadClient",
                                      str(port), str(args.seconds), str(n)], root / f"peer-{n}.log"))
            for peer in peers:
                require(peer.read(timeout=90) == "READY", "retrieving the model")
            for peer in peers:
                peer.send("s")
            results = []
            for n, peer in enumerate(peers):
                timing = {"R": [], "W": [], "delay": []}
                while True:
                    line = peer.read(timeout=15)
                    if line.startswith("PASS "):
                        elapsed = int(line.split()[1]) / 1e9
                        break
                    require(line.startswith(("W ", "R ")), line)
                    kind, duration, delay = line.split()
                    timing[kind].append(int(duration))
                    timing["delay"].append(int(delay))
                peer.finish()
                require(len(timing["delay"]) == 20 * args.seconds, "request count")
                require(len(timing["W"]) == (args.seconds if n == 0 else 0), "report count")
                results.append({"client": n, "seconds": elapsed, "readCount": len(timing["R"]),
                                "reports": len(timing["W"]), "read": stats(timing["R"]),
                                "writeToReport": stats(timing["W"]), "dispatchDelay": stats(timing["delay"])})
            host.send("t")
            while True:
                line = host.read(timeout=10)
                if line.startswith("STOP "):
                    stop = int(line.split("=")[1])
                    break
            host.finish()
            require(stop <= 2000 and not any(r[2] == host.process.pid for r in local_tcp_rows(port)), "release")
        finally:
            for peer in peers:
                peer.close()
    samples = [dict((k, int(v)) for k, v in re.findall(r"(\w+)=(\d+)", line))
               for line in (root / "server.log").read_text().splitlines() if line.startswith("SAMPLE ")]
    report = {"modelLeaves": 10000, "clients": results, "stopMs": stop, "samples": len(samples),
              "handles": [min(s["handles"] for s in samples), max(s["handles"] for s in samples)],
              "workingSetBytes": [min(s["working"] for s in samples), max(s["working"] for s in samples)],
              "first": samples[0], "last": samples[-1]}
    with (root / "summary.json").open("x", encoding="utf-8") as output:
        print(json.dumps(report, indent=2), file=output)
    print(json.dumps(report))
    for peer in results:
        require(peer["read"]["p95Ms"] <= 100, "read p95")
        if peer["reports"]:
            require(peer["writeToReport"]["p95Ms"] <= 200, "report p95")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for param in ("server", "java", "classpath"):
        parser.add_argument("--" + param, required=True)
    parser.add_argument("--evidence", required=True, type=Path)
    parser.add_argument("--clients", type=int, required=True, choices=(1, 2))
    parser.add_argument("--seconds", type=int, required=True)
    run(parser.parse_args())
