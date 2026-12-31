"""Decode preview frames from QtTest output without importing the publisher."""
import argparse
from pathlib import Path
import re
import struct


def check(condition, description):
    if not condition:
        raise ValueError(description)


def tlvs(data):
    fields = []
    while data:
        check(len(data) >= 2, "truncated tag")
        tag, size = data[:2]
        data = data[2:]
        if size >= 128:
            width = size - 128
            check(width in (1, 2) and len(data) >= width, "invalid length")
            size = int.from_bytes(data[:width], "big")
            data = data[width:]
            check(size >= 128 and (width == 1 or size > 255), "noncanonical length")
        check(len(data) >= size, "truncated value")
        fields.append((tag, data[:size]))
        data = data[size:]
    return fields


def decode(raw, slow):
    check(raw[:6] == bytes.fromhex("010ccd010002" if slow else "010ccd010001"), "destination")
    check(raw[6:12] == bytes.fromhex("020000000001"), "preview source")
    pos = 12
    if not slow:
        check(raw[pos:pos+4] == bytes.fromhex("8100802a"), "VLAN priority and ID")
        pos += 4
    kind, app, size, reserved1, reserved2 = struct.unpack_from(">5H", raw, pos)
    check(kind == 0x88b8 and app == (67 if slow else 66), "EtherType or network APPID")
    check(size == len(raw) - pos - 2 and size <= 1500, "length")
    check(reserved1 == (0x8000 if slow else 0) and reserved2 == 0, "simulation")
    pdu = tlvs(raw[pos+10:])
    check(len(pdu) == 1 and pdu[0][0] == 0x61, "GOOSE PDU")
    fields = tlvs(pdu[0][1])
    check([tag for tag, value in fields] == list(range(128, 139)) + [171], "field order")
    values = dict(fields)
    name = b"Slow" if slow else b"Fast"
    check(values[128] == b"LAB_DOMAIN/LLN0$GO$" + name, "GoCBRef")
    check(values[130] == b"LAB_DOMAIN/LLN0$" + (b"Feedback" if slow else b"Events"), "dataset")
    check(values[131] == b"LAB_" + name.upper(), "GoID")
    check(len(values[132]) == 8 and values[132][-1] == 0x3f, "UTC quality")
    check(values[135] == (b"\0" if slow else b"\xff") and values[137] == b"\0", "test and ndsCom")
    check(values[136] == (b"\2" if slow else b"\7"), "confRev")
    members = tlvs(values[171])
    check(int.from_bytes(values[138], "big") == len(members), "member count")
    check([tag for tag, value in members] == ([131, 145] if slow else [131, 135, 132]), "member order")
    check(members[0][1] in (b"\0", b"\xff"), "Boolean")
    if slow:
        check(len(members[1][1]) == 8 and members[1][1][-1] == 0x3f, "timestamp")
    else:
        check(members[1][1][:1] == b"\x08" and members[2][1] == b"\x03\0\0", "float or quality")
    return values, members


def run(log):
    frames = re.findall(r"FRAME (initial|repeat|slow|event) ([0-9a-f]+)", log.read_text(encoding="utf-8"))
    check([name for name, raw in frames] == ["initial", "repeat", "slow", "event"], "frame evidence")
    snapshots = {}
    for name, raw in frames:
        fields, members = decode(bytes.fromhex(raw), name == "slow")
        numbers = tuple(int.from_bytes(fields[tag], "big") for tag in (133, 134, 129))
        check(numbers == {"initial": (1, 0, 20), "repeat": (1, 1, 40),
                          "slow": (1, 0, 40), "event": (2, 0, 20)}[name], "stNum/sqNum/TTL")
        check(members[0][1] == (b"\xff" if name == "event" else b"\0"), "status")
        if name != "slow":
            check(struct.unpack(">f", members[1][1][1:])[0] == (2.5 if name == "event" else 1.5), "setpoint")
        snapshots[name] = (fields[132], fields[171])
        print(name, "stNum/sqNum/TTL", numbers, "bytes", len(raw) // 2)
    check(snapshots["initial"] == snapshots["repeat"], "retransmission changed snapshot")
    check(snapshots["initial"][0] != snapshots["event"][0], "event timestamp")
    print("PASS: offline GOOSE frame decoding")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    run(parser.parse_args().log)
