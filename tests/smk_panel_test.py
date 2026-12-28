#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Coral37 contributors
"""The SMK-37's panel, end to end: the SMK-37 firmware in the headless emulator (tools/emu/cf_headless.sh, its own input
layer hal/smk_input.h on a modelled panel). Every key, pad, button, knob, fader and wheel; no note left hanging; nothing
written outside the store; the settings kept over a power-off; the sound the same wherever the wheels rest.

  sh tools/emu/cf_headless.sh must have built build/host/cf_headless_smk (BOARD=smk37); tests/smk_run.sh does.
"""
import math
import array
import os
import re
import subprocess
import sys
import tempfile
import wave
from concurrent.futures import ThreadPoolExecutor

EXE = "build/host/cf_headless_smk"
bad = 0
QUICK = "quick" in sys.argv
NAMES = [x for x in sys.argv[1:] if x != "quick"]


def check(what, ok, more=""):
    global bad
    bad += not ok
    print(f"smk panel: {what:<84} {'ok' if ok else 'FAIL ' + str(more)[:300]}")


def run(lines, flash=None, wav=False):
    with tempfile.TemporaryDirectory() as d:
        with open(d + "/s", "w") as f:
            f.write("\n".join(lines) + "\n")
        env = dict(os.environ)
        if flash:
            env["CF_FLASH"] = flash
        r = subprocess.run([EXE, d + "/s", d], capture_output=True, text=True, errors="replace", env=env, timeout=110)
        if r.returncode:
            raise SystemExit(f"emulator: exit {r.returncode}\n{r.stdout[-500:]}{r.stderr[-500:]}")
        dumps = [parse(x) for x in r.stdout.split("fm1_in: ")[1:]]
        pcm = None
        if wav:
            with wave.open(d + "/out.wav") as w:
                pcm = array.array("h", w.readframes(w.getnframes()))
        return dumps, pcm


def parse(t):
    g = [n for line in re.findall(r"part \d gated:([ \d]*)", t) for n in line.split()]
    w = re.search(r"bend (-?\d+) bright (\d+) master (-?\d+) faders (\d+) (\d+) (\d+) (\d+)  flash writes (\d+) refused (\d+)", t)
    return {
        "screen": re.search(r"screen (.+?)  algo", t).group(1),
        "gated": [int(x) for x in g],
        "bend": int(w[1]), "bright": int(w[2]), "master": int(w[3]), "faders": [int(w[k]) for k in range(4, 8)],
        "writes": int(w[8]), "refused": int(w[9]),
        "leds": re.search(r"button leds:(\d+)", t).group(1),
        "pads": re.search(r"pads:([ 0-9A-F]+)", t).group(1).split(),
        "chord": re.search(r"  chord: (\S*) sounding (\d)", t).groups(),
        "keyname": re.search(r"  key (\d+)|quantize \d+ key (\d+)", t).group(0),
        "levels": [int(x) for x in re.findall(r"part \d: engine \d+ voices \d+ level (-?\d+)", t)],
        "text": t,
        "sound": re.search(r"sounds: chord (.*?) \(", t)[1],
        "voices": [int(x) for x in re.findall(r"part \d: engine \d+ voices (\d+)", t)],
        "now": int(re.search(r"fm1_ms (\d+)", t)[1]),
        "shown": (lambda m: (m[1], bool(m[2])))(re.search(r'shown: "(.*?)"( live)?', t)),
        "check": int(re.search(r"check (\d)", t)[1]),
        "controller": int(re.search(r"controller (\d)", t)[1]),
        "remote": int(re.search(r"remote (\d)", t)[1]),
        "hits": [int(x) for x in re.search(r"drums last hit:([ \d]*)", t)[1].split()],
        "popup": re.search(r'popup "(.*?)\|(.*?)"', t).groups(),
        "play": re.search(r"play: rhythm (?P<rhythm>on|off) +(?P<name>.*?) loop (?P<loop>\d) rec (?P<rec>\d) arp (?P<arp>\d) kept (?P<kept>\d)"
                          r" repeat (?P<repeat>\d) pedal (?P<pedal>\d) tempo (?P<tempo>\d+) fx (?P<fx>\w+)", t).groupdict(),
    }


PADN = ["DIM", "MIN", "MAJ", "SUS", "KICK", "SNARE", "CLAP", "HAT", "6", "m7", "M7", "9", "OPEN", "TOM", "RIM", "BELL"]


def pad(name, vel=100):
    return f"spad {PADN.index(name) + 1} {vel}"


LED = ["KNOBBANK", "FADERBANK", "<", ">", "OCT-", "OCT+", "ARP", "REPEAT", "SCALE", "CHORD", "GLOBE", "BT", "PATCH", "PARA",
       "FX", "SEQ", "PLAY", "REC"]


def lit(d):
    return {LED[i] for i, x in enumerate(d["leds"]) if x == "1"}


def t_main():
    """The requirement of DESIGN.md: from power-on, one press each and no menu."""
    s = ["wait 400", "dump",
         "skey C4 90", "skey E4 90", "skey G4 90", "dump",                  # 1 a chord by hand
         "skey C4 0", "skey E4 0", "skey G4 0",
         pad("MIN"), "skey D4 100", "dump",                                 # 2 a chord with a pad and one key
         pad("MAJ"), pad("MIN", 0), "wait 60", "dump",                      # 3 its type changed: one pad
         "sbtn >", "wait 200", "dump",                                      # 4 another sound: one button
         "sbtn PLAY", "wait 2200", "dump",                                  # 5 a rhythm: one button
         pad("KICK", 120), "dump",                                          # 6 a drum by hand: one pad
         "sbtn ARP", "wait 300", "dump",
         "sbtn PATCH", "wait 100", "dump",                                  # 7 back: one button
         "skey D4 0", pad("MAJ", 0), pad("KICK", 0), "wait 400", "dump",
         "skey C4 90", "dump"]
    d, _ = run(s)
    a, hand, minor, major, snd, rhy, drum, arp, back, rest, again = d
    check("main: every step on the main screen, no menu", all(x["screen"] == "HOME" for x in d), [x["screen"] for x in d])
    check("main: it starts with nothing on, only the effects' light", not a["gated"] and lit(a) == {"FX"} and
          a["play"]["rhythm"] == "off" and a["play"]["kept"] == "0" and a["play"]["arp"] == "0", (lit(a), a["play"]))
    check("main: a chord by hand sounds and has its name", len(hand["gated"]) == 3 and hand["shown"] == ("C", True), hand["shown"])
    check("main: a pad and one key make a chord with its bass", minor["shown"] == ("Dm", True) and len(minor["gated"]) == 4,
          (minor["shown"], minor["gated"]))
    check("main: another pad changes the chord held", major["shown"] == ("D", True) and len(major["gated"]) == 4,
          (major["shown"], major["gated"]))
    check("main: the arrow changes the sound, the chord held plays on", snd["sound"] != a["sound"] and
          snd["shown"] == ("D", True) and len(snd["gated"]) == 4 and snd["voices"][0] >= 3, (snd["sound"], snd["gated"], snd["voices"]))
    check("main: SEQ PLAY starts the rhythm, its light is on", rhy["play"]["rhythm"] == "on" and "PLAY" in lit(rhy), rhy["play"])
    check("main: a drum by hand sounds at once", drum["now"] - drum["hits"][0] < 80, (drum["now"], drum["hits"]))
    check("main: ARP on, its light on", "ARP" in lit(arp) and arp["play"]["arp"] == "1", lit(arp))
    check("main: PATCH ends all of it and is the start again", lit(back) == {"FX"} and back["sound"] == a["sound"] and
          back["play"]["rhythm"] == "off" and not rest["gated"], (lit(back), back["sound"], rest["gated"]))
    check("main: .. and the next key plays", again["gated"] == [60], again["gated"])


def t_keys():
    s = ["wait 1000"]
    for k in range(37):
        s += [f"skey {k} 90", "dump", f"skey {k} 0", "wait 60", "dump"]
    d, _ = run(s)
    check("all 37 keys play their own note, C3 to C6", [x["gated"] for x in d[::2]] == [[48 + k] for k in range(37)],
          [x["gated"] for x in d[::2]])
    check("each ends when let go", all(not x["gated"] for x in d[1::2]))
    check("nothing written outside the store", all(x["refused"] == 0 for x in d))
    hands = {"C D# G": "Cm", "F3 A3 C": "F", "C E G B": "Cmaj7", "D F A C5": "Dm7", "G3 B3 D F": "G7", "C E A#": "C7",
             "C E G D5": "Cadd9", "C F G": "Csus4", "E G C5": "C/E"}
    s = ["wait 1000"]
    for h in hands:
        ks = [k if k[-1].isdigit() else k + "4" for k in h.split()]
        s += [f"skey {k} 90" for k in ks] + ["dump"] + [f"skey {k} 0" for k in ks] + ["wait 60", "dump"]
    d, _ = run(s)
    got = [x["shown"][0] for x in d[::2]]
    check("chords played by hand have their names", got == list(hands.values()), got)
    check("the name stays, dark, after the hand lets go", [x["shown"] for x in d[1::2]] == [(n, False) for n in got],
          [x["shown"] for x in d[1::2]])


def t_pads():
    want = {"DIM": "Cdim", "MIN": "Cm", "MAJ": "C", "SUS": "Csus4", "6": "C6", "m7": "C7", "M7": "Cmaj7", "9": "Cadd9"}
    s = ["wait 1000"]
    for p in want:
        s += [pad(p), "skey C4 90", "dump", "skey C4 0", "wait 60", "dump", pad(p, 0)]
    for a, b in (("MIN", "m7"), ("MIN", "9")):
        s += [pad(a), pad(b), "skey C4 90", "dump", "skey C4 0", "wait 60", "dump", pad(a, 0), pad(b, 0)]
    d, _ = run(s)
    got = [x["shown"][0] for x in d[::2]]
    check("each chord pad: its chord", got == list(want.values()) + ["Cm7", "Cmadd9"], got)
    check("the chord ends with its key", all(not x["gated"] for x in d[1::2]))
    s = ["wait 1000", pad("MIN"), "wait 100", "dump", "skey C4 90", pad("MIN", 0), "wait 60", "dump", "skey C4 0", "wait 60",
         "dump", "skey C4 90", "dump", "skey C4 0",                          # the pad let go first; then the piano again
         "sbtn CHORD", "skey F4 90", "dump", "skey F4 0", "sbtn CHORD", "skey G4 90", "dump", "skey G4 0", "wait 100", "dump"]
    d, _ = run(s)
    check("a pad alone is silent; tapped, its chord stays for every key after it", not d[0]["gated"] and "CHORD" in lit(d[0]) and
          d[1]["shown"] == ("Cm", True) and not d[2]["gated"] and len(d[3]["gated"]) == 4, [x["shown"] for x in d])
    check("CHORD ends it, the keys are a piano; CHORD again: the last chord is back", d[4]["gated"] == [65] and "CHORD" not in lit(d[4])
          and d[5]["shown"][0] == "Gm" and "CHORD" in lit(d[5]) and not d[6]["gated"], [x["shown"] for x in d[4:]])
    s = ["wait 1000"]
    for i, p in enumerate(PADN[4:8] + PADN[12:]):
        s += [pad(p, 100), "dump", pad(p, 0), "wait 200", "dump"]
    d, _ = run(s)
    check("the eight drum pads: each its own drum, at once, and its own light",
          all(d[2 * i]["now"] - d[2 * i]["hits"][i] < 80 for i in range(8)) and
          all(d[2 * i]["pads"][PADN.index(p)] != d[2 * i + 1]["pads"][PADN.index(p)] for i, p in enumerate(PADN[4:8] + PADN[12:])),
          [(x["now"], x["hits"]) for x in d[::2]])
    s = ["wait 1000"] + [f"skey {k} {20 + 2 * k}" for k in range(37)] + [f"spad {p} 60" for p in range(1, 17)] + ["dump"]
    s += [f"skey {k} 0" for k in range(36, -1, -1)] + [f"spad {p} 0" for p in range(1, 17)] + ["wait 300", "dump"]
    d, _ = run(s)
    check("everything held at once, then let go: no note left", d[0]["gated"] and not d[1]["gated"], d[1]["gated"])


def t_buttons():
    s = ["wait 1000", "sbtn OCT+", "dump", "sbtn OCT-", "sbtn OCT-", "dump", "sbtn SCALE", "dump", "sbtn SCALE", "dump",
         "shold FX down", "wait 800", "shold FX up", "dump", "shold FX down", "wait 800", "shold FX up", "dump",
         "sbtn SEQ", "sbtn >", "sbtn SEQ", "sbtn SEQ", "dump", "sturn K1 -10", "dump", "sbtn <", "dump", "sbtn KNOBBANK", "sbtn FADERBANK",
         "dump", "sbtn PATCH", "dump"]
    d, _ = run(s)
    octs = [int(re.search(r"octave (-?\d+)", x["text"])[1]) for x in d]
    check("OCTAVE: up one, then down two, with their lights", octs[0] == 1 and octs[1] == -1 and "OCT+" in lit(d[0])
          and "OCT-" in lit(d[1]), octs)
    check("SCALE, and FX held: on and off, with their lights", "SCALE" in lit(d[2]) and "SCALE" not in lit(d[3]) and
          "FX" not in lit(d[4]) and "FX" in lit(d[5]) and d[4]["play"]["fx"] == "00", [lit(x) for x in d[2:6]])
    check("SEQ and the arrow: the next rhythm, not started; SEQ twice more leads home", d[6]["play"]["name"] != d[5]["play"]["name"] and
          d[6]["play"]["rhythm"] == "off" and d[6]["screen"] == "HOME", d[6]["play"])
    check("K1 turns the volume down", d[7]["master"] < d[6]["master"], (d[6]["master"], d[7]["master"]))
    check("KNOB BANK and FADER BANK: their lights; PATCH goes back to the first sets, the volume stays",
          {"KNOBBANK", "FADERBANK"} <= lit(d[9]) and lit(d[10]) == {"FX"} and d[10]["master"] == d[9]["master"], lit(d[10]))
    s = ["wait 1000"]
    pages = {"PARA": "SOUND", "GLOBE": "GLOBAL", "FX": "EFFECTS"}
    for b in pages:
        s += [f"sbtn {b}", "dump", f"sbtn {b}", "dump"]
    longs = {"ARP": "ARP", "PARA": "SAVE"}
    for b in longs:
        s += [f"shold {b} down", "wait 800", f"shold {b} up", "wait 60", "dump", "sbtn PATCH", "dump"]
    s += ["sbtn GLOBE", "sbtn <", "sbtn PARA", "dump", "sbtn BT", "dump", "sbtn PATCH", "dump"]
    d, _ = run(s)
    print("  pages:", " ".join(x["screen"] for x in d))
    check("PARA, GLOBE and FX open a page, pressed again they close it", len({x["screen"] for x in d[0:6:2]}) == 3 and
          all(x["screen"] != "HOME" for x in d[0:6:2]) and all(x["screen"] == "HOME" for x in d[1:6:2]))
    check("a long press opens the pages of ARP and PARA; PATCH leads back from each",
          len({x["screen"] for x in d[6:10:2]}) == 2 and all(x["screen"] == "HOME" for x in d[7:10:2])
          and all(x["screen"] != "HOME" for x in d[6:10:2]), [x["screen"] for x in d[6:10]])
    check("the hardware check opens from GLOBE's last page; BT only shows there, PATCH leaves it", [x["check"] for x in d[10:]] == [1, 1, 0]
          and not any(x["controller"] for x in d[10:]) and d[12]["screen"] == "HOME", [x["check"] for x in d[10:]])


def t_arp():
    s = ["wait 1000", "skey C4 100", "skey C4 0", "sbtn PLAY", pad("MIN"), "skey A3 100", "wait 500", "shold REPEAT down", "wait 600", "dump",
         "shold REPEAT up", "wait 100", "dump", "skey A3 0", pad("MIN", 0), "sbtn PLAY", "wait 300", "dump",
         "sbtn ARP", "sbtn KNOBBANK", "sturn K2 1", "wait 100", "dump", "sbtn KNOBBANK", "sbtn ARP", "dump"]
    d, _ = run(s)
    check("NOTE REPEAT while held: Stabs, its light on; let go: the chord held as before", d[0]["play"]["repeat"] == "1" and
          "REPEAT" in lit(d[0]) and d[1]["play"]["repeat"] == "0" and d[1]["play"]["arp"] == "0" and len(d[1]["gated"]) == 4,
          (d[0]["play"], d[1]["gated"]))
    check(".. and nothing hangs", not d[2]["gated"], d[2]["gated"])
    check("K2 of the second set shows the arpeggio's pattern", d[3]["popup"][0] == "Arpeggio" and d[3]["popup"][1] != "", d[3]["popup"])


def t_knobs():
    s = ["wait 1000"]
    for k in range(2, 9):
        s += [f"sturn K{k} 1", "wait 100", "dump"]
    s += ["sbtn KNOBBANK"]
    for k in range(2, 9):
        s += [f"sturn K{k} 1", "wait 100", "dump"]
    for b in range(2):
        for f in range(1, 5):
            s += [f"sfader {f} {100 - 40 * b}", "wait 100", "dump"]
        s += ["sbtn FADERBANK"]
    s += ["shold FX down", "wait 800", "shold FX up", "sfader 2 90", "wait 100", "dump", "sbtn PATCH", "dump"]
    d, _ = run(s)
    names = [x["popup"][0] for x in d]
    print("  knobs and faders:", ", ".join(names[:-1]))
    want = ["Scale (off)", "Bass sound", "Sound", "Voicing", "Glide", "Key (SCALE is off)", "Tempo",
            "Arpeggio (off)", "Arpeggio speed", "Arpeggio range", "Note length", "Attack", "Release", "Drum kit",
            "Filter", "Chorus", "Delay", "Reverb", "Chords volume", "Bass volume", "Drums volume", "Phaser", "Chorus"]
    check("each knob and fader, both sets, names what it changes; the first click counts", names[:-1] == want, names)
    check("K4 and K3 change the sounds (number and name show)", d[2]["sound"] != d[1]["sound"] and d[1]["text"].count("DEEP SUB") !=
          d[0]["text"].count("DEEP SUB"), (d[1]["sound"], d[2]["sound"]))
    check("the faders switch their effects on, also after FX switched all off; PATCH takes them off", d[21]["play"]["fx"] == "37" and
          d[22]["play"]["fx"] == "37" and d[23]["play"]["fx"] == d[0]["play"]["fx"], [x["play"]["fx"] for x in d[21:]])
    check("the second set's fader 1 sets the chord level", abs(d[18]["levels"][0] - 60) < 3, d[18]["levels"])


def t_pedal_loop():
    s = ["wait 1000", "spedal down", "skey C4 90", "skey C4 0", "skey E4 90", "skey E4 0", "wait 200", "dump", "skey C4 90", "skey C4 0",
         "dump", "spedal up", "wait 100", "dump",
         "sbtn ARP", pad("MAJ"), "skey C4 90", "spedal down", "skey C4 0", pad("MAJ", 0), "wait 700", "dump", "spedal up", "wait 400", "dump", "sbtn PATCH"]
    d, _ = run(s)
    check("the pedal keeps the notes let go, and ends them", d[0]["gated"] == [60, 64] and sorted(d[1]["gated"]) == [60, 64]
          and not d[2]["gated"], [x["gated"] for x in d[:3]])
    check("with the arpeggio on the pedal keeps the chord", d[3]["shown"] == ("C", True) and not d[4]["gated"] and not d[4]["shown"][1],
          [x["shown"] for x in d[3:]])
    s = ["wait 1000", "sbtn PLAY", "wait 2400", "sbtn REC", "dump", "wait 200", pad("MIN"), "skey A3 90", "wait 900", "dump", "skey A3 0", pad("MIN", 0),
         "sbtn REC", "wait 200", "dump"]
    s += ["wait 250", "dump"] * 20
    s += ["sbtn REC", "wait 700", "dump", "sbtn PLAY", "wait 300", "dump", "sbtn REC", "wait 800", "dump", "sbtn PATCH", "wait 300", "dump"]
    d, _ = run(s)
    rec, rec2, loop, turns, stop, end, take, patch = d[0], d[1], d[2], d[3:23], d[23], d[24], d[25], d[26]
    check("SEQ REC over the rhythm: it records, the light blinks", rec["play"]["rec"] == "1" and "REC" in {*lit(rec), *lit(rec2)},
          (rec["play"], rec2["play"]))
    check("SEQ REC again: the phrase plays round", loop["play"]["rec"] == "0" and loop["play"]["loop"] == "1" and
          any(len(x["gated"]) >= 4 for x in turns) and any(not x["gated"] for x in turns), [len(x["gated"]) for x in turns])
    drums = {h for x in turns for h in x["hits"]}
    check(".. with the rhythm under it", len(drums) > 8, len(drums))
    check("SEQ REC once more: it stops", stop["play"]["loop"] == "0" and not stop["gated"], (stop["play"], stop["gated"]))
    check("SEQ PLAY and PATCH end everything, a take too", end["play"]["loop"] == "0" and take["play"]["rec"] == "1" and
          patch["play"]["rec"] == "0" and patch["play"]["loop"] == "0" and patch["play"]["rhythm"] == "off", (take["play"], patch["play"]))


def t_mix():
    """The loudest playing: a chord at full touch, its bass, the rhythm, four hand drums at once; the volume at its top."""
    def play(snd):
        s = ["wait 1500", "sturn K1 40"] + ["sbtn >"] * snd + ["sbtn PLAY", "wait 300", pad("MAJ"), pad("M7"), "wav on", "dump"]
        for k in ("C4", "F4", "G3", "C5"):
            s += [f"skey {k} 127", "wait 200", pad("KICK", 127), pad("SNARE", 127), pad("OPEN", 127), pad("TOM", 127), "wait 500",
                  pad("KICK", 0), pad("SNARE", 0), pad("OPEN", 0), pad("TOM", 0), f"skey {k} 0"]
        d, p = run(s + ["dump", "wav off"], None, True)
        full = sum(1 for x in p if abs(x) >= 32767)
        step = max(abs(p[i + 2] - p[i]) for i in range(0, len(p) - 2, 2))
        return max(abs(x) for x in p), full, int(re.search(r"limiter (\d+)%", d[-1]["text"])[1]), step
    with ThreadPoolExecutor(6) as ex:
        r = list(ex.map(play, range(0, 55, 5) if QUICK else range(55)))
    print("  peak, limiter's lowest gain in percent:", " ".join(f"{a}/{c}" for a, _, c, _ in r))
    check("the loudest playing never reaches full scale, with any sound", all(b == 0 and a < 32767 for a, b, _, _ in r), r)


def t_wheels():
    s = ["wait 1500", "dump", "swheel pitch 640", "dump", "swheel pitch 445", "dump", "swheel pitch 536", "wait 100", "dump",
         "swheel mod 474", "dump", "swheel mod 629", "dump",
         "sbtn FADERBANK", "sfader 1 0", "sfader 1 127", "sfader 1 60", "dump", "sfader 2 0", "sfader 2 127", "sfader 2 0", "dump"]
    d, _ = run(s)
    check("wheels at rest: no bend, no brightness", d[0]["bend"] == 0 and d[0]["bright"] == 0)
    check("pitch wheel: full up, full down, centre", d[1]["bend"] == 8191 and d[2]["bend"] == -8192 and d[3]["bend"] == 0,
          [x["bend"] for x in d[:4]])
    check("modulation wheel: 127 up, 0 down", d[4]["bright"] == 127 and d[5]["bright"] == 0, [x["bright"] for x in d])
    check("the second fader set: 1 the chord level, 2 the bass level", abs(d[6]["levels"][0] - 60) < 3 and d[7]["levels"][1] == 0,
          (d[6]["levels"], d[7]["levels"]))


def t_sound():
    def play(*mid):                               # the tone from 0.3 s after the key, 0.8 s long, one side
        s = ["wait 1500", "sturn K1 22", "shold FX down", "wait 800", "shold FX up", *mid, "wav on", "skey C4 90", "wait 1200", "skey C4 0", "wait 1500"]
        p = run(s, None, True)[1][::2]
        return p, p[13230:48510]
    with ThreadPoolExecutor(3) as ex:
        (a, ta), (b, _), (c, tc) = [f.result() for f in (ex.submit(play), ex.submit(play), ex.submit(play, "swheel mod 474"))]
    pk = [max(abs(x) for x in ta[i:i + 2205]) for i in range(0, len(ta) - 2204, 2205)]
    check("a key is heard, and never clips", 500 < min(pk) and max(abs(x) for x in a) < 32767, pk)
    rise = lambda q: max(b / a for a, b in zip(q, q[1:]))   # (it may settle slowly; a wobble comes up again)
    check("wheels at rest: the start sound holds steady, no wobble", rise(pk) < 1.01 and min(pk) > 0.75 * max(pk), pk)
    check("the same playing gives the same sound, sample for sample", a == b)
    tail = max(abs(x) for x in a[-4410:])
    check("silent again 1.4 s after the key", tail < 60, tail)

    def hf(q):                                    # energy of the first difference against the whole
        return sum((q[i + 1] - q[i]) ** 2 for i in range(len(q) - 1)) / (sum(x * x for x in q) + 1)
    pc = [max(abs(x) for x in tc[i:i + 2205]) for i in range(0, len(tc) - 2204, 2205)]
    print("  high tones, wheel down and up:", round(hf(ta), 5), round(hf(tc), 5))
    check("modulation wheel up: brighter, and as steady", hf(tc) > 1.5 * hf(ta) and rise(pc) < 1.02, (hf(ta), hf(tc), pc))


def t_limiter():
    def play(snd):                                # chord, bass, rhythm and a kick by hand, at normal touch
        s = ["wait 1500"] + ["sbtn >"] * snd + ["sbtn PLAY", "wait 300", pad("MAJ"), pad("m7"), "dump"]
        for k in ("C4", "F4", "G3"):
            s += [f"skey {k} 80", "wait 300", pad("KICK", 80), pad("KICK", 0), "wait 500", f"skey {k} 0", "wait 100"]
        return int(re.search(r"limiter (\d+)%", run(s + ["dump"])[0][-1]["text"])[1])
    with ThreadPoolExecutor(6) as ex:
        r = list(ex.map(play, range(0, 55, 5) if QUICK else range(55)))
    print("  limiter's lowest gain in normal playing:", r)
    check("normal playing with rhythm and hand drums: the limiter takes 3 dB at most with the start sound, 3.5 dB with a real sound, 5.5 dB with an INIT",
          r[0] >= 71 and sorted(r)[1] >= 66 and min(r) >= 53, r)


CAT = ["shold PATCH down", "wait 800", "shold PATCH up", "wait 1700"]


def t_pets():
    d, _ = run(["wait 1500", "dump", *CAT, "dump", "sbtn >", "dump", "sbtn <", "sbtn <", "dump", "sbtn <", "dump", "sbtn <", "dump", "sbtn PATCH", "dump"])
    check("PATCH held: CAT; the arrows: DOG, GRAND PIANO, RHODES; the FM-1's last sound before them; PATCH: the start sound",
          [x["sound"] for x in d[:5]] == ["POLY KEYS", "CAT", "DOG", "GRAND PIANO", "RHODES"] and d[6]["sound"] == "POLY KEYS", [x["sound"] for x in d])
    # every key and pad: something is heard, and nothing hangs
    keys = [n + str(o) for o in range(3, 6) for n in ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")] + ["C6"]
    def one(j):
        snd, a = j
        dd, p = run(["wait 1500", "sturn K1 22", *CAT, *(["sbtn >"] if snd else []), "wav on", a + " 100", "wait 50", a + " 0", "wait 5000", "dump"], None, True)
        return snd, a, max(map(abs, p)), max(map(abs, p[-400:])), dd[0]["voices"][0]
    with ThreadPoolExecutor(6) as ex:
        r = list(ex.map(one, [(i, a) for i in (0, 1) for a in [f"skey {k}" for k in keys] + [f"spad {i}" for i in (5, 6, 7, 8, 13, 14, 15, 16)]]))
    check("CAT and DOG: each of the 37 keys and 8 pads calls after a short tap, ends, and no voice hangs",
          len(r) == 90 and all(a > 900 and b < 40 and v == 0 for _, _, a, b, v in r), [x for x in r if not (x[2] > 900 and x[3] < 40 and x[4] == 0)])
    # the pad hit last is the sound of the keys: at its own pitch the same call; the arrows and PATCH held end it
    root = {(0, 5): "B3", (0, 7): "A#3", (0, 14): "F#4", (0, 16): "C4", (1, 5): "G3", (1, 13): "G4", (1, 14): "C4", (1, 16): "G#4"}
    def pads(j):
        (snd, q), k = j
        go = ["wait 1500", "sturn K1 22", "sfader 4 0", *CAT, *(["sbtn >"] if snd else []), "sbtn FX", "wait 50", "sbtn FX"]
        hit = [f"spad {q} 100", "wait 50", f"spad {q} 0", "dump", "wait 2400"]; key = [f"skey {k} 100", "wait 50", f"skey {k} 0", "wait 2400"]
        dd, p = run([*go, "wav on", *hit], None, True)
        _, a = run([*go, *hit, "wav on", *key], None, True)
        _, b = run([*go, *hit, *(["sbtn <", "sbtn >"] if snd else ["sbtn >", "sbtn <"]), "wav on", *key], None, True)
        def w(x):
            x = x[::2]; top = max(map(abs, x)); s = next(i for i, v in enumerate(x) if abs(v) > top / 5)
            y = [sum(map(abs, x[s + i:s + i + 882])) for i in range(0, 26460, 882)]
            return [v / (sum(y) or 1) for v in y]
        far = lambda x, y: round(sum(abs(i - j) for i, j in zip(w(x), w(y))), 2)
        return snd, q, k, far(p, a), far(p, b), dd[0]["popup"]
    with ThreadPoolExecutor(6) as ex:
        r = list(ex.map(pads, root.items()))
    check("the animal pad hit last plays on the keys", all(x[3] < .3 and x[5][0] == "The keys play" for x in r), r)
    check("the arrows give the keys their own call back", all(x[4] > .3 for x in r if x[:2] != (1, 5)), r)   # (low keys are the large dog anyway)
    # the same key: the same call each time; the meows are short on every key
    def twice(j):
        snd, k = j
        _, p = run(["wait 1500", "sturn K1 22", "sfader 4 0", *CAT, *(["sbtn >"] if snd else []), "sbtn FX", "wait 50", "sbtn FX", "wav on",
                    f"skey {k} 100", "wait 50", f"skey {k} 0", "wait 1950", f"skey {k} 100", "wait 50", f"skey {k} 0", "wait 1950"], None, True)
        p = p[::2]; top = max(map(abs, p)); on = [i for i, v in enumerate(p) if abs(v) > top / 5]
        a = on[0]; b = next(i for i in on if i > a + 70000); e = max(i for i in on if i < b)
        w = lambda s: [sum(map(abs, p[s + i:s + i + 441])) for i in range(0, 13230, 441)]
        q, z = w(a), w(b)
        return snd, k, round((e - a) / 44100, 2), round(sum(abs(x - y) for x, y in zip(q, z)) / sum(q), 2)
    with ThreadPoolExecutor(6) as ex:
        r = list(ex.map(twice, [(i, k) for i in (0, 1) for k in ("C3", "A3", "D4", "F4", "B4", "E5", "C6")]))
    check("the same key gives the same call again; every meow is short", all(x[3] < .25 for x in r) and all(.2 < x[2] < .75 for x in r if not x[0]), r)
    d, _ = run(["wait 1500", *CAT, "sbtn PLAY", "wait 300", pad("MAJ"), pad("MAJ", 0), "skey C4 100", "wait 60", "dump", pad("KICK"), "wait 40", "dump",
                "skey C4 0", "sbtn PATCH", "wait 100", "dump", *CAT, "sbtn PARA", "wait 100", "dump", "sbtn PATCH", "dump",
                *CAT, "sbtn ARP", "skey E4 90", "wait 1500", "skey E4 0", "sbtn ARP", "shold REPEAT down", "skey C5 90", "wait 900", "skey C5 0", "shold REPEAT up", "wait 3300", "dump"])
    check("a cat choir with a chord pad, over the rhythm", d[0]["voices"][0] >= 3 and d[0]["play"]["rhythm"] == "on", d[0]["text"])
    check("PATCH ends every call at once", d[2]["voices"][0] == 0, d[2]["voices"])
    check("PARA with a cat: no editor, and it says so", "HOME" in d[3]["screen"] and d[3]["popup"][0] == "No editor", (d[3]["screen"], d[3]["popup"]))
    check("the editor, the arpeggio and NOTE REPEAT with a cat: nothing hangs", d[4]["sound"] == "POLY KEYS" and d[5]["voices"][0] == 0, [x["voices"] for x in d])


def t_piano():
    """GRAND PIANO, the recorded one: every key in tune, it fades, the damper, the touch, the pads stay drums."""
    go = ["wait 1500", "sturn K1 14", "sfader 4 0", *CAT, "sbtn <"]
    names = [n + str(o) for o in range(3, 6) for n in ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")] + ["C6"]
    rms = lambda x: (sum(v * v for v in x) / len(x)) ** .5
    def one(j):
        i, vel = j
        dd, p = run([*go, "wav on", f"skey {names[i]} {vel}", "wait 1300", "dump", f"skey {names[i]} 0", "wait 700", "dump"], None, True)
        p = p[::2]; f = 440 * 2 ** ((48 + i - 69) / 12); st = next(k for k, v in enumerate(p) if abs(v) > 40); w = []
        for at in (.1, .7):                       # (the phase of the lowest tone at two moments: the pitch in cents)
            a = st + int(at * 44100); q = [[sum(p[a + d + k] * (.5 - .5 * math.cos(2 * math.pi * k / 4410)) * fn(2 * math.pi * f * k / 44100) for k in range(0, 4410, 2))
                                            for fn in (math.cos, math.sin)] for d in (0, 441)]
            ph = [math.atan2(-y, x) for x, y in q]; e = (ph[1] - ph[0] - 2 * math.pi * f * 441 / 44100 + math.pi) % (2 * math.pi) - math.pi
            w.append(1200 * math.log2(1 + e / (2 * math.pi * .01) / f))
        return names[i], [round(x) for x in w], round(rms(p[st + 4410:st + 8820])), round(rms(p[st + 48510:st + 52920])), round(rms(p[-4410:])), dd[0]["sound"], dd[1]["voices"][0]
    with ThreadPoolExecutor(6) as ex:
        r = list(ex.map(one, [(i, 100) for i in range(37)] + [(12, 30), (12, 60), (12, 127)]))
    k, touch = r[:37], r[37:]
    check("GRAND PIANO: all 37 keys in tune, in the start and after it", all(x[5] == "GRAND PIANO" and abs(x[1][0]) <= 15 and abs(x[1][1]) <= 2 for x in k), [x[:2] for x in k])
    check("each fades while held, and the damper ends it", all(x[2] > 60 and x[3] < x[2] * .8 and x[4] < x[2] * .1 and x[6] == 0 for x in k), [(x[0], *x[2:5], x[6]) for x in k])
    check("the keys are about equally loud; a hard touch is much louder than a soft one", max(x[2] for x in k) < 3 * min(x[2] for x in k) and
          touch[0][2] * 4 < touch[2][2] and touch[0][2] < touch[1][2] < touch[2][2], ([x[2] for x in k], [x[2] for x in touch]))
    d, _ = run([*go, pad("MAJ"), pad("MAJ", 0), "skey C4 90", "wait 100", "dump", pad("KICK"), "wait 60", "dump", "spedal down", "skey C4 0", "wait 500", "dump", "spedal up", "wait 700", "dump",
                "sbtn PARA", "wait 50", "dump", "sbtn PATCH", "wait 100", "dump"])
    check("a piano chord, a drum on its pad, the pedal", d[0]["voices"][0] >= 3 and d[1]["now"] - d[1]["hits"][0] < 200 and d[2]["voices"][0] >= 3 and d[3]["voices"][0] == 0,
          [(x["voices"], x["hits"]) for x in d[:4]])
    check("PARA: no editor, and it says so; PATCH: the start sound", d[4]["popup"][0] == "No editor" and d[5]["sound"] == "POLY KEYS", (d[4]["popup"], d[5]["sound"]))


def t_sustain():
    """GRAND PIANO: the last drum pad switches sustain; held, it is a pedal; other sounds keep the drum there."""
    go = ["wait 1500", *CAT, "sbtn <", "wait 100"]; tap = [pad("BELL"), "wait 60", pad("BELL", 0), "wait 60"]
    key = lambda k: [f"skey {k} 90", "wait 80", f"skey {k} 0"]
    d, _ = run([*go, "dump", *tap, "dump", *key("C4"), *key("E4"), *key("G4"), "wait 700", "dump", *tap, "wait 700", "dump", *key("C4"), "wait 700", "dump"])
    v = [x["voices"][0] for x in d]
    check("the sustain pad: on, three notes ring on; off, they end; then a note ends with its key", v == [0, 0, 3, 0, 0] and list(d[1]["popup"][:2]) == ["Sustain", "On"] and
          list(d[3]["popup"][:2]) in (["Sustain", "Off"], ["", ""]) and d[1]["hits"] == d[0]["hits"], (v, d[1]["popup"], d[3]["popup"]))
    d, _ = run([*go, pad("BELL"), "wait 100", *key("C4"), "wait 700", "dump", pad("BELL", 0), "wait 700", "dump", *key("C4"), "wait 700", "dump"])
    check("held, it is a pedal", [x["voices"][0] for x in d] == [1, 0, 0], [x["voices"] for x in d])
    d, _ = run([*go, *tap, *key("C4"), "sbtn PATCH", "wait 700", "dump", *key("C4"), "wait 1500", "dump", *tap, "dump", *CAT, "sbtn <", *key("C4"), "wait 900", "dump"])
    check("PATCH ends it, and the pad is the bell again; back at the piano it is off", d[0]["voices"][0] == 0 and d[1]["voices"][0] == 0 and d[2]["hits"] != d[1]["hits"] and
          d[3]["voices"][0] == 0, [(x["sound"], x["voices"], x["hits"]) for x in d])
    d, _ = run([*go, *tap, *[w for r in range(4) for k in ("C3", "E3", "G3", "B3", "D4", "F#4", "A4", "C5", "E5") for w in key(k)], "wait 300", "dump", *tap, "wait 900", "dump"])
    check("many notes with sustain: none hangs", d[0]["voices"][0] >= 6 and d[1]["voices"][0] == 0, [x["voices"] for x in d])


def t_single():
    """Chords off: a new key strikes only its own note; the held ones ring on. A chord still strikes as a whole."""
    f = {"C4": 261.63, "E4": 329.63, "G4": 392.0}
    def lev(p, a, n=3000):
        w = [p[a + i] * (.5 - .5 * math.cos(2 * math.pi * i / n)) for i in range(n)]
        return {k: 20 * math.log10(math.hypot(*(sum(v * g(2 * math.pi * h * i / 44100) for i, v in enumerate(w)) for g in (math.cos, math.sin))) / n * 4 + .1) for k, h in f.items()}
    for name, go in (("GRAND PIANO", [*CAT, "sbtn <"]), ("RHODES", [*CAT, "sbtn <", "sbtn <"])):
        d, p = run(["wait 1500", *go, "sturn K1 14", "sfader 4 0", "wav on", "skey C4 100", "wait 400", "skey E4 100", "wait 400", "skey G4 100", "wait 400", "dump",
                    "skey E4 0", "wait 500", "dump", "skey C4 0", "skey G4 0", "wait 900", "dump"], None, True)
        p = p[::2]; st = next(k for k, v in enumerate(p) if abs(v) > 30); L = [lev(p, st + int(x * 44100)) for x in (.31, .46, .71, .93)]
        check(f"{name}: C, then E, then G: each strikes alone, the held ones only fade", L[1]["C4"] < L[0]["C4"] + 1 and L[3]["C4"] < L[2]["C4"] + 1 and L[3]["E4"] < L[2]["E4"] + 1 and
              L[1]["E4"] > L[0]["E4"] + 15 and L[3]["G4"] > L[2]["G4"] + 15 and d[0]["sound"] == name, [{k: round(v) for k, v in x.items()} for x in L])
        check(f"{name}: each note ends with its own key", [x["voices"][0] for x in d] == [3, 2, 0], [x["voices"] for x in d])
    d, _ = run(["wait 1500", *[w for k in ("C4", "E4", "G4", "C5", "D4") * 3 for w in (f"skey {k} 100", "wait 30")], "dump", *[f"skey {k} 0" for k in ("C4", "E4", "G4", "C5", "D4")], "wait 1500", "dump",
                pad("MAJ"), "skey C4 100", "wait 200", "dump", "skey C4 0", pad("MAJ", 0), "wait 1500", "dump", "sbtn CHORD", "wait 100", "skey C4 100", "wait 200", "dump", "skey C4 0", "wait 1500", "dump"])
    check("quick notes, a chord, single notes again: right count, none hangs", [x["voices"][0] for x in d][1] == 0 and d[0]["voices"][0] == 5 and d[2]["voices"][0] >= 3 and
          [x["voices"][0] for x in d][3:] == [0, 1, 0], [x["voices"] for x in d])


def t_level():
    """The same chord with each sound: the piano is as loud as the others, none sticks out."""
    keys = ("C4", "E4", "G4")
    def one(n):
        d, p = run(["wait 1500", "sturn K1 14", "sfader 4 0", *["sbtn >"] * n, "wait 100", "dump", "wav on", *[f"skey {k} 100" for k in keys], "wait 1000"], None, True)
        p = p[::2]; st = next(k for k, v in enumerate(p) if abs(v) > 30)
        return d[0]["sound"], 20 * math.log10(max((sum(v * v for v in p[a:a + 8820]) / 8820) ** .5 for a in (st, st + 8820, st + 30000)))
    with ThreadPoolExecutor(6) as ex:
        r = list(ex.map(one, range(55)))
    mid = sorted(x[1] for x in r)[27]; low = [x for x in r if x[0] == "GRAND PIANO"]
    check("GRAND PIANO is about as loud as the other sounds; no sound is more than 9 dB off", abs(low[0][1] - mid) < 3 and all(abs(x[1] - mid) < 9 for x in r), (round(mid, 1), [(a, round(b, 1)) for a, b in r]))


def t_volume():
    fl = tempfile.mktemp()
    d, _ = run(["wait 1500", "dump", "sturn K1 6", "wait 2500", "dump"], fl)
    e, _ = run(["wait 1500", "dump", "sbtn ARP", "wait 2500", "dump"], fl)
    f, _ = run(["wait 1500", "dump"], fl)
    g, _ = run(["wait 1500", "sturn K1 -2", "wait 2500", "dump"], fl)
    h, _ = run(["wait 1500", "dump"], fl)
    m = [x["master"] for x in d + e + f + g + h]
    check("each start: 12 %, however loud it was; or the last volume, if that was lower", 118 <= m[0] <= 128 and m[1] == m[0] + 144 and
          all(abs(x - m[0]) < 6 for x in m[2:5]) and m[5] == m[4] - 48 and abs(m[6] - m[5]) < 6, m)
    check("the arpeggio still starts off", f[0]["play"]["arp"] == "0")
    os.path.exists(fl) and os.remove(fl)


def t_easy():
    """0.6: the sound's number and name large, the sheets of the banks, a tap on the kept chord's pad, the scale after PATCH."""
    tap = lambda n: [pad(n), "wait 80", pad(n, 0), "wait 120"]
    key = ["skey C4 90", "wait 120", "dump", "skey C4 0", "wait 200"]
    d, _ = run(["wait 1000", "sbtn >", "wait 60", "dump", "sbtn SCALE", "sturn K2 8", "wait 60", "dump", "sturn K7 2", "wait 60", "sbtn PATCH",
                "sturn K2 1", "sturn K2 -1", "wait 60", "dump", "sbtn SCALE", "wait 60", "dump", "sbtn PATCH", "wait 100",
                *key, *tap("MIN"), *key, *tap("MIN"), *key, *tap("MIN"), *key, *tap("MAJ"), *key,
                pad("MAJ"), "wait 60", *key, pad("MAJ", 0), "wait 100", *key, pad("MAJ"), "wait 900", pad("MAJ", 0), "wait 100", *key])
    check("the sound: its number and its name", d[0]["popup"][0] == "Sound" and d[0]["popup"][1].startswith("031 "), d[0]["popup"])
    n = [len(x["gated"]) for x in d[4:]]
    check("a pad starts the chords, the same pad ends them, another one changes them", n[0] == 1 and n[1] >= 3 and n[2] == 1 and n[3] >= 3 and n[4] >= 3, n)
    check("a pad played with a key, or held, ends nothing", n[5] >= 3 and n[6] >= 3 and n[7] >= 3, n)
    check("K2 sets a scale; PATCH is back in C major, SCALE on again too", d[1]["popup"][0] == "Scale" and "maj" not in d[1]["popup"][1].lower() and
          all(x["popup"][1].lower().startswith("c maj") for x in d[2:4]), [x["popup"] for x in d[1:4]])


def t_glide():
    """Glide: a key after a long pause glides too, from the first click of K6 on."""
    def pitch(x, at):
        s = x[int(at * 44100):int(at * 44100) + 2205]
        best = lambda lo, hi: max(range(lo, hi), key=lambda L: sum(s[i] * s[i + L] for i in range(0, 2205 - hi, 3)))
        return 44100 / best(60, 200)
    for k6 in (0, 3):
        b = ["wait 1000", "sturn K1 10"] + ([f"sturn K6 {k6}"] if k6 else []) + ["skey C4 90", "wait 300", "skey C4 0", "wait 6000", "wav on", "skey C5 90", "wait 700", "wav off", "skey C5 0"]
        _, a = run(b, wav=True)
        a = a[::2]                                # (the left side)
        i = next(j for j, v in enumerate(a) if abs(v) > max(map(abs, a)) / 8) / 44100
        p = [pitch(a, i + t) for t in (0.02, 0.5)]
        check(f"K6 {k6}: " + ("glides after six seconds" if k6 else "no glide"), abs(p[1] - 523) < 12 and (p[0] < 480 if k6 else p[0] > 505), p)


def t_seq():
    """The rhythm page and the SEQUENCER, from the main screen: SEQ, SEQ; PARA opens a track; SEQ leads back."""
    k2 = ["sbtn SEQ", "sbtn SEQ"]
    tap = lambda p: [f"spad {p} 100", "wait 40", f"spad {p} 0", "wait 80"]
    d, _ = run(["wait 1000", "sbtn SEQ", "dump", "sbtn SEQ", "dump", "sbtn SEQ", "dump", *k2, "sbtn PARA", "dump", "sbtn SEQ", "dump",
                "wait 100", "sturn K2 3", "wait 100", "sbtn PARA", "wait 200", *tap(1), *tap(5), *tap(9), *tap(13), "dump", *tap(5), "dump", "sbtn PLAY", "wait 2500", "dump",
                "skey G#3 90", "wait 60", "skey G#3 0", "wait 100", "dump", "sbtn PLAY", "wait 400", "skey C4 90", "wait 60", "dump", "skey C4 0", "sbtn PATCH", "wait 100", "dump",
                "skey C4 90", "dump", "skey C4 0"])
    check("SEQ: the rhythms, the SEQUENCER, home; PARA opens a track, SEQ leads back", [x["screen"] for x in d[:5]] ==
          ["RHYTHM MACHINE", "SEQUENCER", "HOME", d[3]["screen"], "SEQUENCER"] and d[3]["screen"] not in ("HOME", "SEQUENCER"),
          [x["screen"] for x in d[:5]])
    on = lambda x: [i + 1 for i, c in enumerate(x["pads"]) if int(c[:2], 16) >= 0x50]
    check("the 16 pads are the steps of the drum: on, and off again", on(d[5]) == [1, 5, 9, 13] and on(d[6]) == [1, 9, 13], (on(d[5]), on(d[6])))
    check("SEQ PLAY plays the pattern, the kick is heard", d[7]["play"]["loop"] == "1" and d[7]["now"] - d[7]["hits"][0] < 2300, d[7]["hits"])
    check("a black key picks another drum: its own steps", on(d[8]) == [], on(d[8]))
    check("a white key there is a step and plays no note; PATCH leads home, the keys play", not d[9]["gated"] and
          d[10]["screen"] == "HOME" and d[10]["play"]["loop"] == "0" and d[11]["gated"] == [60], (d[9]["gated"], d[11]["gated"]))
    d, _ = run(["wait 1000", *k2, "sbtn PARA", "wait 200", pad("MIN"), pad("MIN", 0), "skey A3 90", "wait 100", "skey A3 0", "wait 100", "sbtn >", "wait 100", "skey F3 90", "wait 100",
                "skey F3 0", "wait 200", "sbtn PLAY"] + ["wait 100", "dump"] * 40 + ["sbtn PATCH", "wait 300", "dump"])
    roots = {x["shown"][0] for x in d[:-1] if x["shown"][1]}
    check("chords written into a track play back", {"Am", "Fm"} <= roots, roots)
    check(".. PATCH ends them", not d[-1]["gated"], d[-1]["gated"])


def t_flash():
    with tempfile.TemporaryDirectory() as d:
        f = d + "/flash.bin"
        img = bytearray(os.urandom(0x100000))
        img[0xEAFF8:0xEB000] = b"usrdata\0"
        img[0xAF000:0xAF010] = b"SMK37DATACHORAL\0"
        with open(f, "wb") as o:
            o.write(img)
        a, _ = run(["wait 500", "sbtn GLOBE", "sturn K5 2", "wait 3000", "sbtn PATCH", "sbtn OCT+", "wait 3000", "dump"], f)
        now = open(f, "rb").read()
        safe = [(0, 0x9D000), (0xBB000, 0xEB000), (0xF4000, 0x100000)]
        check("first start over random data and a full session: program, update, calibration, stock areas as before",
              all(now[x:y] == bytes(img[x:y]) for x, y in safe) and a[0]["refused"] == 0, a[0]["refused"])
        check("the store is ours now", now[0xAF000:0xAF010] == b"SMK37DATACORAL37")
        b, _ = run(["wait 500", "dump"], f)
        get = lambda t: re.search(r"settings: (\w+), key \d+, colour (\d+)", t["text"]).groups()
        check("the settings are back after a power-off", get(b[0]) == ("loaded", get(a[0])[1]), (get(a[0]), get(b[0])))


if __name__ == "__main__":
    T = (t_main, t_keys, t_pads, t_buttons, t_arp, t_knobs, t_easy, t_glide, t_seq, t_pedal_loop, t_wheels, t_sound, t_pets, t_piano, t_sustain, t_single, t_level, t_volume, t_mix, t_limiter, t_flash)
    for t in T:                                   # (arguments: only these; "quick": every fifth sound of the list)
        if not NAMES or t.__name__[2:] in NAMES:
            t()
    print("SMK PANEL TEST FAILED" if bad else "smk panel test passed")
    sys.exit(bad != 0)
