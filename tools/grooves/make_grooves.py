#!/usr/bin/env python3
# Don - Key Drums - groove library generator.
# All patterns here are original, written for this project and released under CC0 1.0.
# Usage: make_grooves.py <out-dir>   -> <out-dir>/<Genre>/<NN Part>.mid + index.json
#
# Notation: one string per instrument and bar, one character per step.
#   X = accent (118)  x = normal (100)  o = soft (78)  g = ghost (42)  . = rest
import json, os, random, struct, sys

PPQ = 480
K, K2, SS, SN, STK, SN2 = 36, 35, 37, 38, 39, 40
HH, PED, OH = 42, 44, 46
CR, CR2, RD, BELL, CH, SPL = 49, 57, 51, 53, 52, 55
T1, T2, T3, T4, F1, F2 = 50, 48, 47, 45, 43, 41
TOMS = [T1, T2, T4, F1, F2]
VEL = {"X": 118, "x": 100, "o": 78, "g": 42}


class Groove:
    def __init__(self, genre, bpm, steps, num=4, den=4, swing=0.0, feel="straight"):
        self.genre, self.bpm, self.steps, self.num, self.den = genre, bpm, steps, num, den
        self.swing, self.feel = swing, feel
        self.parts = []

    @property
    def bar_ticks(self):
        return PPQ * 4 * self.num // self.den

    def part(self, name, kind, bars):
        self.parts.append((name, kind, bars))


def merge(*bars):
    out = {}
    for b in bars:
        for k, v in b.items():
            if k in out:
                out[k] = "".join(c2 if c2 != "." else c1 for c1, c2 in zip(out[k], v))
            else:
                out[k] = v
    return out


def blank(n):
    return "." * n


def cut(bar, start, steps):
    """Keep only steps < start of a bar (the groove before a fill)."""
    return {k: v[:start] + blank(steps - start) for k, v in bar.items()}


def hits(steps, positions, ch="x"):
    s = ["."] * steps
    for p in positions:
        s[p] = ch
    return "".join(s)


def fill_snare(steps, start, kick_on=True):
    n = steps - start
    s = ["."] * steps
    for i in range(start, steps):
        s[i] = "o" if (i - start) < n / 2 else "x"
    s[steps - 1] = "X"
    b = {SN: "".join(s)}
    if kick_on:
        b[K] = hits(steps, [start])
    return b


def fill_toms(steps, start, per=2, tom_list=TOMS, snare_lead=True):
    b = {}
    pos = start
    seq = ([SN] if snare_lead else []) + tom_list
    i = 0
    while pos < steps:
        note = seq[min(i, len(seq) - 1)]
        for _ in range(per):
            if pos >= steps:
                break
            row = list(b.get(note, blank(steps)))
            row[pos] = "x" if (pos - start) % per == 0 else "o"
            b[note] = "".join(row)
            pos += 1
        i += 1
    b[K] = hits(steps, [p for p in range(start, steps) if (p - start) % (steps // 4 or 1) == 0])
    return b


def crash_on_one(steps, note=CR):
    return {note: hits(steps, [0], "X"), K: hits(steps, [0], "X")}


def count_in(steps, beats):
    per = steps // beats
    return {STK: hits(steps, [i * per for i in range(beats)], "x")}


def ending(steps, groove, beats):
    return [merge(cut(groove, steps // 2, steps), fill_toms(steps, steps // 2, per=max(1, steps // 8))),
            {CR: hits(steps, [0], "X"), CR2: hits(steps, [0], "x"), K: hits(steps, [0], "X")}]


def standard_parts(g, verse, verse_b, chorus, beats=4, intro=None):
    s = g.steps
    g.part("Intro", "intro", intro or [count_in(s, beats), merge(verse, crash_on_one(s))])
    g.part("Verse A", "loop", [verse, verse])
    g.part("Verse B", "loop", [verse_b, verse_b])
    g.part("Chorus", "loop", [merge(chorus, crash_on_one(s)), chorus])
    g.part("Fill 1", "fill", [merge(cut(verse, s * 3 // 4, s), fill_snare(s, s * 3 // 4))])
    g.part("Fill 2", "fill", [merge(cut(verse, s // 2, s), fill_toms(s, s // 2, per=max(1, s // 8)))])
    g.part("Fill 3", "fill", [fill_toms(s, 0, per=max(1, s // 6))])
    g.part("Ending", "ending", ending(s, chorus, beats))


def build():
    gs = []

    # ---- Rock -----------------------------------------------------------------------
    g = Groove("Rock", 120, 16)
    v = {HH: "x.o.x.o.x.o.x.o.", K: "x.......x.x.....", SN: "....x.......x..."}
    vb = {HH: "x.o.x.o.x.o.x.o.", K: "x.....x.x.x.....", SN: "....x.......x..g"}
    c = {RD: "x.o.x.o.x.o.x.o.", K: "x.....x.x.......", SN: "....X.......X..."}
    standard_parts(g, v, vb, c)
    gs.append(g)

    # ---- Pop ------------------------------------------------------------------------
    g = Groove("Pop", 104, 16)
    v = {HH: "x.o.x.o.x.o.x...", OH: "..............x.", K: "x.....x...x.....", SN: "....x.......x..."}
    vb = {SS: "....x.......x...", HH: "xoxoxoxoxoxoxoxo", K: "x.....x...x....."}
    c = {HH: "x.x.x.x.x.x.x.x.", K: "x.....x.x.....x.", SN: "....X.......X..."}
    standard_parts(g, v, vb, c)
    gs.append(g)

    # ---- Reggae (one drop / rockers / steppers) --------------------------------------
    g = Groove("Reggae", 76, 12, swing=0.0, feel="triplet")
    one_drop = {HH: "x.ox.ox.ox.o", K: "......x.....", SS: "......x....."}
    rockers = {HH: "x.ox.ox.ox.o", K: "x.....x.....", SS: "......x....."}
    steppers = {HH: "x.ox.ox.ox.o", OH: "..x.....x...", K: "x..x..x..x..", SN: "......x....."}
    standard_parts(g, one_drop, rockers, steppers)
    gs.append(g)

    # ---- Funk -----------------------------------------------------------------------
    g = Groove("Funk", 98, 16, swing=0.12)
    v = {HH: "xoxoxoxoxoxoxoxo", K: "x.x....x..x.....", SN: "....X..g.g..X..g"}
    vb = {HH: "xoxoxoxoxoxoxo..", OH: "..............x.", K: "x..x...x..x..x..", SN: "....X..g.g.gX..."}
    c = {HH: "x.x.x.x.x.x.x.x.", OH: "..x...x...x...x.", K: "x.x...x...x.....", SN: "....X.......X..."}
    standard_parts(g, v, vb, c)
    gs.append(g)

    # ---- Blues shuffle (12/8 feel) ---------------------------------------------------
    g = Groove("Blues Shuffle", 92, 12, feel="triplet")
    v = {HH: "x.ox.ox.ox.o", K: "x.....x.....", SN: "...x.....x.."}
    vb = {RD: "x.ox.ox.ox.o", PED: "...x.....x..", K: "x....ox....o", SN: "...x.....x.."}
    c = {RD: "x.xx.xx.xx.x", K: "x..x..x..x..", SN: "...X.....X.."}
    standard_parts(g, v, vb, c)
    gs.append(g)

    # ---- Jazz swing ------------------------------------------------------------------
    g = Groove("Jazz Swing", 140, 12, feel="triplet")
    v = {RD: "x..x.xx..x.x", PED: "...x.....x..", K: "g..g..g..g.."}
    vb = {RD: "x..x.xx..x.x", PED: "...x.....x..", SN: "..g.....g..g", K: "g.....g....."}
    c = {RD: "x..x.xx..x.x", PED: "...x.....x..", SN: ".....g..x...", K: "g..g..g..g.."}
    standard_parts(g, v, vb, c)
    gs.append(g)

    # ---- Bossa Nova -----------------------------------------------------------------
    g = Groove("Bossa Nova", 132, 16)
    v = {HH: "o.o.o.o.o.o.o.o.", K: "o..xo..xo..xo..x", SS: "x..x..x...x..x.."}
    vb = {HH: "o.o.o.o.o.o.o.o.", K: "o..xo..xo..xo..x", SS: "..x..x...x..x..."}
    c = {RD: "x.o.x.o.x.o.x.o.", K: "o..xo..xo..xo..x", SS: "x..x..x...x..x..", PED: "....x.......x..."}
    standard_parts(g, v, vb, c)
    gs.append(g)

    # ---- Cumbia ---------------------------------------------------------------------
    g = Groove("Cumbia", 94, 16)
    v = {HH: "xoxoxoxoxoxoxoxo", K: "x.......x.......", SS: "....x.......x..."}
    vb = {HH: "xox.xox.xox.xox.", OH: "...x...x...x...x", K: "x.......x.......", SS: "....x.......x..."}
    c = {RD: "x.o.x.o.x.o.x.o.", K: "x...x...x...x...", SN: "....x.......x...", OH: "..x...x...x...x."}
    standard_parts(g, v, vb, c)
    gs.append(g)

    # ---- Salsa (2-bar patterns, cut time feel) ---------------------------------------
    g = Groove("Salsa", 180, 8)
    cas_a = {BELL: "x.xx.x.x", K: "...x..x.", SS: "..x.x..."}
    cas_b = {BELL: "x.x.xx.x", K: "...x..x.", SS: "x..x..x."}
    mam_a = {RD: "x.xx.x.x", K: "...x..x.", SN: "..x.x..."}
    mam_b = {RD: "x.x.xx.x", K: "...x..x.", SN: "x..x..x."}
    s = 8
    g.part("Intro", "intro", [count_in(s, 4), merge(cas_a, crash_on_one(s))])
    g.part("Verse A", "loop", [cas_a, cas_b])
    g.part("Verse B", "loop", [merge(cas_a, {HH: "o.o.o.o."}), merge(cas_b, {HH: "o.o.o.o."})])
    g.part("Chorus", "loop", [merge(mam_a, crash_on_one(s)), mam_b])
    g.part("Fill 1", "fill", [merge(cut(cas_a, 6, s), fill_snare(s, 6))])
    g.part("Fill 2", "fill", [merge(cut(cas_a, 4, s), fill_toms(s, 4, per=1))])
    g.part("Fill 3", "fill", [fill_toms(s, 0, per=2)])
    g.part("Ending", "ending", ending(s, mam_a, 4))
    gs.append(g)

    # ---- Reggaeton (dembow) ----------------------------------------------------------
    g = Groove("Reggaeton", 94, 16)
    v = {K: "x...x...x...x...", SN2: "...x..x....x..x.", HH: "x.x.x.x.x.x.x.x."}
    vb = {K: "x...x...x...x...", SN2: "...x..x....x..x.", SS: "...x..x....x..x.", HH: "xoxoxoxoxoxoxoxo"}
    c = {K: "x...x...x...x...", SN: "...x..x....x..x.", OH: "..x...x...x...x.", HH: "x...x...x...x..."}
    standard_parts(g, v, vb, c)
    gs.append(g)

    # ---- Metal ----------------------------------------------------------------------
    g = Groove("Metal", 160, 16)
    v = {HH: "x.x.x.x.x.x.x.x.", K: "x.x.x.x.x.x.x.x.", SN: "....X.......X..."}
    vb = {RD: "x...x...x...x...", K: "xxxxxxxxxxxxxxxx", SN: "....X.......X..."}
    c = {CH: "x...x...x...x...", K: "xxxxxxxxxxxxxxxx", SN: "....X.......X..."}
    standard_parts(g, v, vb, c)
    gs.append(g)

    # ---- Ballad 6/8 -----------------------------------------------------------------
    g = Groove("Ballad 6-8", 58, 12, num=6, den=8)
    v = {HH: "x.o.o.x.o.o.", K: "x.........o.", SS: "......x....."}
    vb = {HH: "x.o.o.x.o.o.", K: "x.....o...o.", SN: "......x....."}
    c = {RD: "x.o.o.x.o.o.", K: "x.....o...o.", SN: "......X....."}
    standard_parts(g, v, vb, c, beats=2)
    gs.append(g)

    return gs


# ------------------------------------------------------------------------------------
def vlq(n):
    b = [n & 0x7F]
    n >>= 7
    while n:
        b.append((n & 0x7F) | 0x80)
        n >>= 7
    return bytes(reversed(b))


def render(g, bars, seed):
    rnd = random.Random(seed)
    step_ticks = g.bar_ticks // g.steps
    events = []
    for bi, bar in enumerate(bars):
        for note, row in bar.items():
            assert len(row) == g.steps, (g.genre, note, row)
            for i, ch in enumerate(row):
                if ch == ".":
                    continue
                t = bi * g.bar_ticks + i * step_ticks
                if g.swing and i % 2 == 1:
                    t += int(step_ticks * g.swing)
                on_beat = i % max(1, g.steps // 4) == 0
                if not (note in (K, K2) and on_beat):
                    t += rnd.randint(-5, 5)
                v = VEL[ch] + rnd.randint(-5, 5)
                if note in (HH, RD, BELL) and not on_beat and ch in "xo":
                    v -= 6
                events.append((max(0, t), 0x99, note, max(1, min(127, v))))
                events.append((max(0, t) + step_ticks // 2, 0x89, note, 0))
    events.sort(key=lambda e: (e[0], e[1] == 0x99))
    return events, len(bars) * g.bar_ticks


def write_mid(path, g, bars, seed):
    events, length = render(g, bars, seed)
    tr = vlq(0) + b"\xff\x58\x04" + bytes([g.num, {4: 2, 8: 3}[g.den], 24, 8])
    tr += vlq(0) + b"\xff\x51\x03" + (60000000 // g.bpm).to_bytes(3, "big")
    tr += vlq(0) + b"\xff\x03" + vlq(len(g.genre)) + g.genre.encode()
    last = 0
    for t, st, n, v in events:
        tr += vlq(t - last) + bytes([st, n, v])
        last = t
    tr += vlq(max(0, length - last)) + b"\xff\x2f\x00"
    with open(path, "wb") as f:
        f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, PPQ) + b"MTrk" + struct.pack(">I", len(tr)) + tr)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "grooves"
    index = []
    for gi, g in enumerate(build()):
        d = os.path.join(out, g.genre)
        os.makedirs(d, exist_ok=True)
        entry = {"genre": g.genre, "bpm": g.bpm, "num": g.num, "den": g.den, "parts": []}
        for pi, (name, kind, bars) in enumerate(g.parts):
            fname = f"{g.genre} - {pi + 1:02d} {name}.mid"
            write_mid(os.path.join(d, fname), g, bars, gi * 100 + pi)
            entry["parts"].append({"name": name, "kind": kind, "bars": len(bars), "file": f"{g.genre}/{fname}"})
        index.append(entry)
    with open(os.path.join(out, "index.json"), "w") as f:
        json.dump({"license": "CC0-1.0", "ppq": PPQ, "grooves": index}, f, indent=1)
    print(f"wrote {sum(len(e['parts']) for e in index)} grooves in {len(index)} genres to {out}")


if __name__ == "__main__":
    main()
