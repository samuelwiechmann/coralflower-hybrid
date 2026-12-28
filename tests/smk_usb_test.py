#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Coral37 contributors
"""The SMK-37 over USB MIDI, end to end in the headless emulator: what goes out while Coral37 plays, the controller mode,
a host that does not read, a cable pulled out. A small host (class Host) keeps the notes it was told about: at the end
of every test none may be left on.

  tests/smk_run.sh builds build/host/cf_headless_smk first.
"""
import os
import random
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import smk_panel_test as sp                                             # noqa: E402
from smk_panel_test import check, pad                                   # noqa: E402

KEYS, PADS = 13, 12                                                     # the panel's channels while playing (0 = channel 1)
BTN = {n: 102 + i for i, n in enumerate(sp.LED)}


class Host:
    """What music software knows: the notes that are on, each control's value."""

    def __init__(self):
        self.on, self.cc, self.bend, self.double, self.stray = {}, {}, {}, [], []

    def take(self, msgs):
        for m in msgs:
            st, ch, a, b = m[0] >> 4, m[0] & 15, m[1] if len(m) > 1 else 0, m[2] if len(m) > 2 else 0
            if st == 9 and b:
                self.on[ch, a] = b
            elif st == 8 or st == 9:
                if self.on.pop((ch, a), None) is None:
                    self.stray.append((ch, a))
            elif st == 11:
                self.cc[ch, a] = b
            elif st == 14:
                self.bend[ch] = a | b << 7
        return self


def run(lines):
    """The script's mlog lines, each a list of messages, and its dumps, in order."""
    with tempfile.TemporaryDirectory() as d:
        with open(d + "/s", "w") as f:
            f.write("\n".join(lines) + "\n")
        r = subprocess.run([sp.EXE, d + "/s", d], capture_output=True, text=True, errors="replace", timeout=110)
        if r.returncode:
            raise SystemExit(f"emulator: exit {r.returncode}\n{r.stdout[-500:]}{r.stderr[-500:]}")
    logs = [[bytes.fromhex(x) for x in line.split()] for line in re.findall(r"^mlog:(.*)$", r.stdout, re.M)]
    dumps = [sp.parse(re.split(r"^mlog:", x, flags=re.M)[0]) for x in r.stdout.split("fm1_in: ")[1:]]
    return logs, dumps


def notes(msgs, ch, on=True):
    return [m[1] for m in msgs if m[0] == (0x90 if on else 0x80) + ch]


def ccs(msgs, ch, num):
    return [m[2] for m in msgs if m[0] == 0xB0 + ch and m[1] == num]


def t_play():
    s = ["wait 1000", "mlog", pad("MIN", 90), "skey A3 100", "wait 200", "mlog", "skey A3 0", pad("MIN", 0), "wait 100", "mlog",
         pad("SNARE", 80), pad("SNARE", 0), "mlog", "sbtn FX", "sturn K5 2", "wait 100", "sfader 2 40", "mlog",
         "swheel pitch 640", "swheel mod 474", "spedal down", "mlog", "swheel pitch 536", "spedal up", "wait 100", "mlog"]
    g, _ = run(s)
    boot, chord, end, drum, ctl, wh, rest = g
    check("usb: the mode is said at the start, nothing else", boot == [b"\xBD\x03\x00"], boot)
    check("usb: the key alone on channel 14, with its touch", notes(chord, KEYS) == [57] and
          80 < [m for m in chord if m[0] == 0x9D][0][2] < 120, chord)
    check("usb: the pad on 13, with pressure", notes(chord, PADS) == [sp.PADN.index("MIN") + 44] and
          any(m[0] == 0xAC for m in chord), chord)
    check("usb: the chord on 1, its bass on 2", {n % 12 for n in notes(chord, 0)} == {9, 0, 4} and
          [n % 12 for n in notes(chord, 1)] == [9], chord)
    check("usb: all of it ends", not Host().take(chord + end).on, end)
    check("usb: a drum by hand on 10 and its pad on 13", notes(drum, 9) == [38] and notes(drum, PADS) == [sp.PADN.index("SNARE") + 44], drum)
    check("usb: a button 127 and 0; a knob its clicks; a fader its place", ccs(ctl, KEYS, BTN["FX"]) == [127, 0] and
          sum(v - 64 for v in ccs(ctl, KEYS, 24)) == 2 and abs(ccs(ctl, KEYS, 29)[-1] - 40) < 3, ctl)
    h = Host().take(wh)
    check("usb: the wheels and the pedal, on the chord and as they are", h.bend == {0: 16383, 1: 16383, KEYS: 16383} and
          h.cc[0, 74] == 127 and h.cc[KEYS, 1] == 127 and h.cc[KEYS, 64] == 127 and (0, 64) not in h.cc, (h.bend, h.cc))
    h.take(rest)
    check("usb: .. and back to rest", set(h.bend.values()) == {8192} and h.cc[KEYS, 64] == 0, h.bend)


def t_hang():
    """Random playing for a while with everything, then hands off and PATCH: the host has no note left."""
    def one(seed):
        r, s, down, pads = random.Random(seed), ["wait 1000"], set(), set()
        for _ in range(160):
            x = r.random()
            if x < 0.45:
                k = r.randrange(37)
                s.append(f"skey {k} {0 if k in down else r.randrange(20, 127)}")
                down ^= {k}
            elif x < 0.65:
                p = r.randrange(1, 17)
                s.append(f"spad {p} {0 if p in pads else r.randrange(20, 127)}")
                pads ^= {p}
            elif x < 0.9:
                s.append("sbtn " + r.choice(["ARP", "CHORD", "SCALE", "PLAY", "REC", "OCT+", "OCT-", "SEQ", "PATCH", "<", ">", *EXTRA]))
            else:
                s.append(r.choice(["spedal down", "spedal up", "sturn K2 1", "sturn K5 -1", "shold REPEAT down", "shold REPEAT up",
                                   "swheel pitch 640", "swheel pitch 536", "usb hold", "usb read", "wait 700", *extra_lines()]))
        s += ["usb read", STOP, "spedal up", "shold REPEAT up", "swheel pitch 536"] + [f"skey {k} 0" for k in down] + [f"spad {p} 0" for p in pads]
        s += ["sbtn PATCH", "wait 1500", "mlog", "dump"]
        g, d = run(s)
        h = Host().take(g[0])
        return seed, h.on, h.stray, d[0]["gated"], len(g[0]), {b for c, b in h.bend.items()}
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(8) as ex:
        r = list(ex.map(one, range(24)))
    print("  messages in each run:", " ".join(str(x[4]) for x in r))
    check("usb: 24 random sessions, some with a host that stops reading: no note left on", all(not x[1] for x in r),
          [x[:2] for x in r if x[1]])
    check("usb: .. none in the keyboard either", all(not x[3] for x in r), [(x[0], x[3]) for x in r if x[3]])
    check("usb: .. and the pitch at rest", all(x[5] <= {8192} for x in r), [(x[0], x[5]) for x in r])


def extra_lines():
    return [START, "wait 300", STOP]


EXTRA = ["BT", "BT", "BT"]


def t_blocked():
    s = ["wait 1000", pad("MAJ"), "skey C4 100", "wait 100", "mlog", "usb hold", "sbtn PLAY", "sbtn ARP", "wait 6000", "dump", "skey C4 0",
         pad("MAJ", 0), "sbtn PLAY", "sbtn ARP", "wait 300", "dump", "usb read", "wait 200", "mlog", "skey E4 100", "wait 60", "mlog", "skey E4 0",
         "wait 60", "mlog"]
    g, d = run(s)
    a, b, c, e = g
    check("blocked: nobody reads for 6 s, the keyboard plays on", d[0]["play"]["rhythm"] == "on" and d[0]["chord"][1] == "1" and
          not d[1]["gated"], (d[0]["play"], d[1]["gated"]))
    check("blocked: the program that reads again gets no old notes, only their ends and the state", not [m for m in b if m[0] >> 4 == 9]
          and len(b) < 40 and b[0] == b"\xBD\x03\x00", b)
    check("blocked: no note is left on", not Host().take(a + b).on, b)
    check("blocked: and playing goes on", notes(c, KEYS) == [64] and not Host().take(c + e).on, c)
    # the cable out while a chord sounds, in again
    g, d = run(["wait 1000", pad("MIN"), "skey D4 100", "mlog", "usb off", "wait 200", "dump", "skey D4 0", "usb on", "wait 100", "skey E4 90",
                "wait 60", "skey E4 0", pad("MIN", 0), "wait 100", "mlog", "dump"])
    h = Host().take(g[1])
    check("cable out: the chord plays on; in again: only what is played then", len(d[0]["gated"]) == 4 and not h.on and not h.stray and
          not d[1]["gated"], (d[0]["gated"], h.on, h.stray))


def t_echo():
    """Music software that sends everything straight back."""
    s = ["wait 1000", pad("MIN"), "skey A3 100", "mlog", "dump"]
    g, _ = run(s)
    back = [f"mraw {m[0]:02X} {m[1]:02X} {m[2]:02X}" for m in g[0] if len(m) == 3]
    s = ["wait 1000", pad("MIN"), "skey A3 100", *back, "wait 100", "mlog", "dump", "skey A3 0", pad("MIN", 0),
         *[f"mraw {m[0] & 0x8F:02X} {m[1]:02X} 00" for m in g[0] if m[0] >> 4 == 9], "wait 200", "mlog", "dump"]
    g2, d = run(s)
    check("echo: what comes straight back is not played again", len(d[0]["gated"]) == 4 and len(notes(g2[0], 0)) == len(notes(g[0], 0)),
          (d[0]["gated"], g2[0]))
    check("echo: and nothing hangs", not d[1]["gated"] and not Host().take(g2[0] + g2[1]).on, d[1]["gated"])
    g, d = run(["wait 1000", "mnote 60 100 3", "wait 100", "dump", "mnote 60 0 3", "wait 100", "mraw BD 03 7F", "wait 60", "mlog", "dump"])
    check("a note from a program still plays; CC 3 on channel 14 asks for the state", d[0]["gated"] == [60] and not d[1]["gated"] and
          g[0][-1] == b"\xBD\x03\x00" and any(m[0] == 0xED for m in g[0]), g[0])


def t_controller():
    s = ["wait 1000", "sbtn >", pad("MIN"), "skey A3 100", "sbtn PLAY", "wait 500", "shold BT down", "wait 20", "mlog", "dump", "shold BT up", "wait 100",
         "wait 3000", "dump",
         "skey A3 0", pad("MIN", 0), "wait 100", "mlog",                    # what was held is let go: nothing
         "skey C3 60", "skey C6 120", "wait 100", "dump", "skey C3 0", "skey C6 0", "mlog"]
    s += [x for p in range(1, 17) for x in (f"spad {p} 100", f"spad {p} 0")] + ["mlog"]
    s += [f"sbtn {b}" for b in sp.LED if b not in ("BT", "PATCH")] + ["mlog"]
    s += [f"sturn K{k} 2" for k in range(1, 9)] + ["sturn K8 -90", "mlog"] + [f"sfader {f} 100" for f in range(1, 5)] + ["mlog"]
    s += ["swheel pitch 445", "swheel mod 474", "spedal down", "wait 60", "mlog", "dump"]
    s += ["sbtn OCT-", "skey C4 90", "sbtn OCT+", "skey C4 0", "mlog", "skey E4 90", pad("KICK"), "sbtn BT", "wait 100", "mlog", "dump",
          "skey E4 0", pad("KICK", 0), "wait 100", "mlog", "skey C4 90", "wait 60", "dump", "mlog"]
    g, d = run(s)
    enter, held, keys, pads, btns, knobs, faders, wheels, octs, leave, off, again = g
    h = Host().take(enter)
    check("controller: BT; what sounded ends for the host, only then the new mode is said", not h.on and enter[-1] == b"\xBD\x03\x01", enter[-6:])
    check("controller: BT's light is on; the notes and the rhythm end, their sound dies away", d[0]["controller"] == 1 and
          "BT" in sp.lit(d[0]) and not d[0]["gated"] and d[0]["play"]["rhythm"] == "off" and sum(d[1]["voices"]) == 0,
          (sp.lit(d[0]), d[0]["gated"], d[1]["voices"]))
    check("controller: letting go what was held before sends nothing", held == [], held)
    check("controller: keys on channel 1 with their touch, no sound here", notes(keys, 0) == [48, 84] and not Host().take(keys).on and
          not d[2]["gated"] and sum(d[2]["voices"]) == 0 and keys[1][2] > keys[0][2] + 30, keys)
    check("controller: the pads on channel 10, from 36 at the lower left", notes(pads, 9) == [44 + i for i in range(8)] + [36 + i for i in range(8)]
          and any(m[0] == 0xA9 for m in pads) and all(m[0] & 15 == 9 for m in pads), pads)
    check("controller: every button its own number", [(m[1], m[2]) for m in btns] ==
          [(BTN[b], v) for b in sp.LED if b not in ("BT", "PATCH") for v in (127, 0)], btns)
    check("controller: every knob its number and a value from 0 to 127", {m[1] for m in knobs} == set(range(20, 28)) and
          ccs(knobs, 0, 27)[-1] == 0 and all(ccs(knobs, 0, 20 + k)[-1] > 64 for k in range(7)), knobs)
    check("controller: every fader its number", [ccs(faders, 0, 28 + i)[-1:] for i in range(4)] == [ccs(faders, 0, 28)[-1:]] * 4, faders)
    h = Host().take(wheels)
    check("controller: wheels and pedal: pitch bend, CC 1, CC 64", h.bend == {0: 0} and h.cc == {(0, 1): 127, (0, 64): 127}, (h.bend, h.cc))
    check("controller: OCTAVE moves the keys by octaves; a key held ends on its own note", notes(octs, 0) == [48] and
          notes(octs, 0, False) == [48], octs)
    h = Host().take(leave)
    check("controller: BT again: what is held ends, the wheels and the pedal rest, then playing goes on as before", not h.on and
          h.cc[0, 1] == 0 and h.cc[0, 64] == 0 and h.cc[KEYS, 3] == 0 and d[4]["controller"] == 0 and d[4]["sound"] == d[0]["sound"], leave)
    check("controller: .. a key held over the change does nothing until it is pressed again", off == [] and not d[4]["gated"] and
          60 in d[5]["gated"] and notes(again, 0) == [60], (off, d[5]["gated"]))
    s = ["wait 1000", "sbtn BT", "skey C4 90", "sturn K1 5", "wait 200", "sbtn PATCH", "wait 100", "mlog", "dump", "sbtn BT", "shold ARP down",
         "sbtn BT", "wait 1500", "dump", "shold ARP up", "wait 60", "dump", "mlog"]
    g, d = run(s)
    check("controller: PATCH leaves it for the start; K1 left the volume alone", not Host().take(g[0]).on and d[0]["controller"] == 0 and
          d[0]["popup"][0] == "Start" and d[0]["master"] == 123, (d[0]["popup"], d[0]["master"]))
    check("controller: a button held over the change opens nothing", d[1]["screen"] == "HOME" and d[2]["play"]["arp"] == "0" and
          Host().take(g[1]).cc[0, BTN["ARP"]] == 0, d[1]["screen"])
    # the change at every moment of a rhythm with the arpeggiator, a take and the pedal
    s = ["wait 1000"]
    for i in range(12):
        s += ["sbtn PLAY", "sbtn ARP", "spedal down", pad("MAJ"), f"skey {20 + i} 100", f"wait {330 + 37 * i}", *(["sbtn REC", "wait 90"] if i % 3 == 0 else []),
              "sbtn BT", "wait 400", "mlog", "dump", f"skey {20 + i} 0", pad("MAJ", 0), "spedal up", "skey C4 90", "wait 30", "sbtn BT", "wait 60", "mlog",
              "skey C4 0", "wait 30", "dump", "sbtn PATCH"]
    g, d = run(s)
    h, left = Host(), []
    for m in g:
        h.take(m)
        left.append(dict(h.on))
    check("controller: 24 changes in the middle of rhythm, arpeggio, takes and pedal: nothing hangs", not any(left) and
          not any(x["gated"] for x in d) and all(x["controller"] == 1 and x["play"]["rec"] == "0" for x in d[::2]), left)
    # changes while the host does not read
    s = ["wait 1000", pad("MIN"), "skey A3 90", "wait 60", "mlog", "usb hold", "wait 900", "sbtn BT", "skey C4 90", "wait 900", "skey A3 0", pad("MIN", 0),
         "usb read", "wait 100", "mlog", "skey C4 0", "wait 30", "skey D4 90", "skey D4 0", "wait 60", "mlog"]
    g, _ = run(s)
    check("controller: the change while nobody reads: the ends come when it is read again", not Host().take(g[0] + g[1]).on and
          notes(g[2], 0) == [62] and not Host().take(g[2]).on, g[1:])


def sx(cmd, body=b""):
    """A RemoteFM1 message as a host sends it (docs/PROTOCOL.md: 7 bits in 8), as a script line."""
    out = bytearray([0xF0, 0x7D, 0x52, 0x46, cmd])
    for i in range(0, len(body), 7):
        g = body[i:i + 7]
        out += bytes([sum((x >> 7) << j for j, x in enumerate(g))]) + bytes(x & 127 for x in g)
    return "msx " + (out + b"\xF7").hex().upper()


def answers(msgs):
    """The keyboard's RemoteFM1 messages: (command, body)."""
    r = []
    for m in msgs:
        if m[:4] == b"\xF0\x7D\x52\x46" and m[-1] == 0xF7:
            b, w = bytearray(), m[5:-1]
            for i in range(0, len(w), 8):
                b += bytes(x | (w[i] >> j & 1) << 7 for j, x in enumerate(w[i + 1:i + 8]))
            r.append((m[4], bytes(b)))
    return r


def events(msgs):
    return [tuple(m) for m in msgs if len(m) == 3 and m[0] in (0x9F, 0x8F, 0x9E, 0x8E, 0xBE) and not (m[0] == 0xBE and m[1] in (7, 39))]


def midi_in(msgs):
    b = b"".join(x for c, x in answers(msgs) if c == 0x54)
    return [tuple(b[i:i + 3]) for i in range(0, len(b), 3)]


START, STOP, HELLO = sx(0x10, bytes([1, 0xB8, 0x0B])), sx(0x10, b"\0"), sx(1)
ALIVE = sx(0x11, bytes(45))
FM1_BTN = ["OCT-", "OCT+", "FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"]


def t_remote():
    red = sx(0x12, bytes([1, 0, 1, 1, 0, 0, 240, 240, 1, 0xF8, 0]))
    s = ["wait 1000", HELLO, "wait 60", "mlog", pad("MIN"), "skey A3 100", "sbtn PLAY", "wait 700", "mlog", START, "wait 60", "mlog", "dump",
         "skey A3 0", pad("MIN", 0), "wait 60", "mlog",
         "skey F3 40", "skey G5 120", "skey F3 0", "skey G5 0", "wait 60", "mlog", sx(0x14, b"\3"), "wait 60", "mlog",
         "skey F3 40", "skey G5 120", "skey F3 0", "skey G5 0", "wait 60", "mlog",
         "skey C3 50", "skey E3 60", "skey G#5 70", "skey C6 80", "skey C3 0", "skey E3 0", "skey G#5 0", "skey C6 0", "wait 60", "mlog", red]
    s += [x for p in range(1, 17) for x in (f"spad {p} {30 + p * 5}", f"spad {p} 0")] + ["wait 60", "mlog", ALIVE]
    s += [f"sbtn {b}" for b in sp.LED[4:]] + ["wait 60", "mlog", ALIVE]
    s += [f"sturn K{k} 3" for k in range(2, 9)] + ["wait 60", "mlog", ALIVE, "sbtn <", "wait 60", "mlog", "sbtn >", "sbtn >", "wait 60", "mlog"]
    s += ["sfader 1 40", "wait 60", "mlog", ALIVE, "swheel pitch 640", "swheel mod 474", "spedal down", "sbtn KNOBBANK", "sbtn FADERBANK",
          "wait 60", "mlog", ALIVE, "sturn K1 4", "wait 60", "mlog", "dump"]
    led = bytearray(45)                                                   # by column: lit, mid, dim, faint; bit 2 << row
    led[10] |= 4                                                          # PLAY, red
    led[3] |= 16                                                          # F3 lit, F#3 (no pad), G3 mid, A3 faint
    led[2] |= 16
    led[11 + 5] |= 16
    led[33 + 7] |= 16
    s += [sx(0x11, bytes(led)), "wait 60", "dump", "swheel pitch 536", "spedal up", STOP, "wait 100", "mlog", "dump",
          "skey C4 90", "wait 60", "mlog", "dump", "skey C4 0"]
    g, d = run(s)
    (hello, play, start, let, fixed, touch, vel, outer, pads, btns, encs, left, right, fader, wheels, master, stop, after) = g
    h = dict(answers(hello)).get(0x41, b"")
    check("remote: HELLO is answered as an FM-1's: protocol 2, 240 x 240, version, TOUCH and MIDI_IN", len(h) == 67 and h[:9] == b"RemoteFM1"
          and h[16] == 2 and h[43:51] == b"FM-1_930" and h[51:55] == bytes([240, 0, 240, 0]) and h[55] | h[56] << 8 == 0x66C | 0
          and h[58] == 0, h.hex())
    a = answers(start)
    check("remote: a session starts with ACK, then the panel; what sounded ends for the host", [c for c, _ in a[:2]] == [0x46, 0x53] and
          a[1][1][24] & 1 and a[1][1][:6] == bytes(6) and not Host().take(play + start).on, a[:3])
    check("remote: this keyboard is silent then", d[0]["remote"] == 1 and sum(d[1]["voices"]) == 0 and not d[0]["gated"], d[0]["voices"])
    check("remote: a key held before the session is no key of the host's", events(let) == [], let)
    check("remote: the keys F3 to G5 are the FM-1's 27; velocity 100 until it is asked for", events(fixed) ==
          [(0x9F, 53, 100), (0x9F, 79, 100), (0x8F, 53, 0), (0x8F, 79, 0)], fixed)
    v = events(vel)
    check("remote: TOUCH: said back, then the real velocity", answers(touch)[0][1][24] == 7 and [x[:2] for x in v] ==
          [(0x9F, 53), (0x9F, 79), (0x8F, 53), (0x8F, 79)] and 10 < v[0][2] < 60 < v[1][2], v)
    o = midi_in(outer)
    check("remote: the outer ten keys go to the host as MIDI", [x[:2] for x in o] == [(0x90, 48), (0x90, 52), (0x90, 80), (0x90, 84),
          (0x80, 48), (0x80, 52), (0x80, 80), (0x80, 84)] and not events(outer), o)
    white = [53, 55, 57, 59, 60, 62, 64, 65, 67, 69, 71, 72, 74, 76, 77, 79]
    e = events(pads)
    check("remote: the pads are the white keys in reading order, with their velocity", [x[1] for x in e if x[0] == 0x9F] == white and
          len(e) == 32 and e[0][2] < e[-2][2], e)
    want = ["OCT-", "OCT+", "FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"]
    check("remote: the buttons by place", events(btns) == [x for b in want for x in ((0x9E, FM1_BTN.index(b), 127), (0x8E, FM1_BTN.index(b), 0))],
          events(btns))
    tot = {}
    for x in events(encs):
        tot[x[1]] = tot.get(x[1], 0) + x[2] - 64
    check("remote: K2 to K8 are SELECT, ALGORITHM, PRESETS, KNOB 1 to 4", list(tot) == [16, 17, 22, 18, 19, 20, 21] or
          tot == {16 + i: 3 for i in range(7)}, tot)
    check("remote: < and > one click of SELECT", sum(x[2] - 64 for x in events(left)) == -1 and sum(x[2] - 64 for x in events(right)) == 2,
          (left, right))
    check("remote: a fader turns its KNOB, a click every 4 steps", {x[1] for x in events(fader)} == {18} and
          sum(x[2] - 64 for x in events(fader)) in (9, 10), events(fader))
    o = midi_in(wheels)
    check("remote: wheels, pedal and the two bank buttons as MIDI", (0xE0, 127, 127) in o and (0xB0, 1, 127) in o and (0xB0, 64, 127) in o and
          [x for x in o if x[1] in (110, 111)] == [(0xB0, 110, 127), (0xB0, 110, 0), (0xB0, 111, 127), (0xB0, 111, 0)], o)
    m = [x[1] * 0 + x[2] for x in master if x[0] == 0xBE and x[1] == 7]
    check("remote: K1 is MASTER", m and m[-1] == (123 + 96) * 16 >> 7 and d[1]["master"] == 219, m)
    check("remote: the lights are the host's", sp.lit(d[2]) == {"PLAY"} and
          [max(bytes.fromhex(x)) for x in d[2]["pads"]] == [100, 24, 7] + [0] * 13, (sp.lit(d[2]), d[2]["pads"]))
    check("remote: the end: ACK, the keyboard's own screen, volume and sound again", 0x46 in dict(answers(stop)) and d[3]["remote"] == 0 and
          d[3]["master"] == 123 and d[3]["screen"] == "HOME" and d[3]["play"]["rhythm"] == "off" and d[3]["sound"] == d[0]["sound"] and
          b"\xBD\x03\x00" in stop, (d[3]["popup"], d[3]["master"]))
    check("remote: and it plays", 60 in d[4]["gated"] and notes(after, KEYS) == [60], d[4]["gated"])


def t_vanish():
    beat = [x for _ in range(8) for x in ("wait 1000", ALIVE)]
    s = ["wait 1000", sx(0x10, b"\1"), *beat, "dump", "skey A3 90", "sbtn PLAY", "wait 4500", "dump", "wait 700", "mlog", "dump",   # no keepalive asked
         "skey A3 0", "skey C4 90", "wait 60", "dump", "skey C4 0",
         START, "skey A3 90", pad("MAJ"), "wait 3200", "dump", "skey A3 0", pad("MAJ", 0),                                 # 3 s asked
         START, "wait 60", "mlog", "skey A3 90", "usb hold", "wait 1500", "swheel mod 474", "skey C3 90", "sturn K5 40", "wait 2500", "dump",
         "skey A3 0", "skey C3 0", "skey E4 90", "wait 100", "dump", "skey E4 0", "usb read", "wait 300", "mlog",
         START, "skey A3 90", "usb off", "wait 60", "dump", "skey A3 0", "skey C4 90", "wait 60", "dump", "skey C4 0", "usb on", "wait 60"]
    g, d = run(s)
    check("host gone: with LEDS every second the session lasts; 5 s without, it ends by itself", [x["remote"] for x in d[:3]] == [1, 1, 0],
          [x["remote"] for x in d])
    check("host gone: its key ends for the host, and the keyboard plays", not Host().take(g[0]).on and d[3]["gated"] == [60], d[3]["gated"])
    check("host gone: 3 s when it asked for 3 s", d[4]["remote"] == 0 and not d[4]["gated"], d[4]["gated"])
    check("host gone and nobody reads: it ends and plays all the same", d[5]["remote"] == 0 and d[6]["gated"] == [64], d[6]["gated"])
    check("host gone and nobody reads: nothing hangs when somebody reads again", not Host().take(g[1] + g[2]).on, g[2][-20:])
    check("cable out in a session: it ends at once, and the keyboard plays", d[7]["remote"] == 0 and d[8]["gated"] == [60], d[8]["gated"])
    # from the controller mode, from a take, from NOTE REPEAT and the check; a session over a session
    s = ["wait 1000", "sbtn BT", "skey C4 90", START, "wait 60", "dump", "skey C4 0", STOP, "wait 60", "mlog", "dump",
         pad("MAJ"), "shold REPEAT down", "skey C4 90", "sbtn REC", "wait 900", START, "wait 60", "skey C4 0", pad("MAJ", 0), "shold REPEAT up", "wait 60",
         START, "skey D4 90", "shold SEQ down", START, "wait 60", "skey D4 0", "shold SEQ up", "wait 60", STOP, "wait 200", "mlog", "dump", "skey E4 90", "wait 400", "dump", "skey E4 0",
         "sbtn GLOBE", "sbtn <", "sbtn PARA", "dump", START, STOP, "wait 60", "dump", "mlog"]
    g, d = run(s)
    check("session from the controller mode: it ends there, back to playing", d[0]["remote"] == 1 and d[0]["controller"] == 0 and
          d[1]["remote"] == 0 and d[1]["controller"] == 0 and not Host().take(g[0]).on, d[1])
    check("session over NOTE REPEAT and a take, twice: back as before them", d[2]["play"]["repeat"] == "0" and d[2]["play"]["arp"] == "0" and
          d[2]["play"]["rec"] == "0" and d[2]["play"]["rhythm"] == "off" and not d[2]["gated"] and d[3]["gated"] == [64] and
          not Host().take(g[0] + g[1]).on, (d[2]["play"], d[3]["gated"]))
    check("session over the hardware check: the main screen after it", d[4]["check"] == 1 and d[5]["check"] == 0 and d[5]["screen"] == "HOME",
          d[5]["screen"])


def t_probe():
    """A program that only asks who is there (every page that looks for an FM-1 does) changes nothing."""
    g, d = run(["wait 1000", pad("MIN"), "skey A3 90", "sbtn PLAY", "wait 300", "dump", *[x for _ in range(20) for x in (HELLO, sx(0x13), "wait 50")], "dump",
                sx(0x10), sx(0x55, b"abc"), "msx F07D5246F7", "msx F07D524610817FF7", "wait 50", "dump", "mlog"])
    check("remote: a question alone changes nothing: the chord and the rhythm go on", all(x["remote"] == 0 and len(x["gated"]) >= 4 and
          x["play"]["rhythm"] == "on" for x in d) and len(answers(g[0])) == 40, [x["gated"] for x in d])


def t_steady():
    """The same playing with the cable out, with a program that reads and with one that does not: the same sound, sample
    for sample (arpeggio, rhythm, wheels, pads, knobs), so neither the notes' moments nor their voices depend on USB."""
    snd = {}
    for how in ("off", "read", "hold"):
        s = ["wait 1000", f"usb {how}", "wait 50", "sbtn PLAY", "sbtn ARP", pad("MAJ"), "skey C4 90", "wait 200", "wav on"]
        for i in range(10):
            s += ["wait 230", f"swheel pitch {500 + 12 * i}", f"swheel mod {520 + 10 * i}", pad("SNARE", 60 + 5 * i), pad("SNARE", 0), "sturn K5 -3",
                  f"skey {20 + i} 80", "wait 90", f"skey {20 + i} 0", "sfader 4 " + str(10 * i), "spedal down", "wait 100", "spedal up"]
        with tempfile.TemporaryDirectory() as d:
            with open(d + "/s", "w") as f:
                f.write("\n".join(s) + "\nwav off\n")
            subprocess.run([sp.EXE, d + "/s", d], capture_output=True, timeout=110, check=True)
            with open(d + "/out.wav", "rb") as f:
                snd[how] = f.read()
    check("steady: the sound is the same with no cable, with a reader, with one that does not read", len(snd["off"]) > 500000 and
          snd["off"] == snd["read"] == snd["hold"], [len(x) for x in snd.values()])


def t_settings():
    s = ["wait 1000", "sbtn GLOBE", "sbtn >", "skey C4 90", "wait 60", "sturn K5 -1", "wait 60", "skey C4 0", "wait 100", "mlog",
         "skey D4 90", "skey D4 0", "wait 60", "mlog"]
    g, _ = run(s)
    check("MIDI OUT switched off while a key sounds: it ends, then nothing more goes out", not Host().take(g[0]).on and not g[1], g)


if __name__ == "__main__":
    for t in (t_play, t_controller, t_remote, t_vanish, t_probe, t_steady, t_blocked, t_echo, t_settings, t_hang):
        t()
    print("SMK USB TEST FAILED" if sp.bad else "smk usb test passed")
    sys.exit(sp.bad != 0)
