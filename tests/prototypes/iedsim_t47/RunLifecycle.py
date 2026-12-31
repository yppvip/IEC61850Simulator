"""Check OS listener ownership and release for 100 fresh loopback lifecycles."""
import argparse
import json
import os
from pathlib import Path
import socket
import sys
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "iedsim_p0"))
from RunProbe import Process, check_stopped, listeners, require


def run(server, evidence):
    evidence.mkdir()
    system = Path(os.environ["SystemRoot"])
    clean = dict(os.environ, PATH=os.pathsep.join((str(system / "System32"), str(system))))
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    results = []
    with Process([str(server), str(port)], evidence / "server.log", clean) as host:
        host.expect("READY")
        for cycle in range(110):
            host.send("s")
            host.expect("START ")
            require(listeners(port) == [(f"127.0.0.1:{port}", host.process.pid)], "listener")
            host.send("t")
            result = check_stopped(host, port)
            require(result["ms"] <= 2000, "stop budget")
            results.append(result)
            if cycle == 9:
                time.sleep(1)
        host.send("x")
        host.finish()
        require(not listeners(port), "listener after process exit")
    measured = results[10:]
    handles = [row["handles"] for row in measured]
    summary = {"warmup": results[:10], "cycles": measured, "minHandles": min(handles),
               "maxHandles": max(handles), "maxStopMs": max(row["ms"] for row in measured)}
    with (evidence / "summary.json").open("x", encoding="utf-8") as output:
        json.dump(summary, output, indent=2)
    print({k: v for k, v in summary.items() if k not in ("warmup", "cycles")})
    require(min(handles) == max(handles), "handle count varied")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", type=Path)
    parser.add_argument("evidence", type=Path)
    args = parser.parse_args()
    run(args.server.resolve(), args.evidence.resolve())
