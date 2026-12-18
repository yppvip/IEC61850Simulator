"""Exercise the product MMS service through a separately implemented client."""
import argparse
import os
from pathlib import Path
import socket
import sys
import re

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "iedsim_p0"))
from RunProbe import Process, check_stopped, listeners, require


def run(args):
    evidence = args.evidence.resolve()
    evidence.mkdir()
    logs = []
    system = Path(os.environ["SystemRoot"])
    clean = dict(os.environ, PATH=os.pathsep.join((str(system / "System32"), str(system))))
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as occupant:
        occupant.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        occupant.bind(("127.0.0.1", 0))
        occupant.listen()
        port = occupant.getsockname()[1]
        endpoint = f"127.0.0.1:{port}"
        with Process([args.server, str(port)], evidence / "server.log", clean) as host:
            host.expect("READY")
            host.send("s")
            host.expect("FAULT port-in-use")
            require(listeners(port) == [(endpoint, os.getpid())], "port collision affected existing server")
            occupant.close()
            require(not listeners(port), "test port did not release")
            expected = [(endpoint, host.process.pid)]
            results = []
            for trial in range(1, 4):
                host.send("s")
                host.expect("START ")
                require(listeners(port) == expected, "incorrect listener scope")
                with socket.socket() as alternative:
                    alternative.settimeout(1)
                    try:
                        alternative.connect(("127.0.0.2", port))
                    except (TimeoutError, ConnectionRefusedError):
                        pass
                    else:
                        raise RuntimeError("alternate address connected")
                with Process([args.java, "-cp", args.classpath, "IedSimMmsInteropClient", str(port)],
                             evidence / f"client-{trial}.log") as client:
                    burst = None
                    while True:
                        line = client.read(timeout=15)
                        if line == "FORCE":
                            host.send("f")
                            host.expect("FORCED")
                            client.send("f")
                        elif line == "UNFORCE":
                            host.send("u")
                            host.expect("UNFORCED")
                            client.send("u")
                        elif line == "UPDATE_QUALITY":
                            host.send("q")
                            host.expect("QUALITY")
                            client.send("q")
                        elif line.startswith("BURST "):
                            burst = {key: int(value) for key, value in re.findall(r"(\w+)=(\d+)", line)}
                        elif line == "STOP_WITH_ASSOCIATION":
                            host.send("t")
                            result = check_stopped(host, port)
                            require(burst and burst["accepted"] + burst["rejected"] == 240, "burst evidence")
                            require(result["active"] == 1 and result["accepted"] == 10 + burst["accepted"], "active stop or write count")
                            require(result["rate"] == burst["rejected"] and result["reads"] > 0, "rate and read audit")
                            require(result["gi"] == 2 and result["created"] >= 4, "RCB audit")
                            results.append(result)
                            client.expect("ASSOCIATION_CLOSED")
                            client.finish()
                            break
                logs.append(f"Trial {trial} exact listener={expected}; {result}")
                logs.append(f"Trial {trial} write burst: {burst}")

            require(sum(result["rate"] for result in results) > 0, "no trial reached the write-rate budget")

            for _ in range(args.cycles):
                host.send("s")
                host.expect("START ")
                require(listeners(port) == expected, "restart listener")
                host.send("t")
                results.append(check_stopped(host, port))
            handles = sorted({result["handles"] for result in results})
            require(len(handles) == 1, f"resource count varied: {handles}")
            logs.append(f"{args.cycles} additional cycles, handles={handles}, max stop={max(x['ms'] for x in results)} ms")
            host.send("x")
            host.finish()
            require(not listeners(port), "listener after process exit")
    with (evidence / "summary.log").open("x", encoding="utf-8", newline="\n") as output:
        for line in logs:
            print(line, file=output)
            print(line)
        print("PASS", file=output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", type=Path, required=True)
    parser.add_argument("--java", type=Path, required=True)
    parser.add_argument("--classpath", required=True)
    parser.add_argument("--evidence", type=Path, required=True)
    parser.add_argument("--cycles", type=int, default=30)
    run(parser.parse_args())
