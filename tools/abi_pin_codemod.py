#!/usr/bin/env python3
"""Rewrite the tree's x64 layout pins into the RT_PIN macros of src/engine/abi.h.

Why: every retail layout is pinned with `static_assert(sizeof / offsetof / alignof ...)` against the
x64 (LP64) numbers. On a 32-bit target (ILP32: ARMv7, the PS Vita) those numbers are false and
irrelevant at run time (dispatch is native C++, the serializer writes field by field), so they must
not stop the build. They stay exact on every 64-bit target: on LP64 the macros below expand to the
very same static_assert, so the x64 / arm64 builds check exactly what they checked before.

    static_assert(sizeof(X) == N, msg)       ->  RT_PIN_SIZE(sizeof(X), N, msg)
        LP64: sizeof(X) == N.  ILP32: sizeof(X) <= N (a class only shrinks at ILP32, so the
        retail-sized MemAlloc(N) that placement-news it stays large enough: still checked).
    any other assert naming offsetof / alignof / sizeof of a pinned class
                                             ->  RT_PIN_LAYOUT(expr, msg)
        LP64: the same static_assert.  ILP32: nothing.

Asserts that are NOT layout pins stay plain static_assert and must hold everywhere:
  - an operand that is a template parameter (`sizeof(T) == 8`: the erased 8-byte element cores
    in Collection.h -- on ILP32 they must fail until those cores take a width);
  - data-model facts on fundamental types (abi.h, `sizeof(int) == 4`, ...);
  - anything without sizeof / offsetof / alignof.

Usage:  tools/abi_pin_codemod.py --dry-run          counts and samples per bucket
        tools/abi_pin_codemod.py --apply            rewrite src/ in place
        tools/abi_pin_codemod.py --list KEPT        every assert left as static_assert
The script is the reviewable unit; its output diff is mechanical. Run it from the repository root.
"""
import argparse
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SRC = os.path.join(ROOT, "src")
TREES = [SRC, os.path.join(ROOT, "tests")]
SKIP_FILES = {os.path.join(SRC, "engine", "abi.h")}

# Types whose size is a data-model fact, not a retail layout: checked on every target.
FUNDAMENTAL = re.compile(
    r"^(?:unsigned |signed )?(?:char|short|int|long|long long|float|double|bool|wchar_t|void\*|"
    r"u?int(?:8|16|32|64)_t|u?intptr_t|size_t|ptrdiff_t|char16_t|char32_t)$")
# A template parameter. Only the tree's template asserts name one, and they all use `T`; class
# names such as Element, Node, A8 or C are concrete pinned types (checked by --list KEPT review).
TEMPLATE_PARAM = re.compile(r"^T$")
INT_LITERAL = re.compile(r"^\(?\s*(?:0[xX][0-9a-fA-F]+|\d+)[uUlL]*\s*\)?$")


def match_paren(text, open_idx):
    """Index of the ')' matching text[open_idx] == '(' (skipping string and char literals)."""
    depth = 0
    i = open_idx
    n = len(text)
    while i < n:
        c = text[i]
        if c == '"' or c == "'":
            q = c
            i += 1
            while i < n and text[i] != q:
                if text[i] == "\\":
                    i += 1
                i += 1
        elif c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return -1


def split_top_comma(args):
    """(expr, rest) split at the first comma outside (), <> is not tracked on purpose."""
    depth = 0
    i = 0
    n = len(args)
    while i < n:
        c = args[i]
        if c == '"' or c == "'":
            q = c
            i += 1
            while i < n and args[i] != q:
                if args[i] == "\\":
                    i += 1
                i += 1
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        elif c == "," and depth == 0:
            return args[:i], args[i + 1:]
        i += 1
    return args, None


def operands(expr, keyword):
    """The argument text of every `keyword(...)` in expr."""
    out = []
    for m in re.finditer(r"\b" + keyword + r"\s*\(", expr):
        o = m.end() - 1
        c = match_paren(expr, o)
        if c < 0:
            return None
        out.append(expr[o + 1:c].strip())
    return out


def classify(expr):
    """'SIZE', 'LAYOUT' or 'KEPT' (with the reason) for one static_assert expression."""
    e = " ".join(expr.split())
    sizes = operands(e, "sizeof") or []
    offs = operands(e, "offsetof") or []
    aligns = operands(e, "alignof") or []
    if not (sizes or offs or aligns):
        return "KEPT", "no sizeof/offsetof/alignof"
    named = sizes + aligns + [o.split(",")[0].strip() for o in offs]
    for t in named:
        base = t.replace("const ", "").strip()
        if TEMPLATE_PARAM.match(base):
            return "KEPT", "template parameter " + base
    if all(FUNDAMENTAL.match(t.replace("const ", "").strip()) for t in sizes + aligns) and not offs:
        return "KEPT", "fundamental type"
    # `sizeof(X) == k * sizeof(float)`: a format fact (a constant buffer, a FILETIME, an Itanium
    # member pointer) stated in the target's own units, true on every target.
    if not offs and not aligns and len(sizes) >= 2 and any(FUNDAMENTAL.match(t.strip()) for t in sizes[1:]):
        return "KEPT", "stated in fundamental units"
    m = re.match(r"^sizeof\s*\(", e)
    if m and len(sizes) == 1 and not offs and not aligns:
        close = match_paren(e, m.end() - 1)
        rest = e[close + 1:].strip()
        rm = re.match(r"^==\s*(.+)$", rest)
        if rm and INT_LITERAL.match(rm.group(1).strip()):
            return "SIZE", rm.group(1).strip()
    return "LAYOUT", ""


def rewrite_file(path, apply, buckets, samples):
    with open(path, encoding="utf-8") as f:
        text = f.read()
    out = []
    pos = 0
    changed = False
    for m in re.finditer(r"\bstatic_assert\s*\(", text):
        start = m.start()
        if start < pos:
            continue
        line_start = text.rfind("\n", 0, start) + 1
        prefix = text[line_start:start]
        if "//" in prefix or prefix.lstrip().startswith("*") or prefix.lstrip().startswith("#"):
            continue
        o = m.end() - 1
        c = match_paren(text, o)
        if c < 0:
            continue
        args = text[o + 1:c]
        expr, msg = split_top_comma(args)
        kind, info = classify(expr)
        buckets[kind] = buckets.get(kind, 0) + 1
        rel = os.path.relpath(path, ROOT)
        samples.setdefault(kind, []).append(f"{rel}: static_assert({' '.join(args.split())[:140]})  [{info}]")
        if kind == "KEPT" or not apply:
            continue
        if kind == "SIZE":
            sm = re.match(r"^(\s*)(sizeof\s*\()", expr)
            sclose = match_paren(expr, sm.end(2) - 1)
            size_expr = expr[sm.start(2):sclose + 1]
            lead = sm.group(1)
            new = "RT_PIN_SIZE(" + lead + size_expr + ", " + info + ", " + (msg.strip() if msg is not None else '""') + ")"
        else:
            new = "RT_PIN_LAYOUT(" + args + ("" if msg is not None else ', ""') + ")"
        out.append(text[pos:start])
        out.append(new)
        pos = c + 1
        changed = True
    if changed:
        out.append(text[pos:])
        with open(path, "w", encoding="utf-8") as f:
            f.write("".join(out))
    return changed


def source_files():
    """Every C++ source and header under src/ and tests/, in a stable order."""
    for tree in TREES:
        for dirpath, dirnames, names in os.walk(tree):
            dirnames.sort()
            for name in sorted(names):
                if not name.endswith((".h", ".hpp", ".cpp", ".inl")):
                    continue
                path = os.path.join(dirpath, name)
                if path not in SKIP_FILES:
                    yield path


def main():
    ap = argparse.ArgumentParser()
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--dry-run", action="store_true")
    g.add_argument("--apply", action="store_true")
    g.add_argument("--list", metavar="BUCKET")
    args = ap.parse_args()
    buckets = {}
    samples = {}
    files = 0
    for path in source_files():
        if rewrite_file(path, args.apply, buckets, samples):
            files += 1
    if args.list:
        for s in samples.get(args.list, []):
            print(s)
        return 0
    for k in sorted(buckets):
        print(f"{k:7s} {buckets[k]}")
    if args.apply:
        print(f"files rewritten: {files}")
    else:
        for k in ("KEPT",):
            print(f"-- first {k} samples --")
            for s in samples.get(k, [])[:40]:
                print("  " + s)
    return 0


if __name__ == "__main__":
    sys.exit(main())
