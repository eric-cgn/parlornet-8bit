#!/usr/bin/env python3
"""Reads the log of the serial line that the lab's bridge writes (test/work/srv/bridge.log, or modem.log in the
C64 lab's output folder) and says what each request cost: the time since the first request, the request, the bytes
the program sent and the bytes the parlor answered with. The totals by request follow.

  linebytes.py LOG [-v] [--last]

-v lists every request. --last reads only the last connection of the log, since the bridge adds to its log
from one plan to the next."""
import ast
import collections
import sys

args = [a for a in sys.argv[1:] if not a.startswith("-")]
verbose = "-v" in sys.argv
last = "--last" in sys.argv
reqs = []          # [seconds, request, bytes sent, bytes answered]
out = b""
cur = None
t0 = None
with open(args[0]) as f:
    for ln in f:
        try:
            ts, d, rest = ln.split(" ", 2)
            data = ast.literal_eval(rest.strip())
            ts = float(ts)
        except (ValueError, SyntaxError):
            continue
        if d == "connect" and last:
            reqs, out, cur, t0 = [], b"", None, None
        elif d == "A2>":
            out += data
            while b"\n" in out:
                line, out = out.split(b"\n", 1)
                line = line.rstrip(b"\r")
                if not line:
                    continue
                if t0 is None:
                    t0 = ts
                cur = [ts - t0, line.decode(errors="replace").replace("\t", " "), len(line) + 2, 0]
                reqs.append(cur)
        elif d == "A2<" and cur is not None:
            cur[3] += len(data)
total = collections.OrderedDict()
for secs, line, sent, got in reqs:
    if verbose:
        print("%7.1f  %-72s sent %3d  answered %5d" % (secs, line[:72], sent, got))
    t = total.setdefault(line.split(" ")[0], [0, 0, 0])
    t[0] += 1
    t[1] += sent
    t[2] += got
for name, (n, sent, got) in sorted(total.items()):
    print("%-12s %3d requests  sent %5d  answered %6d" % (name, n, sent, got))
