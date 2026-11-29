#!/usr/bin/env python3
# Generates the palette of src/Palette.h (run once; the result is fixed there).
# Extends cfdmsh's 21 colors with farthest-point sampling in CIELAB
# (deterministic: a fixed RGB grid of candidates, no randomness).
base = [(255,0,0),(0,0,255),(0,255,0),(0,255,255),(255,0,128),(255,128,0),(255,255,0),
        (235,235,235),(20,20,20),(255,0,255),(255,128,128),(128,255,128),(0,128,255),
        (255,255,128),(255,128,255),(128,255,255),(128,0,255),(0,255,128),(128,128,255),
        (128,255,0),(128,128,128)]
def lab(c):
    def lin(v):
        v /= 255
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    r, g, b = map(lin, c)
    x = (0.4124*r + 0.3576*g + 0.1805*b) / 0.95047
    y = 0.2126*r + 0.7152*g + 0.0722*b
    z = (0.0193*r + 0.1192*g + 0.9505*b) / 1.08883
    f = lambda t: t ** (1/3) if t > 0.008856 else 7.787*t + 16/116
    fx, fy, fz = f(x), f(y), f(z)
    return (116*fy - 16, 500*(fx - fy), 200*(fy - fz))
def d(a, b): return sum((p - q) ** 2 for p, q in zip(a, b)) ** 0.5
steps = range(0, 256, 17)
cands = [(r, g, b) for r in steps for g in steps for b in steps]
cands = [c for c in cands if 25 < lab(c)[0] < 92]  # no near-black / near-white
pal = list(base); labs = [lab(c) for c in pal]
mind = [min(d(lab(c), l) for l in labs) for c in cands]
while len(pal) < 64:
    i = max(range(len(cands)), key=lambda k: mind[k])
    c = cands[i]; pal.append(c); lc = lab(c)
    mind = [min(m, d(lab(x), lc)) for m, x in zip(mind, cands)]

# Near-white and near-black of cfdmsh: light and dark gray instead (after the
# sampling, so that the other colors stay the same).
pal = [(200, 200, 200) if c == (235, 235, 235) else (64, 64, 64) if c == (20, 20, 20) else c for c in pal]
print(", ".join("0x%02x%02x%02x" % c for c in pal))
