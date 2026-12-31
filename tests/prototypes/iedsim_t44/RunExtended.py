"""Independent client exercise of the extended loopback service."""
import argparse
import os
from pathlib import Path
import socket
import sys
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "iedsim_p0"))
from RunProbe import Process, check_stopped, listeners, require


def run(args):
    root = args.evidence.resolve()
    root.mkdir()
    system = Path(os.environ["SystemRoot"])
    clean = dict(os.environ, PATH=os.pathsep.join((str(system / "System32"), str(system))))
    results = []
    for profile in (("multi",) if args.goose_preview else ("multi", "buffered")):
        server_profile = "goose" if args.goose_preview else profile
        with socket.socket() as probe:
            probe.bind(("127.0.0.1", 0))
            port = probe.getsockname()[1]
        with Process([args.server, str(port), server_profile], root / f"{profile}-server.log", clean) as host:
            host.expect("READY")
            host.send("s")
            host.expect("START ")
            require(listeners(port) == [(f"127.0.0.1:{port}", host.process.pid)], "listener")
            with Process([args.java, "-cp", args.classpath, "ExtendedClient", str(port), profile],
                         root / f"{profile}-client.log") as client:
                while True:
                    line = client.read(timeout=15)
                    if line == "CONTROL_OK":
                        host.send("c")
                        if args.goose_preview:
                            require(host.expect("GOOSE ") == "GOOSE commit=2 stNum=2 stopped=Fast active=Slow", "control preview")
                        require(host.expect("CONTROL ") == "CONTROL direct=1 sbo=1 directRev=1 sboRev=1", "exact runtime feedback")
                        client.send("c")
                    elif line == "DISCONNECTED":
                        time.sleep(.3)
                        host.send("v")
                        host.expect("UPDATED")
                        time.sleep(.3)
                        client.send("v")
                    elif line == "FILL_BUFFER":
                        time.sleep(.3)
                        host.send("n")
                        require(host.read(timeout=12) == "BURST", "burst complete")
                        host.send("b")
                        overflow = host.expect("BUFFER ")
                        require(int(overflow.split("overflow=")[1].split()[0]) > 0, "buffer overflow")
                        client.send("n")
                    elif line == "WAIT_EXPIRY":
                        time.sleep(10.8)
                        client.send("e")
                    elif line == "PASS":
                        client.finish()
                        break
                if profile == "buffered":
                    host.send("b")
                    require(int(host.expect("BUFFER ").split("purge=")[1]) >= 2, "purge audit")
            host.send("t")
            results.append((profile, check_stopped(host, port)))
            host.send("x")
            host.finish()
    with (root / "summary.log").open("x", encoding="utf-8") as out:
        for result in results:
            print(result, file=out)
            print(result)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True)
    parser.add_argument("--java", required=True)
    parser.add_argument("--classpath", required=True)
    parser.add_argument("--evidence", required=True, type=Path)
    parser.add_argument("--goose-preview", action="store_true")
    run(parser.parse_args())
