"""A small recorded grand piano for Coral37: seven Steinway notes (VCSL, CC0) as a short real start (IMA ADPCM) and the
strength of their overtones at four later moments. Run: python make_piano.py [smk_piano.h]. render() is the model of the
player in firmware/src/eng_animal.c."""
import sys, wave
from pathlib import Path
import numpy as np
HERE = Path(__file__).parent; FS, RATE = 44100, 22050
#        note  start s  lowest overtones in table 1, size of table 2
NOTES = [("C3", 48, .30, 6, 256), ("F#3", 54, .28, 6, 256), ("C4", 60, .26, 4, 256), ("F#4", 66, .22, 3, 128),
         ("C5", 72, .19, 2, 128), ("F#5", 78, .16, 2, 128), ("C6", 84, .14, 1, 128)]
LOW, FADE, AT = 128, 1024, (0, .6, 2., 5.)       # table 1; crossfade in samples of 22050 Hz; the moments in s after it
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190,
        209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272,
        2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
        18500, 20350, 22385, 24623, 27086, 29794, 32767]
IDX = [-1, -1, -1, -1, 2, 4, 6, 8]
hz = lambda m: 440 * 2 ** ((m - 69) / 12)


def load(name):
    with wave.open(str(HERE / f"originals/JHPiano_Sus_Close_{name}_vl3_rr1.wav")) as w:
        d = np.frombuffer(w.readframes(w.getnframes()), np.uint8).reshape(-1, 3)
    return (((d[:, 2].astype(np.int8).astype(int) << 16) | (d[:, 1].astype(int) << 8) | d[:, 0]) / 8388608).reshape(-1, 2)


def partials(x, f):
    """the overtones of a held note: their frequencies in Hz and strengths over the first second and a half"""
    W = 32768; s = x[4410:4410 + W] * np.hanning(W); S = abs(np.fft.rfft(s, 4 * W)); h = FS / (4 * W); F, A, B = [], [], 1e-4
    for k in range(1, 25):
        g = k * f * (1 + B * k * k) ** .5
        if g > 9500: break
        a, b = int(g * (1 - .008) / h), int(g * (1 + .012) / h); i = a + int(S[a:b].argmax()); fl = np.median(S[a - 40:b + 40])
        q = i * h
        if S[i] > 6 * fl and k > 2: B = max(1e-5, min(2e-3, .5 * B + .5 * ((q / (k * F[0])) ** 2 - 1) / (k * k)))
        F.append(q if S[i] > 6 * fl else g); A.append(S[i])
    return np.array(F), np.array(A)


def fit(x, t, F, win):
    """complex strengths of the overtones F around the moment t (s)"""
    c, h = int(t * FS), int(win * FS / 2); a = max(0, c - h); n = (np.arange(a, c + h) - c) / FS; w = np.hanning(len(n))
    P = 2 * np.pi * n[:, None] * F[None]; M = np.hstack([np.cos(P), -np.sin(P)]) * w[:, None]
    q = np.linalg.lstsq(M, x[a:c + h] * w, rcond=1e-4)[0]; return q[:len(F)] + 1j * q[len(F):]


def encode(x):
    pred = idx = 0; nib, out = [], []
    for s in np.clip(np.round(x), -32768, 32767).astype(int):
        step, d = STEP[idx], int(s) - pred; code = 8 if d < 0 else 0; d = abs(d); vd = step >> 3
        if d >= step: code |= 4; d -= step; vd += step
        if d >= step >> 1: code |= 2; d -= step >> 1; vd += step >> 1
        if d >= step >> 2: code |= 1; vd += step >> 2
        pred = max(-32768, min(32767, pred - vd if code & 8 else pred + vd)); idx = max(0, min(88, idx + IDX[code & 7])); nib.append(code); out.append(pred)
    if len(nib) & 1: nib.append(0)
    return bytes(nib[i] | nib[i + 1] << 4 for i in range(0, len(nib), 2)), np.array(out)


def resample(x, ratio):
    """x played at ratio times its speed after a clean low-pass at 0.46 / ratio of the rate (windowed sinc)"""
    n = int(len(x) / ratio); p = np.arange(n) * ratio; i = np.floor(p).astype(int); c = min(1, .94 / ratio); y = np.zeros(n)
    for k in range(-40, 41):
        d = p - (i + k); y += np.where((i + k >= 0) & (i + k < len(x)), x[np.clip(i + k, 0, len(x) - 1)], 0) * c * np.sinc(c * d) * (.5 + .5 * np.cos(np.pi * np.clip(d / 41, -1, 1)))
    return y


def build(name, m, start, nlow, size):
    X = load(name); f = hz(m); on = max(0, int(np.argmax(abs(X).max(1) > abs(X).max() * .02)) - 40)
    P = [partials(X[on:, c], f) for c in (0, 1)]; k = min(len(P[0][1]), len(P[1][1])); db = [20 * np.log10(p[1][:k] / p[1].max()) for p in P]
    mean = 10 * np.log10((10 ** (db[0] / 10) + 10 ** (db[1] / 10)) / 2); W8 = np.array([5, 2, 1, 1, 1, 1, 1, 1])[:k]; c = int((abs(db[1] - mean)[:8] * W8).sum() < (abs(db[0] - mean)[:8] * W8).sum())   # (the lowest tone counts most)
    x = X[on:, c]; F, A = P[c]; base = float((A[:4] ** 2 * F[:4] / np.arange(1, len(F[:4]) + 1)).sum() / (A[:4] ** 2).sum()); tune = f / base       # (one microphone, the one nearer to the two together; tuned to the key)
    n = int(start * RATE); s = resample(x[:int((start + .1) * FS)], 2 * tune)[:n]; s[:24] *= np.linspace(0, 1, 24)
    peak = abs(s).max(); g = 29000 / peak; data, dec = encode(s * g)
    ts = (n - FADE) / RATE; K = np.arange(1, len(F) + 1); low = K <= nlow
    c0 = fit(x, ts / 1 * tune, F, max(.05, 7 / f)); ph = np.angle(c0)          # (the phases where the crossfade starts)
    frames = []
    for j, d in enumerate(AT):                    # (each strength is the mean around its moment: no beat is frozen)
        T = [ts + .02 + u for u in (0, .015, .03)] if j == 0 else [ts + d * (1 + u) for u in np.linspace(-.25, .25, 9)]
        frames.append(np.sqrt(np.mean([abs(fit(x, t, F, max(.06, 8 / f))) ** 2 for t in T], 0)))
    st = 1200 * np.log2(F / (K * base)); w = frames[0] ** 2 * ~low; stretch = float((st * w).sum() / w.sum()) if w.sum() else 0
    tab, lev = [], []
    for a in frames:
        for sel, N in ((low, LOW), (~low, size)):
            z = sum(a[i] * np.cos(2 * np.pi * K[i] * np.arange(N) / N + ph[i]) for i in np.where(sel)[0] if K[i] < N / 2); p = abs(z).max() + 1e-9
            tab.append(np.round(z / p * 127).astype(np.int8)); lev.append(20 * np.log10(p * g / 32768 + 1e-9))
    lev = np.array(lev).reshape(4, 2)
    for j in range(1, 4): lev[j] = np.minimum(lev[j], lev[j - 1] - 3 * (AT[j] - AT[j - 1]))
    rms = np.sqrt((x[int(.05 * FS):int(.45 * FS)] ** 2).mean()) * g / 32768
    return dict(name=name, note=m, mic=c, n=n, data=data, dec=dec, size=size, tab=tab, lev=lev, stretch=stretch, rms=rms, x=x, on=on, tune=tune, g=g / 32768, F=F)


def render(z, note, sec, gain=1.0):
    """the player: the start, then the two tables, each between its two nearest moments"""
    r = hz(note) / hz(z["note"]); N = int(sec * FS); y = np.zeros(N); p = np.arange(N) * r * RATE / FS; d = np.append(z["dec"], 0) / 32768
    i = np.minimum(p.astype(int), z["n"] - 1); w = np.clip((p - (z["n"] - FADE)) / FADE, 0, 1); a = (d[i] + (d[i + 1] - d[i]) * (p - i)) * (p < z["n"] - 1); q = np.maximum(0, p - (z["n"] - FADE)) / RATE * hz(z["note"])
    t = np.maximum(0, np.arange(N) / FS - (z["n"] - FADE) / RATE / r); seg = np.searchsorted(AT, t, "right") - 1; sg = np.minimum(seg, 2); u = (t - np.array(AT)[sg]) / np.diff(AT)[sg]; b = 0
    for h in (0, 1):
        T = np.array([z["tab"][2 * j + h] for j in range(4)]) / 127; S = T.shape[1]; k = (q * (2 ** (z["stretch"] / 1200) if h else 1)) % 1 * S; k0 = k.astype(int) % S; k1 = (k0 + 1) % S; fr = k - np.floor(k); v = np.clip(u, 0, 1)
        rd = lambda g: T[g, k0] * (1 - fr) + T[g, k1] * fr; L = z["lev"][:, h]; db = L[sg] + (L[sg + 1] - L[sg]) * u; b = b + (rd(sg) * (1 - v) + rd(sg + 1) * v) * 10 ** (db / 20)
    return (a * (1 - w) + b * w) * gain


# how loud each note is (dB, mean over 0.05 to 0.45 s): a little softer to the top, as the recordings are
LOUD = np.interp([n[1] for n in NOTES], [48, 60, 84], [-17, -17.5, -20])


def header(Z, out):
    """smk_piano.h: the starts, the tables, and per note what eng_animal.c needs"""
    start, tabs, rows = b"", b"", []
    for z, loud in zip(Z, LOUD):
        inc = hz(z["note"]) / FS * 2 ** 32
        lev = ", ".join("{%d, %d}" % tuple(np.round(np.maximum(l, -90) / -20 * np.log2(10) * 4096).astype(int)) for l in z["lev"])
        rows.append("    {%d, %d, %d, %d, %d, %d, %d, {%s}},   /* %s */" % (len(start), len(tabs), z["n"], round(2 ** 39 / inc), round((2 ** (z["stretch"] / 1200) - 1) * 65536),
                    round(10 ** (loud / 20) / z["rms"] * 4096), int(np.log2(z["size"])), lev, z["name"]))
        start += z["data"]
        for j in range(4): tabs += z["tab"][2 * j].tobytes() + z["tab"][2 * j + 1].tobytes()
    L = ["/* generated by sounds/make_piano.py from the Versilian Community Sample Library (CC0 1.0), \"Grand Piano,",
         " * Steinway B\": the start of seven notes (IMA ADPCM, 22050 Hz), then their overtones at four moments (one period each) */",
         "#define PN_FADE %du" % FADE, "/* when, in samples after the start: */", "static const uint32_t PN_AT[4] = {%s};" % ", ".join(str(round(a * FS)) for a in AT),
         "typedef struct { uint16_t off, tab, n; uint32_t k; uint16_t stretch, gain; uint8_t log2; uint16_t lev[4][2]; } pn_note_t;",
         "/* k: 2^39 / the note's phase increment; stretch: of table 2, Q16; gain Q12; lev: -log2 of each table's level, Q12 */",
         "static const pn_note_t PN_NOTE[%d] = {" % len(Z), *rows, "};"]
    for t, n, d in (("uint8_t", "PN_START", start), ("int8_t", "PN_TAB", np.frombuffer(tabs, np.int8))):
        L += ["static const %s %s[%d] = {" % (t, n, len(d)), *[",".join(map(str, d[i:i + 40])) + "," for i in range(0, len(d), 40)], "};"]
    Path(out).write_text("\n".join(L) + "\n", newline="\n"); print(out)


if __name__ == "__main__":
    Z = [build(*n) for n in NOTES]; total = 0
    for z in Z:
        b = len(z["data"]) + 4 * (LOW + z["size"]); total += b
        print(f'{z["name"]:3s} mic {z["mic"]} {z["n"] / RATE:.2f} s {b} B  stretch {z["stretch"]:.0f} c  tune {1200 * np.log2(z["tune"]):.1f} c  low/high dB', " ".join(f"{a:.0f}/{c:.0f}" for a, c in z["lev"]), f'rms {20 * np.log10(z["rms"]):.1f}')
        y = render(z, z["note"], 6); ref = resample(z["x"][:int(6.2 * FS)], z["tune"])[:len(y)] * z["g"]; row = []
        for t in (.02, .1, z["n"] / RATE - .02, .5, 1, 2, 4):          # beside the recording: level, and the overtones' mean distance
            i = int(t * FS); W = 8192; A, B = (abs(np.fft.rfft(v[i:i + W] * np.hanning(W))) for v in (y, ref)); E = lambda S: [20 * np.log10(np.sqrt((S[int(max(1, (k - .4) * hz(z["note"]) * W / FS)):int((k + .4) * hz(z["note"]) * W / FS) + 1] ** 2).sum()) + 1e-6) for k in range(1, 9)]
            a, c = np.array(E(A)), np.array(E(B)); wt = 10 ** ((c - c.max()) / 20); row.append(f"{t:.2f}s {10 * np.log10((A ** 2).sum() / (B ** 2).sum()):+.0f}dB/{(abs(a - c) * wt).sum() / wt.sum():.1f}")
        print("     ", "  ".join(row))
    print("together", total, "bytes")
    if len(sys.argv) > 1: header(Z, sys.argv[1])
