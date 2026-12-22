#!/usr/bin/env python3
"""Fail if a binary holds instructions the oldest supported CPU cannot run.

Disassembles the binary twice, once as the floor CPU decodes it and once with
every feature on, and reports what only the second could decode. Hint-space
instructions (PAC, BTI) run as NOPs on older cores and are not counted. Why,
and why iOS only: docs/TESTING.md on the recipe branch, "CPU floor".

Usage:
    tools/mobile-test/check-cpu-floor.py <binary> [--mcpu apple-a8]

Uses `xcrun llvm-objdump` when xcrun exists, else $LLVM_OBJDUMP or
llvm-objdump on PATH.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

SYMBOL = re.compile(r"^[0-9a-f]+ <(.*)>:$")
# llvm-objdump renders the hint space as `hint #N` (or `nop`) for a CPU
# without the extension that gives it a name.
HINT = re.compile(r"^\s*[0-9a-f]+:\s+(hint\s|nop\b)")


def objdump_cmd():
    if shutil.which("xcrun"):
        return ["xcrun", "llvm-objdump"]
    return [os.environ.get("LLVM_OBJDUMP", "llvm-objdump")]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("binary")
    ap.add_argument("--mcpu", default="apple-a8")
    args = ap.parse_args()

    base = objdump_cmd() + ["-d", "--no-show-raw-insn", args.binary]
    with tempfile.TemporaryFile() as err_floor, tempfile.TemporaryFile() as err_all:
        floor = subprocess.Popen(
            base + [f"--mcpu={args.mcpu}"],
            stdout=subprocess.PIPE, stderr=err_floor, text=True,
        )
        full = subprocess.Popen(
            base + ["--mattr=+all"],
            stdout=subprocess.PIPE, stderr=err_all, text=True,
        )

        symbol = "?"
        hits = {}
        lines = 0
        for a, b in zip(floor.stdout, full.stdout):
            lines += 1
            m = SYMBOL.match(b)
            if m:
                symbol = m.group(1)
            elif a != b and not HINT.match(a):
                hits.setdefault(symbol, []).append(b.strip())
        leftover = floor.stdout.read() or full.stdout.read()

        rc = floor.wait() | full.wait()
        warnings = b""
        for f in (err_floor, err_all):
            f.seek(0)
            warnings += f.read()

    # An unknown --mcpu or --mattr is only a warning, and the fallback decodes
    # everything, which would make this check pass on any binary.
    if rc or leftover or lines == 0 or b"not a recognized" in warnings:
        sys.stderr.write(warnings.decode(errors="replace"))
        sys.exit(f"error: could not disassemble {args.binary} for comparison")

    if not hits:
        print(f"OK: {lines} lines, nothing {args.mcpu} cannot run")
        return

    total = sum(len(v) for v in hits.values())
    print(f"FAIL: {total} instructions {args.mcpu} cannot run, "
          f"in {len(hits)} functions:")
    for sym, insns in sorted(hits.items()):
        print(f"  {sym} ({len(insns)})")
        for i in insns[:4]:
            print(f"      {i}")
    sys.exit(1)


if __name__ == "__main__":
    main()
