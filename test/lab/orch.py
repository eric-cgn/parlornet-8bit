#!/usr/bin/env python3
"""The lab's orchestrator: when the MAME runner asks (xchg/need: "GAME NAME PASSWORD"), it signs in to the
lab parlor as that player on a connection of its own, reads the board of the player's running table with its
legal moves, and writes the runner's next steps (xchg/steps.txt): clicks on the targets that make one
legal move, as the programs have them (the C64 and the Apple IIe and IIgs programs all have the same grids). A
click names a grid by its id and, for a board, the cell in it, row by row ("click 1 19" is the 20th square of a
board that is the grid 1); a button is a grid of one cell and needs only its id. A game's name with + after
it (ckplay+) plays on until the game is over, where the name alone stops after a few moves. Runs until killed.
usage: orch.py XCHG_DIR [port]"""
import os
import socket
import subprocess
import sys
import time

X = sys.argv[1]
PORT = int(sys.argv[2]) if len(sys.argv) > 2 else 16501
STATE = {}
MINSTEPS = 4
FINALS = ("OK", "ERROR", "ASK", "MORE")


class Conn:
    def __init__(self):
        self.s = socket.create_connection(("127.0.0.1", PORT))
        self.f = self.s.makefile("rb")
        self.s.sendall(b"PARLORNET/1\r\n")
        self.f.readline()

    def req(self, *fields):
        """Sends a request, its fields joined with TAB, and returns the reply as a list of lines, each a list
        of fields, the final line last."""
        self.s.sendall("\t".join(str(f) for f in fields).encode() + b"\r\n")
        out = []
        while True:
            raw = self.f.readline()
            if not raw:
                raise ConnectionError("the parlor closed the connection")
            ln = raw.decode().rstrip("\r\n").split("\t")
            out.append(ln)
            if ln[0] in FINALS:
                if fields[0] == "EVENTS":
                    # the number of the table's newest event, to tell a table that has moved on
                    STATE["vseq"] = ln[1] if len(ln) > 1 else ""
                return out

    def sign_in(self, name, pw):
        """Signs in as name, or signs up when the parlor has no such player."""
        r = self.req("SIGNIN", name, "password=" + pw)
        if r[-1][:2] == ["ERROR", "NOPLAYER"]:
            r = self.req("REGISTER", name)
        while r[-1][0] == "ASK":
            f = r[-1]
            r = self.req("ANSWER", f[1], "y" if "yn" in f[3:] else pw)
        return r[-1]

    def close(self):
        self.f.close()
        self.s.close()


CONNS = {}       # the connections kept signed in, by player's name


def signed_in(name, pw):
    """A connection signed in as name. It is kept for the next look at the table. The parlor lets one address
    check 30 passwords a minute, and a play that goes on looks at the table every few tenths of a second."""
    c = CONNS.get(name)
    if c is None:
        c = Conn()
        r = c.sign_in(name, pw)
        if r[0] != "OK":
            c.close()
            raise RuntimeError("sign-in of %s: %s" % (name, " ".join(r)))
        CONNS[name] = c
    return c


def close_all():
    for c in CONNS.values():
        c.close()
    CONNS.clear()


def board_of(r):
    """The body of the newest BOARD in the reply to an EVENTS request, as lines of fields. It is empty when the
    reply has no BOARD (the table has not started)."""
    body = []
    i = 0
    while i < len(r):
        ln = r[i]
        i += 1
        if ln[0] == "EVENT" and len(ln) == 5 and ln[3] == "BOARD":
            body = r[i:i + int(ln[4])]
    return body


LAST = {}        # the table each player last had, by game type, for when the parlor no longer lists it


def table_id(c, name, typ):
    """The number of the player's newest table of a game type. The parlor leaves a finished table out of its
    list, so that table is the one last seen, and its board (which says the game is over) is still there."""
    t = [l for l in c.req("LIST", "mine") if l[0] == "TABLE" and l[2].startswith(typ) and name in l[6].split(",")]
    if t:
        LAST[name, typ] = t[-1][1]
    if (name, typ) not in LAST:
        raise LookupError("%s has no %s table" % (name, typ))
    return LAST[name, typ]


def one(v, tag):
    """The fields after the tag of the first line of a board that starts with it, or an empty list."""
    return ([l[1:] for l in v if l[0] == tag] or [[]])[0]


def bgcell(p, seat, left):
    """The grid and cell of a Backgammon point on the screen. The points are four grids of six cells, the two
    halves on either side of the bar in the bottom row (the ids 0 and 1) and the top row (2 and 3), and the cells
    run from left to right. The player's home is at the bottom (the view of seat 1 is turned), and on the right
    unless the board is mirrored (left)."""
    d = 25 - p if seat == 1 else p
    top = d >= 13
    c = d - 13 if top else 12 - d
    g = c if c < 6 else c + 1
    if left:
        g = 13 - g
    h = g > 6
    return "%d %d" % (top * 2 + h, g - ((8 if left else 7) if h else (1 if left else 0)))


def bg_click(c, name, p, seat):
    """A click on the point p (25 the bar, 26 the tray), for the board's own mirroring."""
    if p in (25, 26):
        return "click %d" % p
    left = False
    for ln in c.req("PREFS", "GET", "bghome"):
        if len(ln) > 2 and ln[1] == "bghome":
            left = ln[2][:1] == "l"
    return "click " + bgcell(p, seat, left)


def moves(v):
    """The legal moves of a board (its M lines), each as its tokens joined by a space."""
    return [" ".join(l[1:]) for l in v if l[0] == "M"]


def view(name, pw, typ):
    for again in (True, False):
        c = signed_in(name, pw)
        try:
            t = table_id(c, name, typ)
            return t, board_of(c.req("EVENTS", t, 0, "kinds=BOARD", "flags=M"))
        except (OSError, ConnectionError):
            # the kept connection went stale (the parlor restarted, or it timed out): sign in again
            close_all()
            if not again:
                raise


def ckclick(sq, seat):
    """A click on the dark square sq of Checkers: the grid is its row on the screen (0 at the top) and the cell
    is the place in the row, left to right. Seat 1 sees the board as it is numbered, the others turned round."""
    s = sq if seat == 1 else 33 - sq
    return "click %d %d" % ((s - 1) // 4, (s - 1) % 4)


def size_of(v):
    """The size of a board (its BRD line), 8 when it has none."""
    return int((one(v, "BRD") or ["8"])[0])


def steps_for(game, name, pw):
    if game in ("many", "lots"):
        # many NAME PW: NAME's lobby of lab/manytables.py (4 tables of their own, 2 invitations and 18 tables
        # waiting for a player), made before the plan signs in as NAME (plans/gs_lobby_names.txt). lots NAME
        # PW: the same with 7 helpers, 30 tables waiting for a player (plans/lobby_full.txt)
        here = os.path.dirname(os.path.abspath(__file__))
        subprocess.run([sys.executable, os.path.join(here, "manytables.py"), name, str(PORT)]
                       + (["7"] if game == "lots" else []), check=True, stdout=subprocess.DEVNULL)
        return ["wait 60"]
    if game == "tbl":
        # tbl NAME PW: NAME opens a Reversi table and sits down at it, so that the tables waiting for a player
        # in another player's lobby change (plans/lobby_wait.txt)
        c = signed_in(name, pw)
        r = c.req("NEW", "reversi/1", "standard")
        if r[-1][0] == "OK":
            c.req("JOIN", r[-1][1])
        return ["wait 60"]
    if game == "rv" and STATE.get("nmax"):
        # rv+: our moves (the first legal square) until the game is over
        t, v = view(name, pw, "reversi")
        again = "need rv+ %s %s" % (name, pw)
        turn = (one(v, "W") or ["-"])[0]
        m = moves(v)
        STATE["n"] = STATE.get("n", 0) + 1
        if turn in ("-", "-1") or STATE["n"] > STATE["nmax"]:
            return []
        if turn != "0" or not m:
            return ["wait 200", again]
        sq = m[0]
        return ["click 1 %d" % ((int(sq[1:]) - 1) * size_of(v) + ord(sq[0]) - 97), "wait 300", again]
    if game == "rv":
        t, v = view(name, pw, "reversi")
        m = moves(v)
        if not m:
            return ["wait 300"]
        sq = m[0]
        return ["click 1 %d" % ((int(sq[1:]) - 1) * size_of(v) + ord(sq[0]) - 97), "wait 400"]
    if game == "bg":
        t, v = view(name, pw, "backgammon")
        q = (one(v, "Q") or [""])[0]
        m = moves(v)
        d = [l for l in v if l[0].startswith("D")]
        if q == "roll":
            return ["click 30", "wait 300"]
        if q == "move" and m:
            a, b = m[0].split("-")
            return [bg_click(signed_in(name, pw), name, 25 if a == "bar" else int(a), 0), "wait 60",
                    bg_click(signed_in(name, pw), name, 26 if b == "off" else int(b), 0), "wait 400"]
        if q == "move":
            return ["click 30", "wait 400"]
        return ["wait 300"]
    if game.startswith("bgsnap"):
        # bgsnapX: on our move, the first legal step, then snapshots X01 to X30 three frames apart (a
        # checker gliding); before that, roll or wait for our turn.
        t, v = view(name, pw, "backgammon")
        again = "need %s %s %s" % (game, name, pw)
        q = (one(v, "Q") or [""])[0]
        turn = (one(v, "W") or ["-"])[0]
        m = moves(v)
        if turn != "0":
            return ["wait 300", again]
        if q == "roll":
            return ["click 30", "wait 300", again]
        if q != "move" or not m:
            return ["wait 300", again]
        a, b = m[0].split("-")
        c = signed_in(name, pw)
        out = [bg_click(c, name, 25 if a == "bar" else int(a), 0), "wait 60",
               bg_click(c, name, 26 if b == "off" else int(b), 0)]
        for k in range(1, 31):
            out += ["wait 3", "snap %s%02d" % (game[6:], k)]
        return out + ["wait 300"]
    if game in ("bgplay", "bgdbl", "bgbarme"):
        # Play on, preferring hits, until a checker is on the bar, at least MINSTEPS steps of ours have
        # been played and it is our move with dice showing; then return no steps (the plan goes on).
        # bgbarme: without hitting, until one of ours is on the bar.
        t, v = view(name, pw, "backgammon")
        STATE["n"] = STATE.get("n", 0) + 1
        again = "need %s %s %s" % (game, name, pw)
        q = (one(v, "Q") or [""])[0]
        turn = (one(v, "W") or ["-"])[0]
        pts = [0] * 25
        for l in v:
            if l[0] == "P":
                b = int(l[1])
                for k, c in enumerate(l[2:]):
                    pts[b + k] = int(c)
        bar = [int(x) for x in (one(v, "B")[:2] or ["0", "0"])]
        seat = STATE.setdefault("seat", 0)
        if STATE["n"] > STATE.get("nmax", 200 if game == "bgbarme" else 60) or turn == "-":
            return []
        if turn != str(seat):
            return ["wait 300", again]
        dr = one(v, "DR")
        dl = one(v, "D")
        playon = STATE.get("nmax", 0) >= 10 ** 6         # bgplay+: on to the end of the game
        if game == "bgplay" and not playon and bar[0] + bar[1] > 0 and STATE.get("steps", 0) >= MINSTEPS \
                and q == "move":
            return []
        if game == "bgbarme" and bar[seat] > 0 and q == "move":
            return []
        if game == "bgdbl" and q == "move" and len(dr) == 2 and dr[0] == dr[1] and len(dl) in (2, 3)                 and STATE.get("steps", 0) >= MINSTEPS:
            return []
        m = moves(v)
        if q == "roll":
            return ["click 30", "wait 300", again]
        if q == "move" and m:
            opp = -1 if seat == 0 else 1
            hits = [x for x in m if x.split("-")[1] not in ("off",) and pts[int(x.split("-")[1])] == opp]
            if game == "bgbarme":
                hits = []
            a, b = (hits or m)[0].split("-")
            STATE["steps"] = STATE.get("steps", 0) + 1
            c = signed_in(name, pw)
            return [bg_click(c, name, 25 if a == "bar" else int(a), seat), "wait 60",
                    bg_click(c, name, 26 if b == "off" else int(b), seat), "wait 400", again]
        if q == "move":
            return ["click 30", "wait 400", again]
        return ["wait 300", again]
    if game == "ckplay":
        # One step of a checkers turn as the Apple takes it (piece, then square; mid-jump only the
        # square), Done when the turn is complete; until STEPS of ours, then no steps.
        t, v = view(name, pw, "checkers")
        again = "need ckplay %s %s" % (name, pw)
        q = (one(v, "Q") or [""])[0]
        turn = (one(v, "W") or ["-"])[0]
        seat = STATE.setdefault("seat", 0)
        STATE["n"] = STATE.get("n", 0) + 1
        if turn == "-" or STATE["n"] > STATE.get("nmax", 80):
            return []
        if turn != str(seat):
            return ["wait 240", again]
        m = moves(v)
        if STATE.get("steps", 0) >= STATE.get("want", 6) and q == "move":
            return [ckclick(int(m[0].replace("x", "-").split("-")[0]), seat), "wait 90"] if m else []
        j = [l for l in v if l[0] == "J"]
        if q == "done":
            return ["click 40", "wait 300", again]
        if q == "move" and m:
            caps = [x for x in m if "x" in x] or m
            import re
            a, b = [int(x) for x in re.split("[-x]", caps[0])[:2]]
            STATE["steps"] = STATE.get("steps", 0) + 1
            st = [] if j else [ckclick(a, seat), "wait 60"]
            return st + [ckclick(b, seat), "wait 300", again]
        return ["wait 240", again]
    if game in ("cfplay", "rtplay"):
        typ = "cannonfire" if game == "cfplay" else "rummytile"
        t, v = view(name, pw, typ)
        again = "need %s %s %s" % (game, name, pw)
        turn = (one(v, "W") or ["-"])[0]
        STATE["n"] = STATE.get("n", 0) + 1
        if turn in ("-", "-1") or STATE["n"] > STATE.get("nmax", 60):
            return []
        if turn != "0":
            return ["wait 200", again]
        if STATE.get("steps", 0) >= STATE.get("want", 3):
            return []
        STATE["steps"] = STATE.get("steps", 0) + 1
        if game == "cfplay":
            st = []
            if STATE["steps"] == 1:
                st = ["click 7", "wait 300"]
            return st + ["click 4", "wait 30", "click 4", "wait 30", "click 2", "wait 30", "click 5", "wait 400", again]
        rack = []
        for l in v:
            if l[0] == "H":
                rack += l[1:]
        tiles = [(r[0], int(r[1:]) if r != "J" else 0, i) for i, r in enumerate(rack)]
        best = None
        for n in range(1, 14):
            g = {}
            for c, k, i in tiles:
                if k == n and c not in g:
                    g[c] = i
            if len(g) >= 3:
                s = list(g.values())[:4]
                if not best or n * len(s) > best[0]:
                    best = (n * len(s), s)
        for c in "RBKY":
            nums = {}
            for cc, k, i in tiles:
                if cc == c and k not in nums:
                    nums[k] = i
            for a in range(1, 12):
                run = []
                k = a
                while k in nums:
                    run.append(nums[k])
                    k += 1
                if len(run) >= 3:
                    pts = sum(range(a, a + len(run)))
                    if not best or pts > best[0]:
                        best = (pts, run)
        st = []
        if best:
            for i in best[1]:
                st += ["click %d %d" % (110 + i // 13, i % 13), "wait 30"]
            st += ["click 203", "wait 300"]
            if not STATE.get("snapped"):
                STATE["snapped"] = 1
                st += ["snap rt_staged"]
        # End: with nothing played the parlor asks first (a dialog, "Pass your turn?"), which Y answers
        return st + ["click 200", "wait 200", "type y", "wait 400", again]
    if game in ("dbplay", "ncplay", "ncplace"):
        typ = "dotsandboxes" if game == "dbplay" else "navalcombat"
        t, v = view(name, pw, typ)
        again = "need %s %s %s" % (game, name, pw)
        turn = (one(v, "W") or ["-"])[0]
        STATE["n"] = STATE.get("n", 0) + 1
        if turn in ("-", "-1") or STATE["n"] > STATE.get("nmax", 80):
            return []
        m = moves(v)
        if game == "ncplace":
            # random placing, one ship at a time by hand first (two ships), then Random and Ready
            q = (one(v, "Q") or [""])[0]
            if q != "place":
                return []
            n = [l for l in v if l[0] == "N"]
            k = STATE.get("placed", 0)
            if n and k < 2:
                STATE["placed"] = k + 1
                a, b = m[0 if k == 0 else len(m) // 2].split("-")
                ids = [(int(s[1:]) - 1) * 10 + ord(s[0]) - 97 for s in (a, b)]
                return ["click 1 %d" % ids[0], "wait 60", "click 1 %d" % ids[1], "wait 300"] + \
                    (["snap nc_placing"] if k == 1 else []) + [again]
            if n and k == 2:
                STATE["placed"] = 3
                a = m[len(m) // 3].split("-")[0]
                return ["click 1 %d" % ((int(a[1:]) - 1) * 10 + ord(a[0]) - 97), "wait 120", "snap nc_mark",
                        "click 100", "wait 300", again]
            if n:
                return ["click 100", "wait 300", again]
            if "ready" in m:
                return ["click 103", "wait 300"]
            return []
        if turn != "0":
            return ["wait 200", again]
        if STATE.get("steps", 0) >= STATE.get("want", 8):
            return []
        STATE["steps"] = STATE.get("steps", 0) + 1
        if game == "ncplay":
            sh = m[(STATE["steps"] * 37) % len(m)]
            return ["click 1 %d" % ((int(sh[1:]) - 1) * 10 + ord(sh[0]) - 97), "wait 300", again]
        bw = STATE.setdefault("bw", 5)
        ln = m[(STATE["steps"] * 7) % len(m)]
        a, b = ln.split("-")
        ids = [(int(s[1:]) - 1) * (bw + 1) + ord(s[0]) - 97 for s in (a, b)]
        return ["click 1 %d" % ids[0], "wait 60", "click 1 %d" % ids[1], "wait 300", again]
    if game in ("mcplay", "frplay"):
        # Play until WANT moves of ours: mancala the first legal pit, five in a row a point next to the
        # center's stones (a short row of our own, across); then no steps.
        typ = "mancala" if game == "mcplay" else "fiveinarow"
        t, v = view(name, pw, typ)
        again = "need %s %s %s" % (game, name, pw)
        turn = (one(v, "W") or ["-"])[0]
        STATE["n"] = STATE.get("n", 0) + 1
        if turn in ("-", "-1") or STATE["n"] > STATE.get("nmax", 60):
            return []
        if turn != "0":
            return ["wait 200", again]
        if STATE.get("steps", 0) >= STATE.get("want", 5):
            return []
        STATE["steps"] = STATE.get("steps", 0) + 1
        if game == "mcplay":
            m = moves(v)
            return ["click 1 %d" % (int(m[len(m) // 2]) - 1), "wait 300", again]
        taken = set()
        for l in v:
            if l[0] == "P":
                for p in l[2:]:
                    taken.add((ord(p[0]) - 97, int(p[1:]) - 1))
        k = STATE["steps"] - 1
        for (x, y) in [(5 + k, 7), (5 + k, 6), (5 + k, 8), (4, 4 + k), (10, 4 + k)] + \
                [(a, b) for a in range(15) for b in range(15)]:
            if (x, y) not in taken:
                return ["click 1 %d" % (y * 15 + x), "wait 300", again]
        return []
    if game == "gwhover":
        # point at the square left of a played tile (a blank if there is one), then Right onto it
        t, v = view(name, pw, "gridwords")
        tiles = []
        for l in v:
            if l[0] == "X":
                ws = l[1:]
                tiles += [(int(ws[k]) - 1, int(ws[k + 1]) - 1, ws[k + 2]) for k in range(0, len(ws), 3)]
        tiles = [t for t in tiles if t[0] > 0]
        tiles.sort(key=lambda t: (not t[2].islower(), t[1], t[0]))
        if not tiles:
            return []
        x, y, _ = tiles[0]
        return ["point 1 %d" % (y * 15 + x - 1), "wait 10", "arrows R", "wait 60"]
    if game == "gwlay":
        # Find the best-scoring play of 1-3 rack tiles the way the Apple lays them (a start square, then
        # the letters fill the empty squares along the line) and return the clicks and keys that lay it
        # (without Return).
        import itertools
        c = signed_in(name, pw)
        t = table_id(c, name, "gridwords")
        v = board_of(c.req("EVENTS", t, 0, "kinds=BOARD", "flags=M"))
        rack = one(v, "R")[0]
        board = {}
        for l in v:
            if l[0] == "X":
                ws = l[1:]
                for k in range(0, len(ws), 3):
                    board[(int(ws[k]) - 1, int(ws[k + 1]) - 1)] = ws[k + 2]
        letters = [ch for ch in rack if ch != "_"]
        best = None
        tries = 0
        starts = set()
        for (x, y) in board:
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1), (-2, 0), (0, -2)):
                q = (x + dx, y + dy)
                if 0 <= q[0] < 15 and 0 <= q[1] < 15 and q not in board:
                    starts.add(q)
        if not board:
            starts = {(7, 7)}
        found = 0
        for n, (sx, sy), down in [(n, q, d) for n in (2, 1, 3) for q in sorted(starts) for d in (0, 1)]:
                if found > 25 or tries > 6000:
                    break
                if True:
                    for p in sorted(set(itertools.permutations(letters, n))):
                        # lay the letters
                        x, y, placed, ok = sx, sy, {}, True
                        for ch in p:
                            while (x, y) in board:
                                x, y = (x, y + 1) if down else (x + 1, y)
                            if x > 14 or y > 14:
                                ok = False
                                break
                            placed[(x, y)] = ch
                            x, y = (x, y + 1) if down else (x + 1, y)
                        if not ok:
                            continue
                        x, y = sx, sy
                        while (x - (0 if down else 1), y - (1 if down else 0)) in board:
                            x, y = (x, y - 1) if down else (x - 1, y)
                        bx, by, w = x, y, ""
                        while x < 15 and y < 15 and ((x, y) in board or (x, y) in placed):
                            w += board.get((x, y)) or placed[(x, y)]
                            x, y = (x, y + 1) if down else (x + 1, y)
                        tries += 1
                        r = c.req("CHECK", t, "PLAY", bx + 1, by + 1, "V" if down else "H", w)[-1]
                        if r[0] == "OK":
                            found += 1
                            pts = int(r[1].split()[0])
                            if not best or pts > best[0]:
                                best = (pts, sx, sy, down, "".join(p))
        print("orch: best", best, "after", tries, flush=True)
        if not best:
            return ["wait 30"]
        pts, sx, sy, down, word = best
        st = ["click 1 %d" % (sy * 15 + sx), "wait 30"]
        if down:
            st += ["click 1 %d" % (sy * 15 + sx), "wait 30"]
        for ch in word:
            st += ["type " + ch.lower(), "wait 90"]
        return st + ["wait 60"]
    if game in ("gw", "gwswap", "gwpass"):
        import itertools
        c = signed_in(name, pw)
        t = table_id(c, name, "gridwords")
        v = board_of(c.req("EVENTS", t, 0, "kinds=BOARD", "flags=M"))
        rack = one(v, "R")[0]
        tiles = [l for l in v if l[0] == "X"]
        if game == "gwswap":
            return ["click 234", "wait 60", "click 2 0", "wait 60", "click 2 1", "wait 60", "click 234", "wait 600"]
        if game == "gwpass" and STATE.get("nmax"):
            # gwpass+: pass on each of our turns until the game is over
            again = "need gwpass+ %s %s" % (name, pw)
            turn = (one(v, "W") or ["-"])[0]
            STATE["n"] = STATE.get("n", 0) + 1
            if turn in ("-", "-1") or STATE["n"] > STATE["nmax"]:
                return []
            if turn != "0":
                return ["wait 300", again]
            return ["click 235", "wait 30", "type y", "wait 600", again]
        if game == "gwpass":
            return ["click 235", "wait 30", "type y", "wait 600"]
        letters = [ch for ch in rack if ch != "_"]
        if not tiles:
            for n in (2, 3, 4):
                for p in itertools.permutations(letters, n):
                    w = "".join(p)
                    if c.req("CHECK", t, "PLAY", 8, 8, "H", w)[-1][0] == "OK":
                        return ["click 1 112", "wait 30", "type " + w.lower(), "wait 120", "key ret", "wait 600"]
        return ["click 234", "wait 60", "click 2 0", "wait 30", "click 234", "wait 600"]
    return ["wait 60"]


def main():
    while True:
        p = os.path.join(X, "need")
        if os.path.exists(p):
            text = open(p).read()
            if not text.endswith("\n"):
                time.sleep(0.05)         # (the runner is still writing it)
                continue
            words = text.split()
            os.remove(p)
            plus = words[0].endswith("+")
            if plus:
                # GAME+: the same play, on until the game is over
                words[0] = words[0][:-1]
                STATE["want"] = STATE["nmax"] = 10 ** 6
            try:
                st = steps_for(words[0], words[1], " ".join(words[2:]))
            except Exception as e:
                st = ["wait 60"]
                print("orch:", e, flush=True)
            if plus or STATE.get("nmax"):
                # a snapshot in the middle of the game (mid.png), on the 12th turn's steps of each player's game
                # (GAME+ asks again as GAME+ or as GAME, with nmax set)
                k = "plus " + words[1]
                STATE[k] = STATE.get(k, 0) + 1
                if STATE[k] == 12:
                    st = ["snap mid"] + st
                # the same clicks again and again on a table whose board has not moved on: the move is not taken;
                # show the screen (stuck.png, stuck.txt) on the fifth time and stop on the tenth
                clicks = [s for s in st if s.startswith(("click", "type"))]
                r = "repeat " + words[1]
                key = (clicks, STATE.get("vseq"))   # the same clicks on a table that has not moved on
                n = STATE[r][1] + 1 if clicks and STATE.get(r, (None,))[0] == key else 1
                STATE[r] = (key, n)
                if clicks and n == 5:
                    st = ["snap stuck", "dumptext stuck"] + st
                if clicks and n >= 10:
                    st = []
            if not any(x.startswith("need") for x in st):
                close_all()              # the play does not go on, so nobody looks at the table again soon
            print("orch:", words[0], st, flush=True)
            with open(os.path.join(X, "steps.tmp"), "w") as f:
                f.write("\n".join(st) + "\n")
            os.rename(os.path.join(X, "steps.tmp"), os.path.join(X, "steps.txt"))
        time.sleep(0.2)


if __name__ == "__main__":
    main()
