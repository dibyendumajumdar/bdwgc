#!/usr/bin/env python3
"""Join backslash-continued preprocessor directives onto one line.

unifdef cannot evaluate multi-line ("dodgy") directives, and bdwgc wraps
long #if conditions. Joining continuations is a semantic no-op for the
preprocessor. Only lines whose first non-space char is '#' are joined.
"""
import re
import sys

def join_file(path):
    with open(path, newline="") as f:
        lines = f.readlines()
    out = []
    i = 0
    changed = False
    while i < len(lines):
        line = lines[i]
        if re.match(r"\s*#", line):
            while line.rstrip("\r\n").endswith("\\") and i + 1 < len(lines):
                cont = lines[i + 1]
                line = line.rstrip("\r\n")[:-1].rstrip() + " " + cont.lstrip()
                i += 1
                changed = True
        out.append(line)
        i += 1
    if changed:
        with open(path, "w", newline="") as f:
            f.writelines(out)
    return changed

if __name__ == "__main__":
    for p in sys.argv[1:]:
        if join_file(p):
            print("joined:", p)
