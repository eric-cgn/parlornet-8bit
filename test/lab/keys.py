#!/usr/bin/env python3
"""The other side of plans/stay_signed_in.txt: it watches who is online, and once the player has a sign-in
key, has left and has come back with it, it signs in as the player with the password and forgets every one of
their keys (KEY DELETE all). That ends the player's session, and the program's next sign-in with its key gets
ERROR NOKEY.
usage: keys.py PORT PLAYER PASSWORD"""
import socket
import sys
import time

PORT, WHO, PW = int(sys.argv[1]), sys.argv[2], sys.argv[3]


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

    def sign(self, name, pw, register=False):
        r = self.req("REGISTER", name) if register else self.req("SIGNIN", name, "password=" + pw)
        while r[-1][0] == "ASK":
            f = r[-1]
            r = self.req("ANSWER", f[1], "y" if "yn" in f[3:] else pw)
        return " ".join(r[-1])


def online(c):
    return any(WHO in " ".join(l[1:]) for l in c.req("COMMAND", "/who") if l[0] == "INFO")


watch = Conn()
print("watcher", watch.sign("kip", "Swordfish 1997", register=True), flush=True)
seen = []
while seen[-3:] != [True, False, True]:
    on = online(watch)
    if not seen or seen[-1] != on:
        seen.append(on)
        print("online" if on else "offline", flush=True)
    time.sleep(1)
time.sleep(10)
me = Conn()
print("as the player", me.sign(WHO, PW), flush=True)
print([" ".join(l) for l in me.req("KEY", "LIST")], flush=True)
print([" ".join(l) for l in me.req("KEY", "DELETE", "all")], flush=True)
time.sleep(600)
