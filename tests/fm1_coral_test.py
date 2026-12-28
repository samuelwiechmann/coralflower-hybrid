#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Coral37 contributors
"""Coral37's sounds and controls on the FM-1, end to end in the headless emulator (tools/emu/cf_headless.sh): the list
of sounds, the cats' and dogs' calls on the black keys, HOME held for its sound and back, GLIDE, the loudness; and the
flash of Hybrid-3 (the commit BASE, built here as well) taken over by this version, and back.

  sh tools/emu/cf_headless.sh must have built build/host/cf_headless; tests/smk_run.sh does.
"""
import array
import math
import os
import random
import re
import subprocess
import sys
import tempfile
import wave
from concurrent.futures import ThreadPoolExecutor

BASE = "d866b6debddc1930f87d1a56a9251483113fc127"
EXE, OLD = "build/host/cf_headless", "build/host/cf_headless_hybrid3"
NAMES = sys.argv[1:]
out, bad = [], 0


def check(what, ok, more=""):
    global bad
    bad += not ok
    print(f"fm1 coral: {what:<92} {'ok' if ok else 'FAIL ' + str(more)[:400]}")


def build_old():
    with tempfile.TemporaryDirectory() as d:
        tar = subprocess.run(["git", "archive", BASE, "tools", "tests", "firmware"], capture_output=True, check=True).stdout
        subprocess.run(["tar", "-x", "-C", d], input=tar, check=True)
        subprocess.run(["cc", "-O2", "-w", "-std=gnu11", "-Itools/emu/web/compat", "-I" + os.path.abspath("build/gen"), "-Ifirmware/src",
                        "-DEMU_WEB", '-DFELUCCA_VERSION="CoralFlower dev"', "-o", os.path.abspath(OLD), "tools/emu/web/emu_web.c",
                        "tools/emu/cf_headless.c"], cwd=d, check=True)


def run(lines, flash=None, wav=False, exe=EXE):
    with tempfile.TemporaryDirectory() as d:
        with open(d + "/s", "w") as f:
            f.write("\n".join(lines) + "\n")
        env = dict(os.environ)
        if flash:
            env["CF_FLASH"] = flash
        r = subprocess.run([exe, d + "/s", d], capture_output=True, text=True, errors="replace", env=env, timeout=110)
        if r.returncode:
            raise SystemExit(f"emulator: exit {r.returncode}\n{r.stdout[-500:]}{r.stderr[-500:]}")
        pcm = None
        if wav:
            with wave.open(d + "/out.wav") as w:
                pcm = array.array("h", w.readframes(w.getnframes()))[::2]
        return [parse(x) for x in r.stdout.split("fm1_in: ")[1:]], pcm


def parse(t):
    one = lambda p: re.search(p, t)[1]
    lst = lambda name: re.search(rf"{name} list \(\d+, at (\d+)\): (.*)", t)
    return {
        "text": t, "screen": one(r"screen (.+?)  algo"), "algo": int(one(r"algo (\d)")),
        "sound": one(r"sounds: chord (.*?) \("), "bass": one(r"sounds: chord .*? \(.*?\) bass (.*?) \("),
        "chords": lst("chord")[2].split(", "), "at": int(lst("chord")[1]), "basses": lst("bass")[2].split(", "),
        "gated": [[int(x) for x in line.split()] for line in re.findall(r"part \d gated:([ \d]*)", t)],
        "voices": [int(x) for x in re.findall(r"part \d: engine \d+ voices (\d+)", t)],
        "single": int(one(r"sounding \d single (\d)")), "buttons": int(one(r"buttons ([0-9A-F]+) notes"), 16),
        "glide": int(one(r"octave -?\d+ glide (\d+)")),
        "edits": re.search(r"edits chord (\S+) (\S) (\w+) bass (\S+) (\S) (\w+)", t).groups(),
        "own": one(r"pattern sounds \(current .\):(.*)").strip(), "stores": one(r"tweak stores:(.*)").strip(),
        "playing": int(one(r"playing (\d)")),
        "caps": dict(zip(range(27), [c.rsplit("/", 1) for c in one(r"caps: (.*)").replace(" /", " -/").split()])),
    }


BLACK = [k for k in range(27) if (53 + k) % 12 in (1, 3, 6, 8, 10)]
WHITE = [k for k in range(27) if k not in BLACK]
HOLD_HOME = ["hold HOME down", "wait 1200", "hold HOME up", "wait 60"]


def tap(k, ms=60):
    return [f"key {k} down", f"wait {ms}", f"key {k} up", "wait 40"]


def pick(i, now=4):                               # the sound at place i of the list (a new unit's: 4, ORGAN)
    return [f"turn PRESETS {i - now}", "wait 100"]


def t_list():
    (a,), _ = run(["wait 300", "dump"], exe=OLD)
    (b,), _ = run(["wait 300", "dump"])
    n = len(a["chords"])
    check(f"the {n} chord sounds and {len(a['basses'])} basses of Hybrid-3 keep their numbers", b["chords"][:n] == a["chords"] and
          b["basses"] == a["basses"], b["chords"][:n])
    check("after them: RHODES, GRAND PIANO, CAT, DOG", b["chords"][n:] == ["FM RHODES", "REC GRAND PIANO", "REC CAT", "REC DOG"], b["chords"][n:])
    check("a new unit starts as before", (a["sound"], a["bass"], a["algo"], a["at"]) == (b["sound"], b["bass"], b["algo"], b["at"]))


def rms(p, i, n=4410):
    return math.sqrt(sum(v * v for v in p[i:i + n]) / n) or 1


def t_old_sounds():
    """What Hybrid-3 had sounds as it did, sample for sample."""
    s = lambda i: ["wait 300", *tap(10), *pick(i), "wait 300", "wav on", "key 7 down", "wait 500", "key 11 down", "wait 300", "key 7 up", "key 11 up", "wait 300", "wav off"]
    with ThreadPoolExecutor(8) as ex:
        two = list(ex.map(lambda a: run(s(a[0]), wav=True, exe=a[1])[1], [(i, e) for i in range(0, 51, 5) for e in (OLD, EXE)]))
    check("11 of the old sounds, a chord and its bass each: the same samples as Hybrid-3", all(a == b and max(a) > 500 for a, b in zip(two[::2], two[1::2])))


def t_level():
    def one(a):
        i, k, chord = a
        p = run(["wait 300", *(tap(10) if chord else []), *pick(i), "wait 1500", "wav on", f"key {k} down", "wait 700", f"key {k} up", "wait 100", "wav off"], wav=True)[1]
        return 20 * math.log10(max(rms(p, j) for j in range(0, 26460, 4410)) / 32768), max(map(abs, p))
    J = [(i, k, c) for i in (51, 52, 53, 54, 14, 31) for k in (0, 11, 24) for c in (0, 1)]
    with ThreadPoolExecutor(8) as ex:
        r = dict(zip(J, ex.map(one, J)))
    for i, n in ((51, "RHODES"), (52, "GRAND PIANO"), (53, "CAT"), (54, "DOG")):
        v = [r[i, k, 0][0] for k in (0, 11, 24)]
        check(f"{n} at the FM-1's fixed velocity: a note as loud as the old sounds' (-31 .. -17 dB)", all(-31 < x < -17 for x in v), v)
    v = [r[52, k, c][0] - r[51, k, c][0] for c in (0, 1) for k in (0, 11, 24)]
    check("GRAND PIANO: a note and a chord within 5 dB of the RHODES", all(abs(x) < 5 for x in v), v)
    v = [r[52, k, 1][0] - r[14, k, 1][0] for k in (0, 11, 24)]
    check("GRAND PIANO: a chord within 5 dB of the old PIANO's", all(abs(x) < 5 for x in v), v)
    n = len(run(["wait 300", "dump"])[0][0]["chords"])          # every sound of the list, a white key and a chord
    with ThreadPoolExecutor(8) as ex:
        w = list(ex.map(one, [(i, 7, c) for c in (0, 1) for i in range(n)]))
    for c, what in ((0, "a white key"), (1, "a chord with its bass")):
        q = [x[0] for x in w[c * n:(c + 1) * n]]
        old = sorted(q[:51])
        print(f"fm1 coral:   {what}: old sounds {old[0]:.1f} .. {old[-1]:.1f}, middle {old[25]:.1f} dB; "
              f"RHODES {q[51]:.1f}, GRAND PIANO {q[52]:.1f}, CAT {q[53]:.1f}, DOG {q[54]:.1f}")
        check(f"{what}: RHODES and GRAND PIANO within 6 dB of the middle of the old sounds", all(abs(x - old[25]) < 6 for x in q[51:53]), q[51:])
        if not c:
            check("a white key: CAT and DOG within the range of the old sounds", all(old[0] <= x <= old[-1] for x in q[53:]), q[53:])
    check("no sound clips", all(x[1] < 32700 for x in r.values()))


def t_calls():
    s = ["wait 300", *tap(10), "dump", *pick(53), "wait 1500", "dump"]
    for k in WHITE:
        s += [f"key {k} down", "wait 60", "dump", f"key {k} up", "wait 60"]
    s += ["wait 2500", "dump"]
    for k in BLACK[:8]:
        s += [f"key {k} down", "wait 60", "dump", f"key {k} up", "wait 2500"]
    s += ["key 22 down", "wait 60", "dump", "key 22 up", "key 25 down", "wait 60", "dump", "key 25 up"]
    s += [*tap(13), "wait 1500", *tap(20), "dump", *tap(3), "dump", *tap(20), "dump"]
    s += ["turn ALGORITHM 1", "wait 50", "dump", *pick(4, 53), "dump", "key 7 down", "wait 100", "dump", "key 7 up", "wait 50", "dump"]
    d, _ = run(s)
    lock, cat, white, quiet, calls, d = d[0], d[1], d[2:18], d[18], d[19:27], d[27:]
    check("CAT: the names of the eight calls on the black keys, KEYS on the ninth", [cat["caps"][k][0] for k in BLACK] ==
          ["PRR", "PRR", "PRR", "PRR", "MEW", "MEW", "MEO", "PUR", "KEY", "-", "-"], [cat["caps"][k] for k in BLACK])
    check(".. the white keys play single notes, F to G as printed, no chord, no bass", [x["gated"][0] for x in white] ==
          [[41 + k] for k in WHITE] and all(not x["gated"][1] and x["buttons"] == 0 for x in white), [x["gated"] for x in white])
    check(".. each black key plays its call, not a chord", all(x["voices"][0] == 1 and x["gated"][0] == [112 + i] and not x["gated"][1]
          for i, x in enumerate(calls)) and quiet["voices"][0] == 0, [(x["voices"], x["gated"]) for x in calls])
    check(".. the last two do nothing", not d[0]["voices"][0] and not d[1]["voices"][0], (d[0]["voices"], d[1]["voices"]))
    st = lambda x, k: x["caps"][k][1]
    check(".. KEYS gives the last call to the white keys, the next call too, and takes it back", st(d[2], 13) == "5" and st(d[2], 20) == "2" and
          st(d[3], 3) == "5" and st(d[3], 13) == "1" and st(d[4], 20) == "1" and st(d[4], 3) == "1", [x["caps"] for x in d[2:5]])
    check("ALGORITHM leaves the layout alone there", d[5]["algo"] == lock["algo"])
    check("another sound: the latched chord button is there again", lock["buttons"] == 0x10 and d[6]["buttons"] == 0x10 and
          len(d[7]["gated"][0]) >= 3 and not d[8]["gated"][0], (lock["buttons"], d[6]["buttons"], d[7]["gated"], d[8]["gated"]))

    def one(a):
        p = run(["wait 300", *pick(a[0]), "wait 1500", *a[1], "wait 2500", "wav on", f"key {a[2]} down", "wait 100", f"key {a[2]} up", "wait 1500", "wav off"], wav=True)[1]
        return max(map(abs, p)), hash(tuple(p))
    J = [(i, [], k) for i in (53, 54) for k in BLACK[:8]] + [(53, [], 7), (53, tap(17) + tap(20), 7)]
    with ThreadPoolExecutor(8) as ex:
        r = list(ex.map(one, J))
    check("each animal's eight calls are heard, each another; KEYS changes the white keys", min(x[0] for x in r) > 800 and len({x[1] for x in r[:8]}) == len({x[1] for x in r[8:16]}) == 8 and
          len({x[1] for x in r[16:]}) == 2, [x[0] for x in r])
    alg = ["wait 300", "turn ALGORITHM 3", "dump", *pick(54), "dump"]
    for k in (0, 2, 7, 26):
        alg += [f"key {k} down", "wait 60", "dump", f"key {k} up", "wait 60"]
    d, _ = run(alg + [*pick(4, 54), "dump"])
    check("the Side layout: with DOG all sixteen white keys play, after it the layout is there again", d[0]["algo"] == 2 and
          [x["gated"][0] for x in d[2:6]] == [[41], [43], [48], [67]] and d[6]["algo"] == 2 and d[6]["caps"][0] == d[0]["caps"][0], [x["gated"] for x in d[2:6]])
    d, _ = run(["wait 300", *tap(10), "key 10 down", "wait 50", *pick(53), "key 10 up", "wait 50", *pick(4, 53), "dump", "key 7 down", *pick(53), "key 1 down", *pick(4, 53), "key 1 up",
                "key 7 up", "wait 100", "dump", *tap(25), *tap(7), "dump", *pick(53), "wait 100", "dump", *pick(4, 53), "wait 100", "dump"])
    check("keys held while the sound changes: no note and no button hangs", d[0]["buttons"] == 0x10 and not any(d[1]["gated"]), (d[0]["buttons"], d[1]["gated"]))
    check("HOLD on, then CAT: nothing hangs", d[2]["gated"][0] and not d[3]["gated"][0] and not any(d[4]["gated"]), [x["gated"] for x in d[2:]])


SAME = ("sound", "bass", "at", "own", "edits", "stores", "glide", "algo", "buttons")


def same(a, b, but=()):
    return [(k, a[k], b[k]) for k in SAME if k not in but and a[k] != b[k]]


def t_home():
    LEAD, SND = 11, lambda n: ["btn GLO", "wait 50", f"turn K4 {n}", "wait 50", "btn HOME", "wait 50"]
    d, _ = run(["wait 300", *tap(10), "dump", *HOLD_HOME, "dump", "key 7 down", "wait 60", "dump", "key 7 up", "wait 100", "btn SEQ", "btn SEQ", "dump", "btn HOME",
                *HOLD_HOME, "dump", "key 7 down", "wait 60", "dump", "key 7 up"])
    check("HOME held: SYNC LEAD, played with the chord button latched", d[1]["sound"] == "SYNC LEAD" and len(d[2]["gated"][0]) >= 3, (d[1]["sound"], d[2]["gated"]))
    check(".. the SEQUENCER does not open on the sound that is away", d[3]["screen"] not in ("SEQUENCER", "PATTERN"), d[3]["screen"])
    check(".. HOME held again: the sound, its number, the chord button latched", not same(d[0], d[4]) and len(d[5]["gated"][0]) >= 3, same(d[0], d[4]))
    d, _ = run(["wait 300", *HOLD_HOME, "turn PRESETS 1", "wait 60", "dump", "turn PRESETS -2", "wait 60", "dump", "turn PRESETS 30", "wait 60", "dump", *HOLD_HOME, "dump",
                *HOLD_HOME, "dump", *HOLD_HOME, "dump"])
    check("PRESETS turned there: the list goes on from SYNC LEAD, both ways and far", [x["at"] for x in d[:3]] == [LEAD + 1, LEAD - 1, LEAD + 29] and
          [x["sound"] for x in d[:2]] == ["HARP", "STRINGS"], [(x["sound"], x["at"]) for x in d])
    check(".. HOME held then: back to the sound from before; again SYNC LEAD, and back", [x["sound"] for x in d[3:]] == ["ORGAN", "SYNC LEAD", "ORGAN"], [x["sound"] for x in d[3:]])
    for b, scr in (("ENV", "ENVELOPE"), ("EDIT", "SOUND"), ("SAVE", "SAVE")):
        d, _ = run(["wait 300", *HOLD_HOME, f"btn {b}", "wait 60", "dump", "btn HOME", "wait 60", "dump", *HOLD_HOME, "dump"])
        check(f"{b} opens there, on SYNC LEAD; HOME held after it: back", d[0]["screen"] == scr and [x["sound"] for x in d] == ["SYNC LEAD"] * 2 + ["ORGAN"], [(x["screen"], x["sound"]) for x in d])
    d, _ = run(["wait 300", "btn HOME", "wait 50", "hold HOME down", "wait 700", "hold HOME up", "wait 600", "dump", "btn FX", "hold HOME down", "wait 1500", "dump", "hold HOME up",
                "hold OCT- down", "hold OCT+ down", "hold HOME down", "wait 1500", "dump", "hold HOME up", "hold OCT- up", "hold OCT+ up", "wait 1500", "dump"])
    check("a short press, HOME from another screen, the update's three buttons: the sound stays", all(x["sound"] == "ORGAN" for x in d), [x["sound"] for x in d])
    d, _ = run(["wait 300", *pick(LEAD), *HOLD_HOME, "dump", *HOLD_HOME, "dump"])
    check("SYNC LEAD chosen with PRESETS: HOME held leaves it", [x["sound"] for x in d] == ["SYNC LEAD"] * 2 and d[0]["at"] == LEAD, [x["sound"] for x in d])
    d, _ = run(["wait 300", "btn REC", "wait 200", *tap(7), *HOLD_HOME, "dump"])
    check("a take under way: HOME's sound does not come into it", d[0]["sound"] == "ORGAN", d[0]["sound"])
    with tempfile.TemporaryDirectory() as t:       # GLO > Display > HOME SND
        d, _ = run(["wait 300", *SND(42), "dump", *HOLD_HOME, "dump", *tap(1), "turn PRESETS 1", "wait 60", "dump", *HOLD_HOME, "wait 3000", "dump"], t + "/a")
        check("HOME SND turned to CAT: the sound stays, HOME held brings CAT; PRESETS DOG; back", [x["sound"] for x in d] == ["ORGAN", "CAT", "DOG", "ORGAN"], [x["sound"] for x in d])
        d, _ = run(["wait 300", *HOLD_HOME, "dump"], t + "/a")
        check(".. and after a power-off", d[0]["sound"] == "CAT", d[0]["sound"])
        # a sound of the user's own as HOME's: it moves in the list with another saved, and is deleted
        save = ["btn SAVE", "wait 60", "turn K1 1", "hold SAVE down", "wait 1300", "hold SAVE up", "wait 300", "btn HOME", "wait 100"]
        d, _ = run(["wait 300", *pick(8), *save, "dump"], t + "/b")
        at = d[0]["at"]
        d, _ = run(["wait 300", *pick(4, at), *SND(at - LEAD - (at <= LEAD)), *HOLD_HOME, "dump", *HOLD_HOME, "wait 3000", "dump"], t + "/b")
        check("a sound of one's own as HOME's", d[0]["at"] == at and d[1]["at"] == 4, (at, [(x["at"], x["sound"]) for x in d]))
        e, _ = run(["wait 300", *pick(6), *save, *HOLD_HOME, "dump"], t + "/b")
        check(".. another one saved: still the same sound", e[0]["sound"] == d[0]["sound"], (d[0]["sound"], e[0]["sound"], e[0]["at"]))
        f, _ = run(["wait 300", "dump"], t + "/b")
        f, _ = run(["wait 300", f"turn PRESETS {e[0]['at'] - f[0]['at']}", "wait 100", "dump", "btn SAVE", "wait 60", "turn K4 1", "hold SAVE down", "wait 1300", "hold SAVE up", "wait 300", "btn HOME",
                    *HOLD_HOME, "dump", "wait 3000"], t + "/b")
        check(".. that sound deleted: SYNC LEAD again", f[0]["at"] == e[0]["at"] and len(f[1]["chords"]) == len(f[0]["chords"]) - 1 and f[1]["sound"] == "SYNC LEAD",
              [(x["at"], x["sound"], len(x["chords"])) for x in (*e, *f)])

    edit = [*pick(9), "btn ENV", "turn K1 5", "turn K4 -4", "wait 50", "btn HOME", "turn K4 3", "wait 30"]
    with tempfile.TemporaryDirectory() as t:
        d, _ = run(["wait 300", *edit, "dump", *HOLD_HOME, "turn K4 2", *tap(20), *tap(7), *tap(20), "wait 800", "dump", *HOLD_HOME, "dump", "wait 3000", "dump"], t + "/a")
        e, _ = run(["wait 200", "dump"], t + "/a")
        check("a tweak just made is back as it was, and still there after a power-off", d[1]["sound"] == "SYNC LEAD" and not same(d[0], d[2], ("stores",)) and
              not same(d[2], d[3], ("stores",)) and not same(d[3], e[0]), (same(d[0], d[2]), same(d[3], e[0])))
        d, _ = run(["wait 300", *edit, "dump", *HOLD_HOME, "turn PRESETS 9", "turn K4 6", "wait 800", *tap(7), "btn ENV", "turn K1 -3", "btn HOME", "wait 800", *HOLD_HOME, "dump", "wait 3000", "dump"], t + "/d")
        e, _ = run(["wait 200", "dump"], t + "/d")
        check(".. so it is after PRESETS went on and that sound was tweaked too; and after a power-off", not same(d[0], d[1], ("stores",)) and not same(d[1], d[2], ("stores",)) and
              not same(d[2], e[0]), (same(d[0], d[1]), same(d[1], d[2]), same(d[2], e[0])))
        d, _ = run(["wait 300", *edit, "dump", *HOLD_HOME, "turn K4 -9", *tap(1), *tap(20), "wait 3000", "dump"], t + "/b")
        e, _ = run(["wait 200", "dump"], t + "/b")
        check("a power-off with SYNC LEAD there: the sound and its tweak are back", d[1]["sound"] == "SYNC LEAD" and not same(d[0], e[0], ("stores",)), same(d[0], e[0]))

        # a pattern with a sound of its own, tweaked; the pattern playing while SYNC LEAD comes and goes
        pat = ["btn SEQ", "btn SEQ", "wait 100", "btn EDIT", "wait 100", *tap(10), *tap(7), "wait 100", "turn PRESETS 12", "wait 200", "btn HOME", "wait 100"]
        d, _ = run(["wait 300", *pat, "btn ENV", "turn K1 6", "btn HOME", "wait 1500", "dump", *HOLD_HOME, "dump", *HOLD_HOME, "dump", "btn PLAY", "wait 1500", *HOLD_HOME, "wait 4000", "dump",
                    *HOLD_HOME, "wait 100", "dump", "wait 3000", "btn PLAY", "wait 300", *HOLD_HOME, "wait 300", *HOLD_HOME, "wait 1500", "dump"], t + "/c")
        check("a pattern's own sound with a tweak: SYNC LEAD and back, stopped and playing", d[0]["own"] and d[0]["edits"][1] != "H" and d[1]["sound"] == "SYNC LEAD" and not same(d[0], d[2]) and
              d[3]["sound"] == "SYNC LEAD" and d[3]["playing"] and not same(d[0], d[4], ("buttons",)) and not same(d[0], d[5]) and not any(d[5]["gated"]), (d[0]["edits"], d[0]["own"], same(d[0], d[2]), same(d[0], d[4]), same(d[0], d[5])))
        e, _ = run(["wait 200", "dump"], t + "/c")
        check(".. and after a power-off", not same(d[5], e[0], ("buttons",)), same(d[5], e[0]))


def t_hang():
    """Any order of keys, sounds, HOME: afterwards nothing sounds on, and the chosen sound is there."""
    def one(seed):
        r = random.Random(seed)
        s, keys = ["wait 300"], set()
        for _ in range(140):
            x = r.random()
            if x < .66:
                k = r.randrange(27)
                s.append(f"{'key' if r.random() < .6 else 'keyq'} {k} {'up' if k in keys else 'down'}")
                keys ^= {k}
            elif x < .78:
                s += HOLD_HOME
            elif x < .88:
                s.append(f"turn PRESETS {r.choice([-49, -1, 1, 49])}")
            elif x < .92:
                s.append(f"turn ALGORITHM {r.choice([-1, 1])}")
            elif x < .95:
                s += ["btn ARP", r.choice(["turn K1 1", "turn K1 -1"]), "btn HOME"]
            elif x < .97:
                s.append(f"btn {r.choice(['OCT+', 'OCT-', 'SEL', 'EDIT', 'FX'])}")
            else:
                s.append(f"turn K4 {r.choice([-4, 3])}")
            s.append(f"wait {r.choice([0, 5, 30, 120])}")
        s += [f"key {k} up" for k in sorted(keys)] + ["btn HOME", "wait 5000", "dump"]   # (a call plays to its end)
        a = run(s)[0][-1]
        s = s[:-1] + ["btn ARP", "turn K1 -1", "btn HOME", "hold OCT- down", "hold OCT+ down", "wait 50", "hold OCT- up", "hold OCT+ up", "wait 100", "dump"]
        b = run(s)[0][-1]
        return seed, a, b["gated"]
    with ThreadPoolExecutor(8) as ex:
        r = list(ex.map(one, range(48)))
    # (a chord kept by HOLD or the arpeggio's LATCH is no hanging note: HOLD's cap is lit then)
    odd = [n for n, a, _ in r if any(a["gated"]) and not (a["caps"][25] == ["HOLD", "2"] or "arp 1" in a["text"])]
    check("48 random runs over keys, HOME, PRESETS, layouts, ARP: no note left on", not odd, odd)
    check(".. and OCT- with OCT+ silences all", not [x[0] for x in r if any(x[2])], [x[0] for x in r if any(x[2])])


def t_glide():
    d, _ = run(["wait 300"] + sum([["turn K4 1", "dump"] for _ in range(23)], []) + sum([["turn K4 -1", "dump"] for _ in range(23)], []))
    up, down = [x["glide"] for x in d[:23]], [x["glide"] for x in d[23:]]
    check("GLIDE has 22 fine steps, up and down", len(set(up)) == 22 and up == sorted(up) and up[21] == up[22] and down[:22] == up[20::-1] + [0], (up, down))

    def pitch(a, t):
        i = int(t * 44100)
        w = a[i:i + 2205]
        best = max(range(40, 420), key=lambda g: sum(w[j] * w[j + g] for j in range(0, 1700, 2)) / math.sqrt(sum(w[j + g] ** 2 for j in range(0, 1700, 2)) + 1))
        return 44100 / best

    def one(a):
        k4, gap, setup = a
        p = run(["wait 300", *setup, "turn K1 -2", f"turn K4 {k4}" if k4 else "wait 1", *tap(7, 200), f"wait {gap}", "wav on", "key 26 down", "wait 1200", "wav off"], wav=True)[1]
        i = next(j for j, v in enumerate(p) if abs(v) > max(map(abs, p)) / 8) / 44100
        return [pitch(p, i + t) for t in (.01, .6)]
    # (key 7 is C, key 26 G: their chords; the lowest common tone at the start and after the glide)
    a, b, c = one((0, 300, [])), one((8, 300, [])), one((8, 9000, []))
    off = lambda x: abs(x[0] / x[1] - 1)
    check("a chord after a pause glides, after nine seconds too; none with GLIDE Off", off(a) < .02 and off(b) > .06 and off(c) > .06 and
          abs(b[1] - a[1]) < 2 and abs(c[1] - a[1]) < 2, (a, b, c))


def t_single():
    """No chord button: a new key strikes only its own note, the held ones ring on; a chord strikes as a whole."""
    f = {7: 130.81, 11: 164.81, 14: 196.0}        # C, E, G with Quantize at its start setting

    def lev(p, a, n=6000):
        w = [p[a + i] * (.5 - .5 * math.cos(2 * math.pi * i / n)) for i in range(n)]
        return {k: 20 * math.log10(math.hypot(*(sum(v * g(2 * math.pi * h * i / 44100) for i, v in enumerate(w)) for g in (math.cos, math.sin))) / n * 4 + .1) for k, h in f.items()}

    def one(a):
        i, name = a
        d, p = run(["wait 300", *pick(i), "wait 1500", "wav on", "key 7 down", "wait 500", "key 11 down", "wait 500", "key 14 down", "wait 500", "dump",
                    "key 11 up", "wait 900", "dump", "key 7 up", "key 14 up", "wait 1500", "dump"], wav=True)
        st = next(k for k, v in enumerate(p) if abs(v) > 30)
        return name, [lev(p, st + int(x * 44100)) for x in (.35, .56, .86, 1.10)], [x["voices"][0] for x in d]
    with ThreadPoolExecutor(3) as ex:
        for name, L, v in ex.map(one, ((52, "GRAND PIANO"), (51, "RHODES"), (14, "PIANO"))):
            check(f"{name}: C, then E, then G: each strikes alone, the held ones ring on", L[1][7] < L[0][7] + 1 and L[3][7] < L[2][7] + 1 and L[3][11] < L[2][11] + 1 and
                  L[1][11] > L[0][11] + 12 and L[3][14] > L[2][14] + 12, [{k: round(x) for k, x in y.items()} for y in L])
            check(f"{name}: each note ends with its own key", v == [3, 2, 0], v)
    d, _ = run(["wait 300", *tap(10), "key 7 down", "wait 200", "dump", "key 11 down", "wait 200", "dump", "key 7 up", "key 11 up", "wait 800", *tap(10), "key 7 down", "wait 200", "dump", "key 7 up", "wait 800", "dump"])
    check("a chord, another chord, a single note after them: the right notes, none hangs", len(d[0]["gated"][0]) >= 3 and len(d[1]["gated"][0]) >= 3 and
          len(d[2]["gated"][0]) == 1 and not any(d[3]["gated"]), [x["gated"] for x in d])


def t_flash():
    """Hybrid-3's flash, taken over; then back to Hybrid-3 over what this version left."""
    KEEP = ["wait 300", *pick(9), "btn ENV", "turn K1 4", "turn K4 -3", "btn HOME", "turn K4 5", "turn SELECT 3", "wait 100", "btn OCT+",
            "btn SEQ", "btn SEQ", "wait 100", "btn EDIT", "wait 100", *tap(10), *tap(7), "wait 100", "turn PRESETS 40", "wait 200", "btn HOME", "wait 6000", "dump"]
    NOTE = ["wait 500", "wav on", "key 7 down", "wait 600", "key 7 up", "wait 200", "wav off", "dump"]
    with tempfile.TemporaryDirectory() as t:
        f, g = t + "/a", t + "/b"
        a, _ = run(KEEP, f, exe=OLD)
        open(g, "wb").write(open(f, "rb").read())
        o, po = run(NOTE, f, True, OLD)
        n, pn = run(NOTE, g, True)
        check("Hybrid-3's sounds, tweaks, pattern sounds and settings are taken over", a[0]["own"] and a[0]["stores"] and not same(o[0], n[0]), same(o[0], n[0]))
        check(".. and sound the same, sample for sample", po == pn and max(po) > 300)
        # every place of the list, as saved
        def place(i):
            h = f"{t}/p{i}"
            x = run(["wait 300", *pick(i), "wait 5000", "dump"], h, exe=OLD)[0][0]
            y = run(["wait 200", "dump"], h)[0][0]
            return x["sound"] == y["sound"] and x["at"] == y["at"] == i
        with ThreadPoolExecutor(8) as ex:
            r = list(ex.map(place, range(0, 51, 2)))
        check("26 places of the list, chosen in Hybrid-3, are the same sounds here", all(r), r)
        # the user's own sound
        h = t + "/u"
        x, _ = run(["wait 300", *pick(9), "btn ENV", "turn K1 6", "btn HOME", "btn SAVE", "wait 60", "turn K1 1", "hold SAVE down", "wait 1300", "hold SAVE up", "wait 5000", "btn HOME", "dump"], h, exe=OLD)
        y, _ = run(["wait 300", "dump", *pick(53, x[0]["at"]), "wait 100", "dump"], h)
        check("a sound saved in Hybrid-3 is there, in its place", len(x[0]["chords"]) == 52 and x[0]["sound"] == y[0]["sound"] and y[0]["at"] == x[0]["at"] and
              y[0]["chords"][:52] == x[0]["chords"], (x[0]["at"], y[0]["at"], x[0]["sound"], y[0]["sound"]))
        # the new sounds kept here
        for i, name in ((51, "RHODES"), (52, "GRAND PIANO"), (53, "CAT"), (54, "DOG")):
            h = f"{t}/n{i}"
            run(["wait 300", *pick(i), "wait 5000", "dump"], h)
            y, _ = run(["wait 200", "dump"], h)
            z, pz = run(NOTE, h, True, OLD)
            check(f"{name} is there after a power-off; Hybrid-3 over it starts and plays", y[0]["sound"] == name and max(pz) > 300 and not any(z[0]["gated"]), (y[0]["sound"], z[0]["sound"]))
        h = t + "/h"                              # (HOME SND set to CAT, then Hybrid-3 writes its pattern sounds)
        run(["wait 300", "btn GLO", "wait 50", "turn K4 42", "wait 50", "btn HOME", "wait 5000"], h)
        x, _ = run(["wait 300", "btn SEQ", "btn SEQ", "wait 100", "btn EDIT", "wait 100", *tap(10), *tap(7), "wait 100", "turn PRESETS 12", "wait 200", "btn HOME", "wait 6000", "dump"], h, exe=OLD)
        y, _ = run(["wait 300", *HOLD_HOME, "dump"], h)
        check("HOME SND is still CAT after Hybrid-3 was used in between", x[0]["own"] and y[0]["sound"] == "CAT", (x[0]["own"], y[0]["sound"]))
        h = t + "/m"                              # (a pattern with the piano, a tweak on it, an own piano saved)
        x, _ = run(["wait 300", *pick(52), "btn ENV", "turn K4 5", "btn HOME", "btn SAVE", "wait 60", "turn K1 1", "hold SAVE down", "wait 1300", "hold SAVE up", "wait 300",
                    "btn HOME", "btn SEQ", "btn SEQ", "wait 100", "btn EDIT", "wait 100", *tap(10), *tap(7),
                    "turn PRESETS -3", "wait 200", "btn HOME", "wait 6000", "dump"], h)
        y, _ = run(["wait 300", "dump"], h)
        z, pz = run(["wait 300", "wav on", "key 7 down", "wait 600", "key 7 up", "btn PLAY", "wait 5000", "btn PLAY", "wait 300", "wav off", "dump"], h, True, OLD)
        w, _ = run(["wait 300", "dump"], h)
        check("an own piano saved and a pattern with one: kept here", "GRAND PIANO" in x[0]["own"] and not same(x[0], y[0], ("buttons",)) and len(y[0]["chords"]) == 56, (x[0]["own"], same(x[0], y[0])))
        check(".. Hybrid-3 over them starts, plays, nothing hangs; and this version again", max(pz) > 300 and not any(z[0]["gated"]) and w[0]["chords"] == y[0]["chords"], z[0]["gated"])


if __name__ == "__main__":
    have = not subprocess.run(["git", "cat-file", "-e", BASE], stderr=subprocess.DEVNULL).returncode
    if have:
        build_old()
    else:
        print("fm1 coral: the old version is not in this repository: the comparisons with it are left out")
    for t in (t_list, t_old_sounds, t_level, t_calls, t_home, t_hang, t_glide, t_single, t_flash):
        if not have and t in (t_list, t_old_sounds, t_flash):
            continue
        if not NAMES or t.__name__[2:] in NAMES:
            t()
    print("FM-1 CORAL TEST FAILED" if bad else "fm1 coral test passed")
    sys.exit(bad != 0)
