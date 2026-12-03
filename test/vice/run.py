#!/usr/bin/env python3
"""The step runner for the C64 program in VICE: reads a plan, one step per line, and carries it out through
VICE's binary monitor (127.0.0.1:6502), as test/mame/run.lua does in MAME. Runs in the VICE container
(run.sh starts it).

  wait N             N frames (60 a second)
  waittext TEXT [N]  until the text screen shows TEXT (at most N frames, default 1800)
  waittitle [N]      until the title screen is up (at most N frames)
  title [N]          the title screen (the bitmap, at start-up), which waits for a key: Return each second
                     while it is up, until the text screen is back; at most N frames (default 1800)
  type TEXT          type it (\\r for Return)
  basic TEXT         type it into BASIC's keyboard buffer (\\r for Return), as before the program runs
  key NAMES          keys by name: left right up down ret esc del tab space, a count before one repeats it
                     ("3down")
  oa C               the Commodore key and C (as Open-Apple and C on the Apple IIe)
  arrows UDLR...     the cursor keys, one after another
  where              log the id of the grid the pointer is on and its cell, as run.lua does
  click ID [CELL]    point at the cell CELL (row by row, 0 for the first or for a button) of the grid with this
                     id (as the cursor keys would) and press Return
  point ID [CELL]    make that cell the current one, without a key
  joy BITS [N]       the joystick in port 2 held (bits: 1 up, 2 down, 4 left, 8 right, 16 fire) for N frames
                     (default 10), then let go
  joy1 BITS [N]      the same for a joystick in port 1 (run.sh then gives port 1 VICE's simulated device)
  mto X Y            the 1351 mouse's pointer at X (0 to 319) and Y (0 to 199): what the program's interrupt would
                     have made of the counts, written to its mouse_x, mouse_y, has_mouse and mouse_moved, since
                     VICE's 1351 in port 1 gave a position that wandered with no host pointer moving (the SID's
                     pots read about 30 counts different every 20 frames)
  mpoint ID [CELL]   the same on the middle of that cell of the grid with this id (as `point` does)
  mclick [R]         the mouse's left button down for a moment and up again (R: the right one), as lines of
                     the port: fire is the 1351's left button and up its right one (port 1's simulated device)
  press CHORD...     real key presses on VICE's window: each chord is X key names joined by + (Shift_L+a,
                     Shift_R+slash, Caps_Lock), pressed in order, held about 150 ms and let go in reverse
  xtype TEXT         TEXT typed with real key presses, as on a US keyboard: Shift_L for capitals and the
                     shifted symbols (? is Shift_L+slash), \\r for Return
  bitmap [N]         until the bitmap is up (the lobby after a sign-in, say), at most N frames
  log TEXT           a line in the log
  memfind TEXT       log where TEXT is in the program's memory ($0800-$BFFF), as typed into a field (a
                     password, which the screen shows as stars), or that it is not there
  snap NAME          save the screen as /out/NAME.png (with the border)
  settle [N]         until the program waits for a key with everything drawn: for half a second it has gone
                     on calling kbd_get and the screen has not changed; at most N frames (default 1200).
                     Before a snap, so that a screen still being drawn is not taken.
  dumptext NAME      write the text screen to /out/NAME.txt
  hold NAME V N      keep the byte at the program's variable NAME at V for the next N frames
  set NAME V         write the byte at the program's variable NAME once
  peek NAME[:N]...   log the bytes at the program's labels
  track NAME N [S [F]]  for N frames, read sprite 2's place from the VIC each frame and write it to
                     /out/NAME.csv (the frame, the clock's time, whether it is on, and its X and Y as the
                     VIC has them) while it is on or as it goes off; with S (not 0), also a screenshot
                     every S frames while it is on (NAME_001.png on); with F, stop sooner, when the sprite
                     has gone off F times
  need GAME NAME PW  ask the lab's orchestrator (orch.py) for the next steps
  exit

The type, key, oa, arrows, click and title steps put keys in the program's own key queue (kq_key, kq_mod,
kq_head in sys.s), as its keyboard scan puts them, so they do not go through the scan. press and xtype do:
they press keys on VICE's window with xdotool, VICE's keymap sets its keyboard matrix, and the program's
scan reads it. `joy` goes through the emulated joystick port. The program's addresses come from the
linker's label file (/xchg/labels.txt).

usage: run.py PLAN OUTDIR XCHG
"""
import os
import socket
import subprocess
import struct
import sys
import time
import zlib

PLAN, OUT, XCHG = sys.argv[1], sys.argv[2], sys.argv[3]
FRAME = 1 / 60.0


class Mon:
    def __init__(self):
        for _ in range(120):
            try:
                self.s = socket.create_connection(("127.0.0.1", 6502), 5)
                break
            except OSError:
                time.sleep(0.5)
        else:
            raise SystemExit("no binary monitor")
        self.rid = 0

    def recv(self, n):
        b = b""
        while len(b) < n:
            c = self.s.recv(n - len(b))
            if not c:
                raise EOFError
            b += c
        return b

    def cmd(self, ctype, body=b""):
        self.rid += 1
        self.s.sendall(struct.pack("<BBIIB", 2, 2, len(body), self.rid, ctype) + body)
        while True:
            hdr = self.recv(12)
            _, _, blen, rtype, err, r = struct.unpack("<BBIBBI", hdr)
            data = self.recv(blen)
            if r == self.rid:
                if err:
                    raise RuntimeError("monitor error %d for %02x" % (err, ctype))
                return data

    def get(self, addr, n, bank=0):
        d = self.cmd(0x01, struct.pack("<BHHBH", 0, addr, addr + n - 1, 0, bank))
        return d[2:]

    def bank(self, name):
        d = self.cmd(0x82)
        n = struct.unpack("<H", d[:2])[0]
        i = 2
        for _ in range(n):
            size = d[i]
            bid, nl = struct.unpack("<HB", d[i + 1:i + 4])
            if d[i + 4:i + 4 + nl].decode() == name:
                return bid
            i += 1 + size
        raise KeyError(name)

    def bitmap(self):
        """1 while the VIC shows the bitmap (the title screen, the lobby, a table)."""
        if not hasattr(self, "io"):
            self.io = self.bank("io")
        return bool(self.get(0xD011, 1, self.io)[0] & 0x20)

    def put(self, addr, data):
        self.cmd(0x02, struct.pack("<BHHBH", 0, addr, addr + len(data) - 1, 0, 0) + bytes(data))

    def resume(self):
        self.cmd(0xAA)

    def joy(self, port, value):
        self.cmd(0xA2, struct.pack("<HH", port, value))

    def hits(self, addr):
        """How many times the program has run the instruction at addr: a checkpoint there that counts and
        does not stop, set the first time."""
        if not hasattr(self, "cps"):
            self.cps = {}
        if addr not in self.cps:
            d = self.cmd(0x12, struct.pack("<HHBBBB", addr, addr, 0, 1, 4, 0))
            self.cps[addr] = struct.unpack("<I", d[:4])[0]
        d = self.cmd(0x11, struct.pack("<I", self.cps[addr]))
        return struct.unpack("<I", d[13:17])[0]

    def screen(self):
        """The screen as VICE draws it, to compare."""
        return self.cmd(0x84, bytes([1, 0]))

    def snap(self, path):
        d = self.cmd(0x84, bytes([1, 0]))
        info = struct.unpack("<I", d[:4])[0]
        dw, dh, ox, oy, iw, ih, depth = struct.unpack("<HHHHHHB", d[4:4 + 13])
        buf = d[4 + info + 4:]
        p = self.cmd(0x91, bytes([1]))
        n = struct.unpack("<H", p[:2])[0]
        pal = [tuple(p[2 + k * 4 + 1:2 + k * 4 + 4]) for k in range(n)]
        # the inner screen with 32 pixels of border around it, 384 by 264
        x0, y0 = max(ox - 32, 0), max(oy - 32, 0)
        w, h = min(iw + 64, dw - x0), min(ih + 64, dh - y0)
        rows = []
        for y in range(y0, y0 + h):
            line = bytes(buf[y * dw + x0:y * dw + x0 + w]).ljust(w, b"\0")
            rows.append(b"\0" + b"".join(bytes(pal[c % len(pal)]) for c in line))
        png(path, w, h, b"".join(rows))


def png(path, w, h, raw):
    def chunk(t, b):
        c = struct.pack(">I", len(b)) + t + b
        return c + struct.pack(">I", zlib.crc32(t + b) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


ADDR = {}
for line in open(os.path.join(XCHG, "labels.txt")):      # ld65's -Ln: "al 007DF5 ._ser_iface"
    parts = line.split()
    if len(parts) == 3:
        name = parts[2].lstrip(".")
        ADDR.setdefault(name[1:] if name.startswith("_") else name, int(parts[1], 16))

# STACKWATCH=1 (run.sh): the plan's use of the C stack. When the program runs, the stack area below the stack
# pointer is filled with $A5, and each time the runner waits it reads how far up the pattern has been written
# over, and logs each new high-water mark ("stack N bytes") and, at the end, "stack max N of SIZE".
STACK = None
if os.path.exists(os.path.join(XCHG, "stackwatch")):
    STACK = {"start": ADDR["_CSTACK_START__"], "size": ADDR["_CSTACK_SIZE__"], "sp": ADDR["sp"],
             "painted": False, "best": 0, "overall": 0}

steps = [l.rstrip("\n") for l in open(PLAN) if l.strip() and not l.startswith("#")]
log = open(os.path.join(OUT, "run.log"), "w", buffering=1)
mon = Mon()
t0 = time.time()
holds = []


def frame():
    return int((time.time() - t0) / FRAME)


def note(s):
    log.write("%d %s\n" % (frame(), s))


def tick():
    """Between steps: the holds kept, the emulation running."""
    now = frame()
    for h in list(holds):
        if now >= h[2]:
            holds.remove(h)
        else:
            mon.put(h[0], [h[1]])
    mon.resume()


def stack_watch():
    st = STACK
    top = st["start"] + st["size"]
    if not st["painted"]:
        d = mon.get(st["sp"], 2)
        sp = d[0] | (d[1] << 8)
        if st["start"] + 8 < sp <= top:
            mon.put(st["start"], bytes([0xA5]) * (sp - st["start"]))
            st["painted"] = True
            note("stack painted %04X-%04X, sp %04X" % (st["start"], sp - 1, sp))
        mon.resume()
        return
    d = mon.get(st["start"], st["size"])
    n = 0
    while n < len(d) and d[n] == 0xA5:
        n += 1
    mon.resume()
    if st["size"] - n > st["best"]:
        st["best"] = st["size"] - n
        note("stack %d bytes, lowest %04X" % (st["best"], st["start"] + n))


def wait(n):
    end = time.time() + n * FRAME
    while time.time() < end:
        if STACK:
            stack_watch()
        if holds:
            tick()
        time.sleep(min(0.1, max(0, end - time.time())))


def screen_text():
    d = mon.get(0xC800, 1000)
    mon.resume()
    rows = []
    for r in range(25):
        s = "".join(chr(b & 0x7F) if 32 <= (b & 0x7F) < 127 else ("@" if (b & 0x7F) == 127 else " ")
                    for b in d[r * 40:r * 40 + 40])
        rows.append(s)
    return "\n".join(rows)


def push_key(code, mod=0):
    """A key into the program's queue, as the keyboard scan queues it (waiting while the queue is full)."""
    end = time.time() + 120
    while True:
        head, tail = mon.get(ADDR["kq_head"], 2)
        if (head + 1) & 7 != tail:
            break
        mon.resume()
        if time.time() > end:
            note("the key queue stays full")
            return
        time.sleep(0.05)
    mon.put(ADDR["kq_key"] + head, [code])
    mon.put(ADDR["kq_mod"] + head, [mod])
    mon.put(ADDR["kq_head"], [(head + 1) & 7])
    mon.resume()
    wait(3)


def xdo(*args):
    return subprocess.run(["xdotool"] + list(args), capture_output=True, text=True).stdout.strip()


xwin = []


def mouse_set(x, y):
    """The 1351's counts as the interrupt would leave them for a pointer at x and y: the program sees a mouse
    that has moved."""
    mon.put(ADDR["mouse_x"], [x & 255, x >> 8, y])
    mon.put(ADDR["has_mouse"], [1])
    mon.put(ADDR["mouse_moved"], [1])
    mon.resume()
    wait(10)


def mouse_point(arg):
    """The pointer on the middle of a cell of the grid with this id, worked out from the table of grids as
    ui_where and ptr_place do it (half columns times 4, lines)."""
    parts = arg.split()
    ident = int(parts[0])
    cell = int(parts[1]) if len(parts) > 1 else 0
    for _ in range(60):          # (a screen that is being drawn has no grids yet: ten seconds to try)
        n = mon.get(ADDR["t_n"], 1)[0]
        ids = mon.get(ADDR["t_id"], max(n, 1))
        found = [k for k in range(n) if ids[k] == ident]
        if found:
            break
        mon.resume()
        wait(10)
    else:
        mon.resume()
        note("NO TARGET " + arg)
        return
    k = found[0]
    col = lambda back: mon.get(ADDR["t_id"] - back + k, 1)[0]
    cols = (col(32) >> 4) or 1
    c, r = cell % cols, cell // cols
    tx = (col(160) + c * col(96) + (col(96) >> 1)) * 4
    ty = col(128) + r * col(64) + (col(64) >> 1)
    mon.resume()
    mouse_set(tx, ty)


def press(chord):
    """One chord of X key names (Shift_L+a) pressed on VICE's window, held about 150 ms, let go."""
    if not xwin:
        found = xdo("search", "--sync", "--onlyvisible", "--class", "x64").split()
        xwin.append(found[0] if found else "")
        if xwin[0]:
            xdo("windowfocus", "--sync", xwin[0])
            xdo("mousemove", "--window", xwin[0], "20", "20")
        note("VICE's window %s" % (xwin[0] or "NOT FOUND"))
    names = chord.split("+")
    for n in names:
        xdo("keydown", n)
    time.sleep(0.15)
    for n in reversed(names):
        xdo("keyup", n)
    wait(6)


XSHIFT = {"!": "1", "@": "2", "#": "3", "$": "4", "%": "5", "^": "6", "&": "7", "*": "8", "(": "9", ")": "0",
          "_": "minus", "+": "equal", "{": "bracketleft", "}": "bracketright", "|": "backslash",
          ":": "semicolon", '"': "apostrophe", "<": "comma", ">": "period", "?": "slash", "~": "grave"}
XPLAIN = {" ": "space", "\r": "Return", "-": "minus", "=": "equal", "[": "bracketleft", "]": "bracketright",
          "\\": "backslash", ";": "semicolon", "'": "apostrophe", ",": "comma", ".": "period", "/": "slash",
          "`": "grave"}


def chord_for(ch):
    if ch.isupper():
        return "Shift_L+" + ch.lower()
    if ch in XSHIFT:
        return "Shift_L+" + XSHIFT[ch]
    return XPLAIN.get(ch, ch)


KEYS = {"left": 8, "right": 21, "up": 11, "down": 10, "ret": 13, "esc": 27, "del": 127, "tab": 9, "space": 32}


def run():
    i = 0
    while i < len(steps):
        step = steps[i]
        cmd, _, rest = step.partition(" ")
        rest = rest.strip()
        if cmd == "wait":
            wait(int(rest))
        elif cmd == "waittext":
            parts = rest.rsplit(" ", 1)
            text, n = (parts[0], int(parts[1])) if len(parts) == 2 and parts[1].isdigit() else (rest, 1800)
            end = time.time() + n * FRAME
            while True:
                if text in screen_text():
                    note("found " + text)
                    break
                if time.time() > end:
                    note("TIMEOUT waiting for " + text)
                    break
                wait(10)
        elif cmd == "waittitle":
            end = time.time() + (int(rest) if rest else 1800) * FRAME
            while time.time() < end:
                if mon.bitmap():
                    mon.resume()
                    note("title up")
                    wait(30)
                    break
                mon.resume()
                wait(30)
            else:
                note("TIMEOUT waiting for the title")
        elif cmd == "title":
            end = time.time() + (int(rest) if rest else 1800) * FRAME
            seen = False
            while time.time() < end:
                up = mon.bitmap()
                mon.resume()
                if up:
                    if not seen:
                        note("title")
                    seen = True
                    push_key(13)
                    wait(60)
                elif seen:
                    note("title gone")
                    break
                else:
                    wait(10)
            else:
                note("title stays" if seen else "no title")
        elif cmd == "basic":
            mon.cmd(0x72, bytes([len(rest.replace("\\r", "\r"))]) + rest.replace("\\r", "\r").upper().encode())
            mon.resume()
            wait(30)
        elif cmd == "type":
            for ch in rest.replace("\\r", "\r"):
                push_key(13 if ch == "\r" else ord(ch))
        elif cmd == "key":
            for word in rest.split():
                n = "".join(c for c in word if c.isdigit())
                name = word[len(n):]
                for _ in range(int(n or 1)):
                    push_key(KEYS[name])
        elif cmd == "oa":
            c = rest[0]
            push_key(ord(c.lower()) if c.isalpha() else ord(c), 2)
            wait(10)
        elif cmd == "arrows":
            for c in rest:
                push_key({"U": 11, "D": 10, "L": 8, "R": 21}[c])
                wait(8)
        elif cmd in ("click", "point"):
            # the grid with this id and a cell of it (row by row, 0 if none given)
            ident, cell = (int(x) for x in (rest.split() + ["0"])[:2])
            for _ in range(60):      # (a screen that is being drawn has no grids yet: ten seconds to try)
                n = mon.get(ADDR["t_n"], 1)[0]
                ids = mon.get(ADDR["t_id"], max(n, 1))
                found = [k for k in range(n) if ids[k] == ident]
                if found:
                    break
                mon.resume()
                wait(10)
            if found:
                cols = (mon.get(ADDR["t_rc"] + found[0], 1)[0] >> 4) or 1
                mon.put(ADDR["t_cur"], [found[0]])
                mon.put(ADDR["t_c"], [cell % cols])
                mon.put(ADDR["t_r"], [cell // cols])
                mon.resume()
                if cmd == "click":
                    push_key(13)
                    note("click %s" % rest)
                    wait(10)
            else:
                mon.resume()
                note("NO TARGET %s" % rest)
        elif cmd == "where":
            # the grid the pointer is on and, for a grid of more than one cell, its cell
            c, n = mon.get(ADDR["t_cur"], 1)[0], mon.get(ADDR["t_n"], 1)[0]
            what = "none"
            if c < n:
                rc = mon.get(ADDR["t_rc"] + c, 1)[0]
                what = str(mon.get(ADDR["t_id"] + c, 1)[0])
                if rc != 0x11:
                    what += " %d" % (mon.get(ADDR["t_r"], 1)[0] * (rc >> 4) + mon.get(ADDR["t_c"], 1)[0])
            mon.resume()
            note("where " + what)
        elif cmd == "joy":
            parts = rest.split()
            mon.joy(1, 0x1F & ~int(parts[0]))     # (VICE numbers the C64's port 2 as 1; lines low when on)
            mon.resume()
            wait(int(parts[1]) if len(parts) > 1 else 10)
            mon.joy(1, 0x1F)
            mon.resume()
            wait(10)
        elif cmd == "joy1":
            parts = rest.split()
            mon.joy(0, 0x1F & ~int(parts[0]))     # (VICE numbers the C64's port 1 as 0)
            mon.resume()
            wait(int(parts[1]) if len(parts) > 1 else 10)
            mon.joy(0, 0x1F)
            mon.resume()
            wait(10)
        elif cmd == "mto":
            x, y = (int(v) for v in rest.split())
            mouse_set(x, y)
        elif cmd == "mpoint":
            mouse_point(rest)
        elif cmd == "mclick":
            mon.joy(0, 0x1F & ~(1 if rest == "R" else 16))
            mon.resume()
            wait(12)
            mon.joy(0, 0x1F)
            mon.resume()
            wait(12)
        elif cmd == "press":
            for chord in rest.split():
                press(chord)
            note("press " + rest)
        elif cmd == "xtype":
            text = rest.replace("\\r", "\r")
            for ch in text:
                press(chord_for(ch))
            note("xtype " + rest)
        elif cmd == "bitmap":
            end = time.time() + (int(rest) if rest else 1800) * FRAME
            while True:
                up = mon.bitmap()
                mon.resume()
                if up:
                    note("bitmap up")
                    break
                if time.time() > end:
                    note("TIMEOUT waiting for the bitmap")
                    break
                wait(10)
        elif cmd == "log":
            note(rest)
        elif cmd == "memfind":
            mem = mon.get(0x0800, 0xB800)
            mon.resume()
            at = mem.find(rest.encode())
            note("memfind %s: %s" % (rest, "at $%04X" % (0x0800 + at) if at >= 0 else "NOT FOUND"))
        elif cmd == "settle":
            end = time.time() + (int(rest) if rest else 1200) * FRAME
            last, n = None, 0
            while True:
                k, scr = mon.hits(ADDR["kbd_get"]), mon.screen()
                mon.resume()
                n = n + 1 if last and k > last[0] and scr == last[1] else 0
                last = (k, scr)
                if n >= 6:
                    note("settled")
                    break
                if time.time() > end:
                    note("TIMEOUT settling")
                    break
                wait(5)
        elif cmd == "snap":
            mon.snap(os.path.join(OUT, rest + ".png"))
            mon.resume()
            note("snap " + rest)
        elif cmd == "dumptext":
            open(os.path.join(OUT, rest + ".txt"), "w").write(screen_text())
        elif cmd == "hold":
            name, v, n = rest.split()
            holds.append((ADDR[name], int(v), frame() + int(n)))
            tick()
        elif cmd == "set":
            name, v = rest.split()
            mon.put(ADDR[name], [int(v)])
            mon.resume()
        elif cmd == "need":
            need = os.path.join(XCHG, "need")
            got = os.path.join(XCHG, "steps.txt")
            open(need + ".tmp", "w").write(rest + "\n")
            os.rename(need + ".tmp", need)
            end = time.time() + 60
            while not os.path.exists(got) and time.time() < end:
                wait(10)
            if os.path.exists(got):
                new = [l.rstrip("\n") for l in open(got) if l.strip()]
                os.remove(got)
                note("steps for %s: %d" % (rest, len(new)))
                steps[i + 1:i + 1] = new
            else:
                note("TIMEOUT need " + rest)
        elif cmd == "peek":
            # peek NAME... : log the bytes at each (NAME:N for N of them)
            out = []
            for w in rest.split():
                name, _, n = w.partition(":")
                out.append("%s=%s" % (name, mon.get(ADDR[name], int(n or 1)).hex()))
            mon.resume()
            note("peek " + " ".join(out))
        elif cmd == "track":
            # sprite 2 (a game's own: Cannon Fire's shell, Backgammon's gliding checker), as the VIC shows it
            parts = rest.split()
            name, n = parts[0], int(parts[1])
            every = int(parts[2]) if len(parts) > 2 else 0
            stop = int(parts[3]) if len(parts) > 3 else 0
            if not hasattr(mon, "io"):
                mon.io = mon.bank("io")
            out = open(os.path.join(OUT, name + ".csv"), "w")
            out.write("frame,time,on,x,y\n")
            end = time.time() + n * FRAME
            was, shots, last_snap, rows, flights = 0, 0, -1, 0, 0
            while time.time() < end and not (stop and flights >= stop):
                d = mon.get(0xD000, 0x16, mon.io)  # (not $D019 up, which reading would change)
                f = frame()
                on = (d[0x15] >> 2) & 1
                x = d[4] | (((d[0x10] >> 2) & 1) << 8)
                if on or was:
                    out.write("%d,%.3f,%d,%d,%d\n" % (f, time.time(), on, x, d[5]))
                    rows += 1
                if on and every and (last_snap < 0 or f - last_snap >= every):
                    shots += 1
                    last_snap = f
                    mon.snap(os.path.join(OUT, "%s_%03d.png" % (name, shots)))
                mon.resume()
                flights += was and not on
                was = on
                time.sleep(FRAME)
            out.close()
            note("track %s: %d flights, %d rows, %d snaps" % (name, flights, rows, shots))
        elif cmd == "stack":
            # stack NAME (with STACKWATCH=1): the mark since the last one, "stack NAME used N", and the area filled again
            if STACK:
                stack_watch()
                note("stack %s used %d" % (rest, STACK["best"]))
                STACK["overall"] = max(STACK["overall"], STACK["best"])
                d = mon.get(STACK["sp"], 2)
                sp = d[0] | (d[1] << 8)
                if STACK["start"] + 8 < sp <= STACK["start"] + STACK["size"]:
                    mon.put(STACK["start"], bytes([0xA5]) * (sp - STACK["start"]))
                    STACK["best"] = 0
                mon.resume()
        elif cmd == "exit":
            if STACK:
                stack_watch()
                note("stack max %d of %d" % (max(STACK["best"], STACK["overall"]), STACK["size"]))
            note("exit")
            return
        else:
            note("unknown step " + step)
        i += 1


try:
    if any(l.split(" ")[0] in ("joy1", "mto", "mpoint", "mclick") for l in steps):
        mon.joy(0, 0x1F)                # the joystick in port 1 let go
        mon.resume()
    if any(l.startswith("joy ") for l in steps):
        mon.joy(1, 0x1F)                # the joystick in port 2 let go (VICE's simulated port reads 0 as all on)
        mon.resume()
    run()
finally:
    log.close()
