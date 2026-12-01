#!/usr/bin/env python3
"""The other player of plans/offers.txt: ann signs up, opens a table of the game, invites the player and waits
for them to sit down. Then she makes an offer that the player answers in its dialog: in Backgammon she doubles
at the start of her turn (the player's own first turn, if it comes first, is played for them on a connection of
their own), in Checkers she offers a draw. She stays a while for the answer.
usage: offers.py PORT GAME PLAYER PASSWORD   (GAME: backgammon or checkers)"""
import socket
import sys
import time

PORT, GAME, WHO, PW = int(sys.argv[1]), sys.argv[2], sys.argv[3], sys.argv[4]
FINALS = ("OK", "ERROR", "ASK", "MORE")


class Conn:
    def __init__(self):
        self.s = socket.create_connection(("127.0.0.1", PORT))
        self.f = self.s.makefile("rb")
        self.s.sendall(b"PARLORNET/1\r\n")
        self.line()

    def line(self):
        raw = self.f.readline()
        if not raw:
            raise ConnectionError("the parlor closed the connection")
        return raw.decode().rstrip("\r\n").split("\t")

    def req(self, *fields):
        """Sends a request, its fields joined with TAB, and returns the reply as a list of lines, each a list
        of fields, the final line last."""
        self.s.sendall("\t".join(str(f) for f in fields).encode() + b"\r\n")
        out = []
        while True:
            l = self.line()
            out.append(l)
            if l[0] in FINALS:
                return out

    def sign(self, name, pw, register=False):
        r = self.req("REGISTER", name) if register else self.req("SIGNIN", name, "password=" + pw)
        while r[-1][0] == "ASK":
            f = r[-1]
            r = self.req("ANSWER", f[1], "y" if "yn" in f[3:] else pw)
        return " ".join(r[-1])

    def view(self, tid):
        """The newest board of a table: its lines by their first field, and its legal moves."""
        v = {}
        m = []
        r = self.req("EVENTS", tid, 0, "kinds=BOARD", "flags=M")
        for i, l in enumerate(r):
            if l[0] == "EVENT" and len(l) == 5 and l[3] == "BOARD":
                v, m = {}, []
                for b in r[i + 1:i + 1 + int(l[4])]:
                    if b[0] == "M":
                        m.append(" ".join(b[1:]))
                    elif len(b) > 1:
                        v[b[0]] = " ".join(b[1:])
        return v, m


def text(r):
    return [" ".join(l) for l in r]


ann = Conn()
print("ann", ann.sign("ann", PW, register=True), flush=True)
tid = ann.req("NEW", GAME, "american" if GAME == "checkers" else "standard")[-1][1]
ann.req("JOIN", tid)
while ann.req("INVITE", tid, WHO)[-1][0] != "OK":
    time.sleep(1)
print("invited", WHO, "to", tid, flush=True)
while True:
    t = [l for l in ann.req("LIST", "table=%s" % tid) if l[0] == "TABLE"]
    if t and WHO in t[0][6].split(","):
        break
    time.sleep(1)
seat = t[0][6].split(",").index("ann")
print("seated, ann at seat", seat, flush=True)
time.sleep(2)
if GAME == "checkers":
    print(text(ann.req("MOVE", tid, "draw")), flush=True)
else:
    them = None
    for _ in range(120):
        v, m = ann.view(tid)
        turn = v.get("W", "-")
        if turn == str(seat) and v.get("Q") == "roll":
            print(text(ann.req("MOVE", tid, "double")), flush=True)
            break
        if turn == str(1 - seat) and v.get("Q") in ("roll", "move"):
            # the player's own first turn, played for them
            if them is None:
                them = Conn()
                them.sign(WHO, PW)
            if v.get("Q") == "roll":
                them.req("MOVE", tid, "roll")
            while True:
                _, m = them.view(tid)
                steps = [x for x in m if "-" in x]
                if not steps or them.req("MOVE", tid, steps[0])[-1][0] != "OK":
                    break
            print(text(them.req("END", tid)), flush=True)
        time.sleep(1)
time.sleep(600)
