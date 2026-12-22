#!/usr/bin/env python3
"""Reads the text that trace_dump() writes and prints what the system did.

Usage: trace_decode.py [--from US] [--to US] [FILE]      (standard input when there is no FILE)

The input has lines "N <id> <name>" for the names of tasks and "E <time> <kind> <id>" for the
records. The time is in cycles of the 25 MHz clock, 40 ns each. The output has the time that each
task ran, a timeline of the runs, and the time from each send on a queue to the moment that the
receiving task ran."""

import argparse
import sys

CYCLES_PER_US = 25
IN, OUT, SEND, SEND_ISR, RECEIVE, DELAY, ISR_ENTER, ISR_EXIT, MARK = range(1, 10)


def read(stream):
    names, records = {}, []
    for line in stream:
        part = line.split()
        if not part:
            continue
        if part[0] == "N" and len(part) >= 3:
            names[int(part[1], 16)] = part[2]
        elif part[0] == "E" and len(part) == 4:
            records.append((int(part[1], 16), int(part[2], 16), int(part[3], 16)))
    return names, records


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    ap.add_argument("file", nargs="?")
    ap.add_argument(
        "--from",
        dest="start",
        type=float,
        default=0.0,
        help="first microsecond of the timeline",
    )
    ap.add_argument(
        "--to",
        dest="stop",
        type=float,
        default=40000.0,
        help="last microsecond of the timeline",
    )
    args = ap.parse_args()
    names, records = read(open(args.file) if args.file else sys.stdin)
    if not records:
        print("no records")
        return 1

    def name(i):
        return names.get(i, "%08x" % i)

    t0 = records[0][0]

    def us(t):
        return ((t - t0) & 0xFFFFFFFF) / CYCLES_PER_US  # the 32 bit timer wraps after 171 s

    window = us(records[-1][0])

    runs = []  # (start, length, what)
    cpu, switches = {}, {}
    current, since = None, None
    isr_since = None
    receiver = {}  # queue -> task that received from it
    running = None
    for _, kind, ident in records:  # first pass: who receives from which queue
        if kind == IN:
            running = ident
        elif kind == OUT:
            running = None
        elif kind == RECEIVE and running is not None:
            receiver[ident] = running
    pending = []  # (time, queue) of sends that wait for the receiver
    latency = {}  # queue -> list of microseconds
    for t, kind, ident in records:
        if kind == IN:
            current, since = ident, t
            switches[ident] = switches.get(ident, 0) + 1
            for p in list(pending):
                if receiver.get(p[1]) == ident:
                    latency.setdefault(p[1], []).append(us(t) - us(p[0]))
                    pending.remove(p)
        elif kind == OUT and current is not None and since is not None:
            runs.append((us(since), us(t) - us(since), name(ident)))
            cpu[ident] = cpu.get(ident, 0.0) + us(t) - us(since)
            current = since = None
        elif kind in (SEND, SEND_ISR):
            pending.append((t, ident))
        elif kind == ISR_ENTER:
            isr_since = t
        elif kind == ISR_EXIT and isr_since is not None:
            runs.append((us(isr_since), us(t) - us(isr_since), "interrupt"))
            isr_since = None

    print("window %.1f ms, %d records, %d tasks" % (window / 1000.0, len(records), len(names)))
    print()
    print("%-10s %9s %6s %9s" % ("task", "cpu us", "share", "switches"))
    for ident, used in sorted(cpu.items(), key=lambda kv: -kv[1]):
        print(
            "%-10s %9.0f %5.1f%% %9d"
            % (name(ident), used, 100.0 * used / window, switches.get(ident, 0))
        )
    print()
    print("timeline from %.0f us to %.0f us" % (args.start, args.stop))
    print("%10s %9s  %s" % ("start us", "length us", "who"))
    for start, length, who in sorted(runs):
        if args.start <= start <= args.stop:
            print("%10.0f %9.0f  %s" % (start, length, who))
    print()
    print("time from a send to the run of the receiving task")
    for queue, values in sorted(latency.items()):
        print(
            "queue %08x, receiver %-7s %2d sends, min %.0f us, mean %.0f us, max %.0f us"
            % (
                queue,
                name(receiver[queue]),
                len(values),
                min(values),
                sum(values) / len(values),
                max(values),
            )
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
