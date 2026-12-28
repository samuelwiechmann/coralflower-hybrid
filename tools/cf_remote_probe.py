#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Exercise the physical FM-1 over USB MIDI. Requires mido and python-rtmidi."""
import argparse
import struct
import time

import mido

PREFIX = (0x7D, 0x52, 0x46)


def command(code, body=b""):
    wire = list(PREFIX) + [code]
    for offset in range(0, len(body), 7):
        chunk = body[offset:offset + 7]
        wire.append(sum((byte >> 7) << i for i, byte in enumerate(chunk)))
        wire.extend(byte & 127 for byte in chunk)
    return mido.Message("sysex", data=wire)


def response(msg):
    if msg.type != "sysex" or msg.data[:3] != PREFIX or len(msg.data) < 4:
        return None, b""
    data = msg.data[4:]
    body = bytearray()
    for offset in range(0, len(data), 8):
        group = data[offset:offset + 8]
        if len(group) == 1:
            raise ValueError("Truncated RemoteFM1 message")
        body.extend(byte | (((group[0] >> i) & 1) << 7)
                    for i, byte in enumerate(group[1:]))
    return msg.data[3], body


def receive(port, code, timeout=2):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        for msg in port.iter_pending():
            received, body = response(msg)
            if received == code:
                return body
        time.sleep(0.003)
    raise TimeoutError(f"No reply to probe (expected 0x{code:02x})")


def probe(source, target, seconds):
    target.send(command(0x01, b"CF hybrid probe"))
    hello = receive(source, 0x41)
    if len(hello) < 67 or hello[:16].rstrip(b"\0") != b"RemoteFM1" or hello[16] != 2:
        raise ValueError("Unexpected HELLO reply")
    print("Discovered RemoteFM1 protocol 2.", flush=True)
    if hello[58]:
        raise RuntimeError("Device already has a remote session. Close its host first.")
    if seconds == 0:
        return
    try:
        target.send(command(0x10, struct.pack("<BH", 1, 3000)))
        receive(source, 0x46)
        target.send(command(0x13))
        panel = receive(source, 0x53)
        if len(panel) < 25 or not panel[24] & 1:
            raise ValueError("Session missing from panel snapshot")
        print("Turn a panel encoder to verify the return path.", flush=True)
        deadline = time.monotonic() + seconds
        next_poll = 0
        while time.monotonic() < deadline:
            if time.monotonic() >= next_poll:
                target.send(command(0x13))
                next_poll = time.monotonic() + 0.5
            for msg in source.iter_pending():
                if msg.type == "control_change" and msg.channel == 14 and 16 <= msg.control <= 22 and msg.value != 64:
                    print(f"Encoder {msg.control - 16} moved {msg.value - 64:+d} detents.")
                    return
            time.sleep(0.003)
        raise TimeoutError("No remote encoder event received")
    finally:
        target.send(command(0x10, bytes(3)))
        receive(source, 0x46)
        print("Session stopped. Play a chord locally to verify the handback.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", help="Exact MIDI input port name")
    parser.add_argument("--output", help="Exact MIDI output port name")
    parser.add_argument("--seconds", type=int, default=15,
                        help="Seconds to wait for encoder input, or 0 for discovery only")
    args = parser.parse_args()
    if not args.input and not args.output:
        print("Inputs:", *mido.get_input_names(), sep="\n  ")
        print("Outputs:", *mido.get_output_names(), sep="\n  ")
        return
    if not args.input or not args.output or args.seconds < 0:
        parser.error("Supply both port names and a nonnegative timeout")
    with mido.open_input(args.input) as source, mido.open_output(args.output) as target:
        probe(source, target, args.seconds)


if __name__ == "__main__":
    main()
