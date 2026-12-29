#!/usr/bin/env python3
"""Compare two census.csv runs (low fps first, high fps second). Prints per function calls per second and per frame."""
import sys, collections
def load(p):
    secs = collections.Counter(); frames = collections.Counter(); calls = collections.defaultdict(lambda: collections.Counter()); cls = {}
    seen = set()
    for l in open(p).read().split("\n")[1:]:
        if not l: continue
        t, fps, fr, addr, c, n = l.split(",")
        fps = int(fps); fr = int(fr)
        key = (t, fps)
        calls[addr][fps] += int(n); cls[addr] = c
        if (t, fps) not in seen:
            seen.add((t, fps)); secs[fps] += fr / fps; frames[fps] += fr
    return secs, frames, calls, cls
a, b = sys.argv[1], sys.argv[2]
sa, fa, ca, cl = load(a); sb, fb, cb, cl2 = load(b); cl.update(cl2)
lo = max(sa, key=lambda f: sa[f]); hi = max(sb, key=lambda f: sb[f])  # the frame rate each run mostly used
print("run A: %d fps %.1f s %d frames | run B: %d fps %.1f s %d frames" % (lo, sa[lo], fa[lo], hi, sb[hi], fb[hi]))
print("%-8s %-5s %8s %8s %9s %9s %7s  verdict" % ("addr", "cls", "A/s", "B/s", "A/frame", "B/frame", "B/A"))
rows = []
for addr in set(ca) | set(cb):
    na, nb = ca[addr][lo], cb[addr][hi]
    ra, rb = na / sa[lo], nb / sb[hi]
    fra, frb = na / fa[lo], nb / fb[hi]
    ratio = rb / ra if ra > 0 else float("inf")
    if na + nb < 20: v = "too few calls"
    elif ra == 0 or rb == 0: v = "only in one run"
    elif ratio > 0.75 * hi / lo: v = "PER FRAME (scales with fps)"
    elif ratio < 1.35: v = "per second (fine)"
    else: v = "in between"
    rows.append((v, addr, cl[addr], ra, rb, fra, frb, ratio))
order = {"PER FRAME (scales with fps)": 0, "in between": 1, "only in one run": 2, "per second (fine)": 3, "too few calls": 4}
for v, addr, c, ra, rb, fra, frb, r in sorted(rows, key=lambda x: (order[x[0]], -x[3])):
    print("%-8s %-5s %8.1f %8.1f %9.3f %9.3f %7.2f  %s" % (addr, c, ra, rb, fra, frb, r, v))
