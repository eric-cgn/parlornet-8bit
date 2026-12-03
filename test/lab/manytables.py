#!/usr/bin/env python3
"""Gives a player of the lab parlor a lobby longer than one screen, of every game: it signs up NAME
(password Swordfish 1997), who opens four tables (Backgammon, Cannon Fire, Checkers, Dots and Boxes), then
four helpers (NAMEh0 to NAMEh3) who open four tables each that wait for a player, through the games and
their rules, and the first two each invite NAME to a fifth. NAME's lobby then lists 4 tables of their own,
2 invitations and 18 tables waiting for a player. plans/lobby_names.txt then signs in as NAME. With a third
argument, HELPERS, that many helpers open tables: 7 of them make 30 tables waiting for a player, more than the
lobby keeps (plans/lobby_full.txt).
usage: manytables.py NAME [port [helpers]]"""
import socket
import sys

NAME = sys.argv[1]
PORT = int(sys.argv[2]) if len(sys.argv) > 2 else 16501
HELPERS = int(sys.argv[3]) if len(sys.argv) > 3 else 4
PW = "Swordfish 1997"
GAMES = ["backgammon standard", "cannonfire classic", "checkers american", "dotsandboxes standard",
         "fiveinarow standard", "gridwords standard", "mancala kalah", "navalcombat classic", "reversi standard",
         "rummytile standard", "dotsandboxes majority", "navalcombat salvo", "fiveinarow freestyle",
         "gridwords standard", "mancala oware"]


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


def new(c, game):
    r = c.req("NEW", *game.split())
    if r[-1][0] != "OK":
        sys.exit("NEW %s: %s" % (game, " ".join(r[-1])))
    t = r[-1][1]
    c.req("JOIN", t)
    return t


me = signup(NAME)
for g in GAMES[:4]:
    new(me, g)
k = 4
for h in range(HELPERS):
    c = signup("%sh%d" % (NAME[:9], h))
    for _ in range(4):
        new(c, GAMES[k % len(GAMES)])
        k += 1
    if h < 2:
        c.req("INVITE", new(c, GAMES[k % len(GAMES)]), NAME)
        k += 1
r = me.req("LIST")
print("%s: LIST of %d lines" % (NAME, len(r)))
