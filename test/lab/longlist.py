#!/usr/bin/env python3
"""Gives a player of the lab parlor a table list (LIST) longer than the program's reply buffer, so that it
comes in pages: it signs up NAME (password Swordfish 1997), then six helpers (NAMEh0 to NAMEh5) who each
open two tables of every game, sit there and invite NAME. NAME's own tables, which LIST gives in full, are
every table where NAME sits, was invited or made. They run past 3.3K, as they can for a player of a busy
parlor. plans/table_entry_long.txt then signs in as NAME.
usage: longlist.py NAME [port]"""
import socket
import sys

NAME = sys.argv[1]
PORT = int(sys.argv[2]) if len(sys.argv) > 2 else 16501
PW = "Swordfish 1997"
GAMES = ["backgammon standard", "cannonfire classic", "checkers american", "dotsandboxes standard",
         "fiveinarow standard", "gridwords standard", "mancala kalah", "navalcombat classic", "reversi standard",
         "rummytile standard"]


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
            out.append(raw.decode().rstrip("\r\n").split("\t"))
            if out[-1][0] in FINALS:
                return out


def signup(name):
    c = Conn()
    r = c.req("REGISTER", name)
    while r[-1][0] == "ASK":
        r = c.req("ANSWER", r[-1][1], PW)
    if r[-1][0] != "OK":
        sys.exit("%s: %s" % (name, " ".join(r[-1])))
    return c


signup(NAME)
for h in range(6):
    c = signup("%sh%d" % (NAME[:9], h))
    for g in GAMES:
        for _ in range(2):
            r = c.req("NEW", *g.split())
            if r[-1][0] == "OK":
                c.req("JOIN", r[-1][1])
                c.req("INVITE", r[-1][1], NAME)
c = Conn()
c.req("SIGNIN", NAME, "password=" + PW)
r = c.req("LIST")
parts = 1
while r[-1][0] == "MORE":              # the list comes in parts of rows, each asked for with MORE
    r = r[:-1] + c.req("MORE")
    parts += 1
print("%s: LIST of %d lines in %d parts, %d bytes as the Apple program keeps them"
      % (NAME, len(r), parts, sum(len("\t".join(l)) + 1 for l in r)))
