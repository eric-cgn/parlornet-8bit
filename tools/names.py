#!/usr/bin/env python3
"""Writes the tables of message type names from src/core/names.txt: python3 tools/names.py LIST OUTDIR

OUTDIR/names.h has a constant for every name (RQ_ for a request, RP_ for a reply or an event kind) and,
where NAMES_TABLE is defined (net.c), the two packed tables that the constants index. OUTDIR/names.inc has the
same constants for the assembler."""
import sys

SECTIONS = ["requests that change nothing", "requests that change something", "requests for the session",
            "replies and event kinds"]


def read(path):
    groups = {}
    cur = None
    for line in open(path):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("["):
            cur = line[1:-1]
            if cur not in SECTIONS:
                sys.exit("names.py: unknown section " + line)
            groups[cur] = []
        elif cur is None:
            sys.exit("names.py: a name before the first section: " + line)
        else:
            groups[cur].append(line)
    return groups


def main():
    groups = read(sys.argv[1])
    out = sys.argv[2]
    requests = []
    for s in SECTIONS[:3]:
        requests += groups.get(s, [])
    replies = groups.get(SECTIONS[3], [])
    h = ["/* Made by tools/names.py from src/core/names.txt. */", "#ifndef NAMES_H", "#define NAMES_H"]
    inc = ["; Made by tools/names.py from src/core/names.txt."]
    tabs = []
    for prefix, names in (("RQ_", requests), ("RP_", replies)):
        off = 0
        seen = set()
        for n in names:
            if n in seen:
                sys.exit("names.py: %s twice" % n)
            seen.add(n)
            h.append("#define %s%s %d" % (prefix, n, off))
            inc.append("%s%s = %d" % (prefix, n, off))
            off += len(n) + 1
        if off > 255:
            sys.exit("names.py: the table of %s is %d bytes, over the 255 that a constant reaches" % (prefix, off))
        tabs.append(off)
    # the groups of requests: the offset where each begins
    off = 0
    starts = []
    for s in SECTIONS[:3]:
        starts.append(off)
        off += sum(len(n) + 1 for n in groups.get(s, []))
    h.append("#define RQ_UNSURE %d       /* the first request that changes something */" % starts[1])
    h.append("#define RQ_SESSION %d      /* the first request of the session */" % starts[2])
    inc.append("RQ_UNSURE = %d" % starts[1])
    inc.append("RQ_SESSION = %d" % starts[2])
    h.append("extern const char rq_names[], rp_names[];")
    h.append("#ifdef NAMES_TABLE")
    h.append("const char rq_names[] =")
    h.extend('    "%s\\0"' % n for n in requests)
    h.append(";")
    h.append("const char rp_names[] =")
    h.extend('    "%s\\0"' % n for n in replies)
    h.append(";")
    h.append("#endif")
    h.append("#endif")
    open(out + "/names.h", "w").write("\n".join(h) + "\n")
    open(out + "/names.inc", "w").write("\n".join(inc) + "\n")
    print("names: %d request names in %d bytes, %d reply names in %d bytes" % (len(requests), tabs[0], len(replies), tabs[1]))


main()
