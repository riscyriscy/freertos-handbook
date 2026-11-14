#!/usr/bin/env python3
"""Worst case stack depth of functions, from the files that GCC writes with -fstack-usage and
-fcallgraph-info=su (the preset m4-stack of examples/freertos).

usage: stack_depth.py [-x IGNORED] ... BUILD_DIR FUNCTION [FUNCTION ...]

Each function is followed down the call graph. The result is the frame of the function plus the
deepest chain of calls below it. Calls through a pointer, functions that the compiler did not
analyse and recursion are listed, because the figure is a lower bound for them.
"""

import re
import sys
from pathlib import Path

NODE = re.compile(r'node: \{ title: "([^"]+)" label: "([^"]*)"')
EDGE = re.compile(r'edge: \{ sourcename: "([^"]+)" targetname: "([^"]+)"')
BYTES = re.compile(r"(\d+) bytes \((static|dynamic|bounded)")


def load(build):
    size = {}
    calls = {}
    names = {}
    for ci in Path(build).rglob("*.ci"):
        for line in ci.read_text().splitlines():
            m = NODE.match(line)
            if m:
                title, label = m.groups()
                b = BYTES.search(label)
                if b:
                    size[title] = (int(b.group(1)), b.group(2))
                names[title] = label.split("\\n")[0]
                continue
            m = EDGE.match(line)
            if m:
                calls.setdefault(m.group(1), set()).add(m.group(2))
    return size, calls, names


def short(title):
    return title.rsplit(":", 1)[-1]


def worst(title, size, calls, memo, stack, notes, ignored):
    if title in memo:
        return memo[title]
    if title in stack:
        notes.add("recursion through " + short(title))
        return 0, []
    own, kind = size.get(title, (0, None))
    if kind is None:
        notes.add("not analysed: " + short(title))
    elif kind != "static":
        notes.add(kind + " frame: " + short(title))
    best = (0, [])
    stack.add(title)
    for callee in sorted(calls.get(title, ())):
        if callee.startswith("__indirect"):
            notes.add("call through a pointer in " + short(title))
            continue
        # a static function is named file:name, a global one only name
        key = callee
        if key not in size and key not in calls:
            matches = [t for t in size if t.endswith(":" + callee)]
            if len(matches) == 1:
                key = matches[0]
        if short(key) in ignored:
            continue
        depth, chain = worst(key, size, calls, memo, stack, notes, ignored)
        if depth > best[0]:
            best = (depth, chain)
    stack.discard(title)
    memo[title] = (own + best[0], [(short(title), own)] + best[1])
    return memo[title]


def main(argv):
    args = argv[1:]
    ignored = set()
    while len(args) >= 2 and args[0] == "-x":
        ignored.add(args[1])
        args = args[2:]
    if len(args) < 2:
        print(__doc__)
        return 2
    size, calls, _ = load(args[0])
    for fn in args[1:]:
        titles = [t for t in size if short(t) == fn]
        if len(titles) != 1:
            print("%s: found %d definitions" % (fn, len(titles)))
            continue
        notes = set()
        total, chain = worst(titles[0], size, calls, {}, set(), notes, ignored)
        print("%s: %d bytes" % (fn, total))
        for name, own in chain:
            print("  %4d  %s" % (own, name))
        for n in sorted(notes):
            print("  note: " + n)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
