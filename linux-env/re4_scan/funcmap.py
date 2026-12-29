#!/usr/bin/env python3
"""Maps return addresses (from sample.csv) to the function that contains them: funcmap.py addr [addr ...]
Prints function start, size, number of instructions, calls out, and whether it reads deltaTime (0x70 off the global at 0xc05f3c)."""
import sys, bisect, os
sys.argv_saved = sys.argv; sys.argv = [sys.argv[0]]
import scan
fs = scan.load_listing()
starts = [s for s, _ in fs]
def info(a):
    i = bisect.bisect_right(starts, a) - 1
    s, ins = fs[i]
    last = ins[-1][0]
    calls = [x for x in ins if x[1].startswith("call")]
    dt = any("0x70(" in x[2] for x in ins)
    return s, last - s, len(ins), len(calls), dt
for a in sys.argv_saved[1:]:
    a = int(a, 16)
    s, size, n, c, dt = info(a)
    print("%08x -> func %08x size %5d ins %4d calls %3d deltaTime %s" % (a, s, size, n, c, dt))
