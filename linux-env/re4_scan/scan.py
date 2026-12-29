#!/usr/bin/env python3
"""
Static scan of bio4.exe for code that assumes a fixed 30 ticks per second.

It reads an llvm-objdump (AT&T syntax) listing of the game's .text and looks, function by function, for:
  * tick counters   : decl/subl $1 (or incl/addl $1) on an object field, e.g. a timer that counts down once per tick
  * accumulations   : field += constant (fadds/faddl/fsubs ... CONST between a load and a store of the same field)
  * smoothing       : field = field * CONST (+ ...) with CONST read from .rdata (ease factors like 0.3, 0.8)
  * delta time use  : functions that already read deltaTime (global pointer 0xC05F3C, offset +0x70)
  * known fixed     : functions that call helpers already scaled by re4_tweaks (turn helpers) or lie in the door code

Output: report.md (summary and ranked functions) and sites.csv (every site) next to this script.

Usage:  python3 scan.py [bio4.exe] [bio4.asm]
        (if the listing is missing it is generated with: llvm-objdump -d --no-show-raw-insn bio4.exe)
"""
import collections
import csv
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
EXE = sys.argv[1] if len(sys.argv) > 1 else "/mnt/Gaming/Games/steamapps/common/Resident Evil 4/Bin32/bio4.exe"
ASM = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, "bio4.asm")

# Addresses that are already handled by re4_tweaks, so they should not be listed as open work.
DT_GLOBAL = "0xc05f3c"                     # pointer to the global struct, deltaTime_70 is at +0x70
FIXED_HELPERS = {"0x40f3c6", "0x408878"}    # turn step helper, angle approach helper (thunks)
FIXED_RANGES = [(0x5C0000, 0x5D0000, "door code (DoorSpeedFix)")]

OBJ_REGS = ("%esi", "%edi", "%ebx", "%ecx", "%edx", "%eax")
FIELD_RE = re.compile(r"^(0x[0-9a-f]+)?\((%e[a-z]{2})\)$")


# ---------------------------------------------------------------- PE constants
class Pe:
    def __init__(self, path):
        self.d = open(path, "rb").read()
        pe = struct.unpack_from("<I", self.d, 0x3C)[0]
        n = struct.unpack_from("<H", self.d, pe + 6)[0]
        opt = struct.unpack_from("<H", self.d, pe + 20)[0]
        self.base = struct.unpack_from("<I", self.d, pe + 24 + 28)[0]
        self.secs = []
        for i in range(n):
            o = pe + 24 + opt + i * 40
            vs, va, rs, rp = struct.unpack_from("<IIII", self.d, o + 8)
            self.secs.append((va, rs, rp))

    def off(self, addr):
        rva = addr - self.base
        for va, rs, rp in self.secs:
            if va <= rva < va + rs:
                return rp + rva - va
        return None

    def f32(self, addr):
        o = self.off(addr)
        return struct.unpack_from("<f", self.d, o)[0] if o is not None and o + 4 <= len(self.d) else None

    def f64(self, addr):
        o = self.off(addr)
        return struct.unpack_from("<d", self.d, o)[0] if o is not None and o + 8 <= len(self.d) else None


def fmt(v):
    if v is None:
        return "?"
    if v != v or abs(v) > 1e9:
        return "nan"
    return "%.6g" % v


# ---------------------------------------------------------------- listing
def load_listing():
    if not os.path.exists(ASM):
        print("generating listing with llvm-objdump ...", file=sys.stderr)
        with open(ASM, "w") as f:
            subprocess.check_call(["llvm-objdump", "-d", "--no-show-raw-insn", EXE], stdout=f)
    functions = []   # list of (start, [(addr, op, args)])
    cur = []
    prev_int3 = True
    with open(ASM, "r", errors="replace") as f:
        for line in f:
            i = line.find(":")
            if i < 0 or i > 12:
                continue
            try:
                addr = int(line[:i], 16)
            except ValueError:
                continue
            ins = line[i + 1:].strip()
            if not ins:
                continue
            sp = ins.find("\t")
            op, args = (ins, "") if sp < 0 else (ins[:sp], ins[sp + 1:].split("#")[0].strip())
            if op == "int3":
                if cur:
                    functions.append((cur[0][0], cur))
                    cur = []
                prev_int3 = True
                continue
            cur.append((addr, op, args))
            prev_int3 = False
    if cur:
        functions.append((cur[0][0], cur))
    return functions


def split_args(a):
    # "src, dst" (AT&T); commas inside parentheses do not occur for the forms we match
    return [p.strip() for p in a.split(",")]


TEXT_END = 0xB05E06          # end of .text; everything after it is data that the disassembler mis-decodes
STATE_FIELDS = {0xFC, 0xFD, 0xFE, 0xFF}   # routine numbers (state machine steps), not timers


def field_of(operand):
    m = FIELD_RE.match(operand)
    if not m or m.group(2) not in OBJ_REGS:
        return None
    off = int(m.group(1), 16) if m.group(1) else 0
    if off > 0x2000:                       # not a plausible object field
        return None
    return (m.group(2), off)


# ---------------------------------------------------------------- analysis
ADD_OPS = {"fadds", "faddl", "fsubs", "fsubl", "fsubrs", "fsubrl"}
MUL_OPS = {"fmuls", "fmull", "fdivs", "fdivl", "fdivrs", "fdivrl"}
LOAD_OPS = {"flds", "fldl"}
STORE_OPS = {"fstps", "fstpl", "fsts", "fstl"}


def abs_const(operand):
    if operand.startswith("0x") and "(" not in operand:
        try:
            v = int(operand, 16)
        except ValueError:
            return None
        return v if 0x400000 <= v < 0x2000000 else None
    return None


def analyse(functions, pe):
    sites = []
    funcs = []
    for start, ins in functions:
        n = len(ins)
        uses_dt = False
        calls_fixed = False
        fixed_range = None
        for lo, hi, why in FIXED_RANGES:
            if lo <= start < hi:
                fixed_range = why
        counters = []
        accum = []
        smooth = []
        if start >= TEXT_END:
            continue
        for k, (addr, op, args) in enumerate(ins):
            # delta time: movl 0xc05f3c, %reg ; ... 0x70(%reg)
            if DT_GLOBAL in args and op == "movl":
                dst = split_args(args)[-1]
                for j in range(k + 1, min(k + 6, n)):
                    if "0x70(" + dst + ")" in ins[j][2]:
                        uses_dt = True
                        break
            if op == "calll" and args.split()[0] in FIXED_HELPERS:
                calls_fixed = True
            # counters
            if op in ("decl", "decw", "decb"):
                f = field_of(args)
                if f and f[1] not in STATE_FIELDS:
                    counters.append((addr, "dec", f))
            elif op in ("subl", "subw", "subb", "addl", "addw", "addb"):
                p = split_args(args)
                if len(p) == 2:
                    f = field_of(p[1])
                    if f:
                        if (op.startswith("sub") and p[0] == "$0x1") or (op.startswith("add") and p[0] == "$-1"):
                            counters.append((addr, "dec", f))
            # float constants
            if op in ADD_OPS or op in MUL_OPS:
                c = abs_const(args)
                if c is None:
                    continue
                val = pe.f64(c) if op.endswith("l") else pe.f32(c)
                lo = max(0, k - 7)
                hi = min(n, k + 8)
                loaded = None
                stored = None
                for j in range(lo, k):
                    if ins[j][1] in LOAD_OPS:
                        f = field_of(ins[j][2])
                        if f:
                            loaded = f
                for j in range(k + 1, hi):
                    if ins[j][1] in STORE_OPS:
                        f = field_of(ins[j][2])
                        if f:
                            stored = f
                            break
                if op in ADD_OPS and stored is not None and loaded == stored:
                    accum.append((addr, op, val, stored))
                elif op in MUL_OPS and stored is not None and loaded == stored:
                    smooth.append((addr, op, val, stored))
        total = len(counters) + len(accum) + len(smooth)
        funcs.append(dict(start=start, size=n, uses_dt=uses_dt, calls_fixed=calls_fixed, fixed_range=fixed_range,
                          counters=counters, accum=accum, smooth=smooth, total=total))
        for addr, kind, f in counters:
            sites.append((start, addr, "counter-" + kind, "+0x%x" % f[1], ""))
        for addr, op, val, f in accum:
            sites.append((start, addr, "step", "+0x%x" % f[1], "%s %s" % (op, fmt(val))))
        for addr, op, val, f in smooth:
            sites.append((start, addr, "smooth", "+0x%x" % f[1], "%s %s" % (op, fmt(val))))
    return funcs, sites


def region(addr):
    return "0x%02x0000" % (addr >> 16)


def write_report(funcs, sites):
    hit = [f for f in funcs if f["total"] > 0]
    open_ = [f for f in hit if not f["uses_dt"] and not f["calls_fixed"] and not f["fixed_range"]]
    with_dt = [f for f in hit if f["uses_dt"]]
    fixed = [f for f in hit if f["calls_fixed"] or f["fixed_range"]]

    out = []
    w = out.append
    w("# bio4.exe per-tick scan\n")
    w("Functions: %d  |  with per-tick sites: %d  |  already read deltaTime: %d  |  covered by existing fixes: %d  |  **open candidates: %d**\n"
      % (len(funcs), len(hit), len(with_dt), len(fixed), len(open_)))
    kinds = collections.Counter(s[2] for s in sites)
    w("Sites by kind: " + ", ".join("%s %d" % (k, v) for k, v in sorted(kinds.items())) + "\n")

    w("\n## Open candidates by code region (64 KB blocks)\n")
    reg = collections.Counter()
    regsites = collections.Counter()
    for f in open_:
        reg[region(f["start"])] += 1
        regsites[region(f["start"])] += f["total"]
    w("| region | functions | sites |\n|---|---|---|")
    for r, c in sorted(reg.items()):
        w("| %s | %d | %d |" % (r, c, regsites[r]))

    w("\n## Fields used as tick counters (all functions)\n")
    cf = collections.Counter()
    for f in funcs:
        for addr, kind, fld in f["counters"]:
            cf[(kind, fld[1])] += 1
    w("| field | kind | sites |\n|---|---|---|")
    for (kind, off), c in cf.most_common(40):
        w("| +0x%x | %s | %d |" % (off, kind, c))

    w("\n## Constants added to or multiplied into object fields\n")
    cc = collections.Counter()
    for f in open_:
        for addr, op, val, fld in f["accum"]:
            cc[("step", op, fmt(val))] += 1
        for addr, op, val, fld in f["smooth"]:
            cc[("smooth", op, fmt(val))] += 1
    w("| kind | op | constant | sites in open functions |\n|---|---|---|---|")
    for (kind, op, val), c in cc.most_common(40):
        w("| %s | %s | %s | %d |" % (kind, op, val, c))

    w("\n## Fields that are accumulated (field += constant) in open functions\n")
    af = collections.Counter()
    for f in open_:
        for addr, op, val, fld in f["accum"]:
            af[fld[1]] += 1
    w("| field | sites |\n|---|---|")
    for off, c in af.most_common(25):
        w("| +0x%x | %d |" % (off, c))

    w("\n## Top open functions (most per-tick sites, no deltaTime use)\n")
    w("| function | sites | counters | steps | smoothing | size |\n|---|---|---|---|---|---|")
    for f in sorted(open_, key=lambda x: -x["total"])[:60]:
        w("| 0x%x | %d | %d | %d | %d | %d |" % (f["start"], f["total"], len(f["counters"]), len(f["accum"]), len(f["smooth"]), f["size"]))

    w("\n## Already handled\n")
    w("- Functions calling the scaled turn helpers (0x40F3C6, 0x408878): %d" % sum(1 for f in fixed if f["calls_fixed"]))
    w("- Functions in the door code range: %d" % sum(1 for f in fixed if f["fixed_range"]))
    w("- Functions that already read deltaTime (listed as sites but probably fine): %d" % len(with_dt))
    w("\nCaveats: this is a static pattern match. It cannot tell whether a counter is a real game-time timer or a loop index,")
    w("and misses per-tick behaviour spread across several functions or done through helper calls. Use it to rank and to find")
    w("shared helpers, then confirm each candidate with a trace in the game.\n")

    with open(os.path.join(HERE, "report.md"), "w") as f:
        f.write("\n".join(out))
    with open(os.path.join(HERE, "sites.csv"), "w", newline="") as f:
        cw = csv.writer(f)
        cw.writerow(["function", "address", "kind", "field", "detail", "uses_deltaTime", "covered"])
        info = {f["start"]: f for f in funcs}
        for start, addr, kind, field, detail in sites:
            fi = info[start]
            cw.writerow(["0x%x" % start, "0x%x" % addr, kind, field, detail, int(fi["uses_dt"]),
                         int(bool(fi["calls_fixed"] or fi["fixed_range"]))])
    print("functions %d, with sites %d, open %d" % (len(funcs), len(hit), len(open_)))


def write_targets_all(functions, pe):
    """census_targets_all.txt: every function whose first instructions can be relocated, class "all". For a census of what runs
    during one short activity (copy it to census_targets.txt next to the game)."""
    lines = []
    for start, ins in functions:
        size = 0
        k = 0
        while k < len(ins) and size < 5:
            nxt = ins[k + 1][0] if k + 1 < len(ins) else None
            if nxt is None:
                break
            size = nxt - ins[0][0]
            k += 1
        if size < 5 or size > 15:
            continue
        if any(op.startswith(("ret", "j", "call", "loop")) for _, op, _ in ins[:k]):
            continue
        lo, hi = ins[0][0], ins[0][0] + size
        inside = False
        for addr, op, args in ins:
            if op.startswith("j") or op.startswith("loop"):
                a = args.split()[0] if args else ""
                if a.startswith("0x"):
                    t = int(a, 16)
                    if lo < t < hi:
                        inside = True
        if inside:
            continue
        o = pe.off(lo)
        lines.append("%x %d %s all 0" % (lo, size, pe.d[o:o + size].hex()))
    with open(os.path.join(HERE, "census_targets_all.txt"), "w") as fh:
        fh.write("\n".join(lines) + "\n")
    print("census targets (all functions): %d" % len(lines))


def write_targets(functions, funcs, pe):
    """census_targets.txt: functions the in-game census should count calls of (open candidates and, as controls, the
    ones that already read deltaTime). Each line: address, bytes to relocate (whole instructions, >= 5 bytes), class."""
    ins_of = {start: ins for start, ins in functions}
    lines = []
    skipped = collections.Counter()
    for f in funcs:
        if f["total"] == 0:
            continue
        if f["calls_fixed"] or f["fixed_range"]:
            continue
        cls = "dt" if f["uses_dt"] else "open"
        ins = ins_of[f["start"]]
        size = 0
        k = 0
        while k < len(ins) and size < 5:
            nxt = ins[k + 1][0] if k + 1 < len(ins) else None
            if nxt is None:
                break
            size = nxt - ins[0][0]
            k += 1
        if size < 5:
            skipped["too short"] += 1
            continue
        stolen = ins[:k]
        bad = False
        for addr, op, args in stolen:
            if op.startswith("ret") or op.startswith("jmp") or op.startswith("j") or op.startswith("call") or op.startswith("loop"):
                bad = True
        if bad:
            skipped["branch in prologue"] += 1
            continue
        lo, hi = ins[0][0], ins[0][0] + size
        inside = False
        for addr, op, args in ins:
            if op.startswith("j") or op.startswith("loop"):
                a = args.split()[0] if args else ""
                if a.startswith("0x"):
                    t = int(a, 16)
                    if lo < t < hi:
                        inside = True
        if inside:
            skipped["jump into prologue"] += 1
            continue
        o = pe.off(lo)
        b = pe.d[o:o + size]
        lines.append("%x %d %s %s %d" % (lo, size, b.hex(), cls, f["total"]))
    with open(os.path.join(HERE, "census_targets.txt"), "w") as fh:
        fh.write("\n".join(lines) + "\n")
    print("census targets: %d (%s)" % (len(lines), ", ".join("%s %d" % kv for kv in skipped.items())))


def main():
    pe = Pe(EXE)
    functions = load_listing()
    print("parsed %d functions" % len(functions), file=sys.stderr)
    funcs, sites = analyse(functions, pe)
    write_report(funcs, sites)
    write_targets(functions, funcs, pe)
    write_targets_all(functions, pe)


if __name__ == "__main__":
    main()
