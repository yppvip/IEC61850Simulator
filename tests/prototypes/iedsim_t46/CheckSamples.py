"""Validate the offline fixture from encoded Ethernet bytes, independent of Qt."""
import argparse
import math
from pathlib import Path
import re
import struct


def check(ok, label):
    if not ok:
        raise ValueError(label)


def read_tlv(data, tag):
    check(len(data) >= 2 and data[0] == tag, f"tag {tag:02x}")
    length = data[1]
    start = 2
    if length & 128:
        size = length & 127
        check(size in (1, 2) and len(data) >= start + size, "BER length")
        length = int.from_bytes(data[2:2 + size], "big")
        check(length >= 128 and (size == 1 or length > 255), "nonminimal BER length")
        start += size
    end = start + length
    check(end <= len(data), "truncated TLV")
    return data[start:end], data[end:]


def only(data, tag):
    body, tail = read_tlv(data, tag)
    check(not tail, "unexpected trailing bytes")
    return body


def frame(data, tagged=True):
    check(data[:6] == bytes.fromhex("010ccd040001" if tagged else "010ccd040002"), "destination")
    check(data[6:12] == bytes.fromhex("020000000001"), "memory source")
    start = 12
    if tagged:
        check(data[12:16] == bytes.fromhex("8100802a"), "VLAN and priority")
        start += 4
    ether, app, size, reserved, reserved2 = struct.unpack_from(">5H", data, start)
    check(ether == 0x88ba and app == (0x4001 if tagged else 0x4002), "SV and APPID")
    check(size == len(data) - start - 2 and not reserved and not reserved2, "header")
    count, sequence = read_tlv(only(data[start+10:], 0x60), 0x80)
    check(count == b"\x01", "one ASDU")
    asdu = only(only(sequence, 0xa2), 0x30)
    name, asdu = read_tlv(asdu, 0x80)
    counter, asdu = read_tlv(asdu, 0x82)
    revision, asdu = read_tlv(asdu, 0x83)
    sync, asdu = read_tlv(asdu, 0x85)
    check(name == (b"LAB_SV_1" if tagged else b"LAB_SV_2"), "svID")
    check(len(counter) == 2 and revision == struct.pack(">I", 1 if tagged else 2), "smpCnt and ConfRev")
    check(sync == b"\x00", "unsynchronized")
    words = struct.unpack(">iIiIiIiI", only(asdu, 0x87))
    return int.from_bytes(counter, "big"), words[::2], words[1::2]


def run(path, log):
    raw = path.read_bytes()
    entries = dict(re.findall(r"SV_(INITIAL|UNTAGGED|GAP) ([a-f0-9]+)", log.read_text(encoding="utf-8")))
    size = len(bytes.fromhex(entries["INITIAL"]))
    check(size == 92 and len(raw) == 4001 * size, "complete 4001-frame evidence")
    check(raw[:size] == bytes.fromhex(entries["INITIAL"]), "initial")
    check(frame(bytes.fromhex(entries["UNTAGGED"]), False)[0] == 0, "untagged")
    gap, values, quality = frame(bytes.fromhex(entries["GAP"]))
    check(gap == 5 and values[3] == 2147483647 and quality[3] == 5, "gap and overflow")
    phases = (0, -120, 120)
    maximum = [0.0] * 3
    sine = [0.0] * 3
    cosine = [0.0] * 3
    for i in range(4001):
        count, values, quality = frame(raw[i*size:(i+1)*size])
        check(count == i % 4000, f"smpCnt at {i}")
        check(quality == (0, 2048, 4096, 1) and values[3] == -12345, "quality and fixed word")
        angle = math.tau * i / 80
        for k, phase in enumerate(phases):
            reference = 100000 * math.sqrt(2) * math.sin(angle + math.radians(phase))
            maximum[k] = max(maximum[k], abs(values[k] - reference))
            if i < 4000:
                sine[k] += values[k] * math.sin(angle)
                cosine[k] += values[k] * math.cos(angle)
    for k, phase in enumerate(phases):
        rms = math.hypot(sine[k], cosine[k]) / (2000 * 1000 * math.sqrt(2))
        measured = math.degrees(math.atan2(cosine[k], sine[k]))
        print(f"phase={phase} rms={rms:.9f} A angle={measured:.9f} deg maxError={maximum[k]:.9f} LSB")
        check(maximum[k] <= 0.500001 and abs(rms - 100) < .001 and abs(measured - phase) < .001, "fit")
    print("PASS 4001 frames, 92 bytes each, count 0..3999..0, fixed -12345, quality, gap, untagged")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    run(args.binary, args.log)
