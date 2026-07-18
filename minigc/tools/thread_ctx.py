#!/usr/bin/env python3
"""minigc Phase C stage 2: thread `struct mgc_arena *mctx` explicitly.

Adds mctx as the first parameter of every internal collector function
(definitions, prototypes, and all call sites), so state access via the
gc_arena.h macros binds to the parameter instead of the global GC_ctx.
Public GC_API entry points keep their signatures; a compile-fix pass
afterwards binds `mctx = GC_ctx` locally where needed.

Functions whose address is taken (callbacks, stop functions, mark
procedures) are excluded: they keep their signatures and bind mctx
locally.
"""
import os
import re
import sys

SRC = ["src/" + f for f in sorted(os.listdir("src")) if f.endswith(".c")]
PRIV = ["include/private/" + f for f in sorted(os.listdir("include/private"))
        if f.endswith(".h")]
ALL = SRC + PRIV

KEYWORDS = {"return", "sizeof", "case", "goto", "else", "do", "if",
            "while", "switch", "for", "defined"}

def read(p):
    return open(p).read()

def strip_comments_strings(s):
    out = []
    i, n = 0, len(s)
    while i < n:
        c = s[i]
        if s.startswith("/*", i):
            j = s.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r"\S", " ", s[i:j]))
            i = j
        elif s.startswith("//", i):
            j = s.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif c in "\"'":
            q = c
            j = i + 1
            while j < n and s[j] != q:
                j += 2 if s[j] == "\\" else 1
            j = min(j + 1, n)
            out.append(q + " " * (j - i - 2) + (q if j - i >= 2 else ""))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)

cand = {}
for p in ALL:
    s = read(p)
    cs = strip_comments_strings(s)
    lines = cs.split("\n")
    for i, ln in enumerate(lines):
        m = re.match(r"([A-Za-z_]\w*)\(", ln)
        if not m:
            continue
        name = m.group(1)
        prev = lines[i - 1].strip() if i else ""
        if not prev or prev.endswith((";", "}", ":")) or prev.startswith("#"):
            continue
        blob = " ".join(lines[max(0, i - 3):i])
        if "GC_CALLBACK" in blob:
            continue
        if re.search(r"\bGC_API\b", blob):
            cand.setdefault(name, "public")
            continue
        if re.search(r"\b(GC_INNER|GC_INLINE|STATIC|static|GC_API_PRIV)\b", blob) \
           or re.match(r"^(void|int|word|size_t|ptr_t|char|unsigned|signed|long|hdr|mse|struct|GC_bool|float|double)\b", prev + " "):
            cand.setdefault(name, "internal")

cand.pop("main", None)
EXCLUDE_EXPLICIT = {
    "GC_arena_set_defaults", "GC_arena_note_region",
    "mgc_arena_create", "mgc_arena_destroy", "mgc_arena_alloc",
    "mgc_arena_alloc_atomic", "mgc_arena_collect", "mgc_arena_heap_size",
    "mgc_arena_free_bytes",
}

alltext = {p: strip_comments_strings(read(p)) for p in ALL}
excluded = set()
for name, kind in list(cand.items()):
    if kind != "internal":
        continue
    if name in EXCLUDE_EXPLICIT:
        excluded.add(name)
        continue
    pat = re.compile(r"\b%s\b(?!\s*\()" % re.escape(name))
    for p, cs in alltext.items():
        if pat.search(cs):
            excluded.add(name)
            break

targets = sorted(n for n, k in cand.items() if k == "internal"
                 and n not in excluded)
publics = sorted(n for n, k in cand.items() if k == "public")

if "--list" in sys.argv:
    print("TARGETS: %d" % len(targets))
    print("EXCLUDED: %d" % len(excluded))
    for n in sorted(excluded):
        print("   x", n)
    print("PUBLIC kept: %d" % len(publics))
    sys.exit(0)

DECL_INSERT = "struct mgc_arena *mctx"
CALL_INSERT = "mctx"
tpat = re.compile(r"\b(%s)\(" % "|".join(re.escape(t) for t in targets))

def classify(cs, pos):
    j = pos - 1
    while j >= 0 and cs[j] in " \t\n":
        j -= 1
    if j < 0:
        return "decl"
    c = cs[j]
    if c == "*":
        return "decl"
    if re.match(r"[A-Za-z0-9_]", c):
        k = j
        while k >= 0 and re.match(r"[A-Za-z0-9_]", cs[k]):
            k -= 1
        word = cs[k + 1:j + 1]
        return "call" if word in KEYWORDS else "decl"
    return "call"

changed = 0
for p in ALL:
    s = read(p)
    cs = strip_comments_strings(s)
    assert len(cs) == len(s), p
    out = []
    last = 0
    for m in tpat.finditer(cs):
        start, oparen = m.start(), m.end() - 1
        kind = classify(cs, start)
        out.append(s[last:oparen + 1])
        rest = cs[oparen + 1:oparen + 40]
        mv = re.match(r"\s*void\s*\)", rest)
        me = re.match(r"\s*\)", rest)
        if kind == "decl" and mv:
            out.append(DECL_INSERT)
            last = oparen + 1 + mv.end() - 1
        elif kind == "call" and me:
            out.append(CALL_INSERT)
            last = oparen + 1
        else:
            out.append((DECL_INSERT if kind == "decl" else CALL_INSERT) + ", ")
            last = oparen + 1
    out.append(s[last:])
    ns = "".join(out)
    if ns != s:
        open(p, "w").write(ns)
        changed += 1

print("rewrote %d files; %d targets, %d excluded, %d public"
      % (changed, len(targets), len(excluded), len(publics)))
