"""Drive the loopback-only server and the independent Beanit client."""
import argparse
import os
from pathlib import Path
from queue import Empty, Queue
import re
import socket
import subprocess
from threading import Thread
from time import monotonic


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


class Process:
    def __init__(self, argv, log, env=None):
        self.log = log
        self.lines = Queue()
        self.process = subprocess.Popen(
            argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
            env=env, creationflags=subprocess.CREATE_NO_WINDOW,
        )
        self.reader = Thread(target=self._collect, daemon=True)
        self.reader.start()

    def _collect(self):
        with self.log.open("x", encoding="utf-8", newline="\n") as stream:
            for line in self.process.stdout:
                stream.write(line)
                stream.flush()
                self.lines.put(line.strip())
        self.lines.put(None)

    def read(self, timeout=6):
        try:
            line = self.lines.get(timeout=timeout)
        except Empty as error:
            raise RuntimeError(f"Timed out waiting for {self.log.name}") from error
        require(line is not None, f"Process ended early. See {self.log}")
        return line

    def expect(self, prefix):
        line = self.read()
        require(line.startswith(prefix), f"Expected {prefix!r}; found {line!r} in {self.log}")
        return line

    def send(self, command):
        self.process.stdin.write(command)
        self.process.stdin.flush()

    def finish(self):
        require(self.process.wait(timeout=6) == 0, f"Process failed. See {self.log}")
        self.reader.join(timeout=2)

    def close(self):
        if self.process.poll() is None:
            self.process.kill()
            self.process.wait(timeout=6)
        self.reader.join(timeout=2)
        self.process.stdin.close()
        self.process.stdout.close()

    def __enter__(self):
        return self

    def __exit__(self, *_exc):
        self.close()


def local_tcp_rows(port):
    result = subprocess.run(
        [str(Path(os.environ["SystemRoot"]) / "System32/netstat.exe"), "-ano"],
        capture_output=True, check=True, timeout=5, creationflags=subprocess.CREATE_NO_WINDOW,
    )
    found = []
    for line in result.stdout.decode("ascii", errors="replace").splitlines():
        fields = line.split()
        if len(fields) == 5 and fields[0] == "TCP" and fields[1].endswith(f":{port}"):
            found.append((fields[1], fields[2], int(fields[4])))
    return sorted(found)


def listeners(port):
    return [(local, pid) for local, remote, pid in local_tcp_rows(port)
            if remote in {"0.0.0.0:0", "[::]:0"}]


def check_stopped(server, port):
    result = server.expect("STOP ")
    metrics = {key: int(value) for key, value in re.findall(r"(\w+)=(\d+)", result)}
    require(metrics["ms"] <= 2000, f"Stop outside 2s budget: {result}")
    require(all(pid != server.process.pid for _, _, pid in local_tcp_rows(port)),
            "a probe-owned TCP socket remains after stop")
    return metrics


def run(args):
    evidence = args.evidence.resolve()
    evidence.mkdir()
    logs = []
    system = Path(os.environ["SystemRoot"])
    clean = dict(os.environ, PATH=os.pathsep.join((str(system / "System32"), str(system))))
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as occupied:
        occupied.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        occupied.bind(("127.0.0.1", 0))
        occupied.listen()
        port = occupied.getsockname()[1]
        endpoint = f"127.0.0.1:{port}"
        with Process([args.server, str(port)], evidence / "server.log", clean) as server:
            server.expect("READY")
            server.send("s")
            conflict = server.expect("START ")
            require(listeners(port) == [(endpoint, os.getpid())],
                    "conflicting server unexpectedly obtained a listener")
            server.send("t")
            server.expect("STOP ")
            require(listeners(port) == [(endpoint, os.getpid())], "probe affected existing listener")
            logs.append(f"Occupied port: library={conflict.split()[-1]}, owned listener absent")
            occupied.close()
            require(not listeners(port), "test socket did not release")

            expected = [(endpoint, server.process.pid)]
            samples = []
            for trial in range(1, 4):
                server.send("s")
                server.expect("START ")
                require(listeners(port) == expected, "listener differs from exact IPv4 loopback")
                with socket.socket() as other_address:
                    other_address.settimeout(1)
                    try:
                        other_address.connect(("127.0.0.2", port))
                    except TimeoutError:
                        alternate_result = "timeout"
                    except OSError as error:
                        require(error.winerror in {10051, 10061, 10065},
                                f"unexpected alternate loopback result: {error}")
                        alternate_result = f"Winsock {error.winerror}"
                    else:
                        raise RuntimeError("connected via the non-selected loopback address")
                with Process([args.java, "-cp", args.classpath, "IedSimProbeClient", str(port)],
                             evidence / f"client-{trial}.log") as client:
                    started = monotonic()
                    while True:
                        line = client.read(timeout=6)
                        require(monotonic() - started < 20, "client trial exceeded 20s")
                        if line == "UPDATE_QUALITY":
                            server.send("q")
                            server.expect("QUALITY")
                            client.send("q\n")
                        elif line == "STOP_WITH_ASSOCIATION":
                            server.send("t")
                            metrics = check_stopped(server, port)
                            require(metrics["active"] == 1, "no active association at stop")
                            require(metrics["connected"] == 1, "unexpected connection callback count")
                            require(metrics["accepted"] == 3 and metrics["rejected"] == 1,
                                    "unexpected write callback counts")
                            samples.append(metrics)
                            client.expect("ASSOCIATION_CLOSED")
                            client.finish()
                            break
                logs.append(f"Trial {trial}: exact listener {expected}; "
                            f"alternate address not connected ({alternate_result}); {metrics}")

            for _ in range(args.cycles):
                server.send("s")
                server.expect("START ")
                require(listeners(port) == expected, "restart did not restore exact listener")
                server.send("t")
                samples.append(check_stopped(server, port))
            handles = sorted({sample["handles"] for sample in samples})
            require(len(handles) == 1, f"handle count varied across stopped sessions: {handles}")
            logs.append(f"{args.cycles} additional cycles; stopped handles={handles}; "
                        f"max stop/destroy={max(sample['ms'] for sample in samples)} ms")
            server.send("x")
            server.finish()
            require(not listeners(port), "listener remains after exit")

    with (evidence / "summary.log").open("x", encoding="utf-8", newline="\n") as output:
        for line in logs:
            print(line, flush=True)
            print(line, file=output)
        print("PASS", file=output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--java", required=True, type=Path)
    parser.add_argument("--classpath", required=True)
    parser.add_argument("--evidence", required=True, type=Path)
    parser.add_argument("--cycles", default=30, type=int)
    run(parser.parse_args())
