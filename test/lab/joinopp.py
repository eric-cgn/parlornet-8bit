"""The other player of plans/join.txt: signs up bob on the lab parlor (localhost:16501), names
GameMaster on a Macintosh Plus (IDENTIFY), waits for pat's open Reversi table and sits down; later a second
connection of bob's names another program and chats, so the table hears that bob now plays with it."""
import socket
import sys
import time

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 16501     # the lab parlor (parlor.sh)
FINALS = ("OK", "ERROR", "ASK", "MORE")


class Conn:
    def __init__(self):
        self.s = socket.create_connection(("127.0.0.1", PORT))
        self.f = self.s.makefile("rb")
        self.s.sendall(b"PARLORNET/1\r\n")
        print(" ".join(self.line()))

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

    def sign(self, name):
        """Signs in as name, or signs up when the parlor has no such player."""
        pw = "Swordfish 1997"
        r = self.req("SIGNIN", name, "password=" + pw)
        if r[-1][:2] == ["ERROR", "NOPLAYER"]:
            r = self.req("REGISTER", name)
        while r[-1][0] == "ASK":
            f = r[-1]
            r = self.req("ANSWER", f[1], "y" if "yn" in f[3:] else pw)
        print(name, " ".join(r[-1]))


a = Conn()
a.req("IDENTIFY", "PROGRAM", "GameMaster 1.0.0 + ParlorNet 0.5")
a.req("IDENTIFY", "MACHINE", "Macintosh Plus")
a.sign("bob")
tid = None
for _ in range(600):
    for l in a.req("LIST", "open"):
        if l[0] == "TABLE" and l[6].startswith("pat,"):
            tid = l[1]
    if tid:
        break
    time.sleep(0.5)
print("table", tid, [" ".join(l) for l in a.req("JOIN", tid)])
time.sleep(float(sys.argv[2]) if len(sys.argv) > 2 else 25)
b = Conn()
b.req("IDENTIFY", "PROGRAM", "RSCARDS 5.02")
b.req("IDENTIFY", "MACHINE", "IBM PC")
b.sign("bob")
print([" ".join(l) for l in b.req("CHAT", tid, "Hello from the PC.")])
time.sleep(60)
