-- gsrun.lua: plan runner for MAME's Apple IIgs (apple2gs), one step per line in the plan file
-- (GSPLAN env, default /scripts/plan.txt). Frames are 1/60 s of emulated time. Output goes to /out.
--   wait N               N frames
--   snap NAME            /out/NAME.png (MAME's native 704x231 frame; GS pixel (x,y) is at (x+32, y+16))
--   mto X Y              move the pointer to GS screen coordinates (0..639, 0..199), closed loop
--   mrel DX DY           move by raw ADB counts (about 0.6 pixel each on the desktop), 12 at a time
--   mhome                pin the pointer to the top-left corner
--   mpoint ID [CELL]     move the mouse until the pointer is on the middle of that cell of the grid with this id
--                        (as `point` does, but by the mouse: the position is worked out from the table of grids)
--   mdown / mup          mouse button
--   mclick [X Y]         (move there and) click the mouse
--   dclick [X Y]         (move there and) double-click
--   drag X Y             button down here, move to X Y, button up (menus: mto title, drag item)
--   key K[+K...]         press keys together (ADB key names or aliases: cmd opt shift ctrl ret esc tab
--                        del space up down left right, or a single character such as q)
--   type TEXT            type text through MAME's natural keyboard (\r is Return)
--   pos                  log the pointer position
--   setport TAG FIELD V  set an input field (e.g. :modem:null_modem:RS232_TXBAUD Baud 13)
--   ports                write every input field and its settings to /out/ports.txt
--   log TEXT             write TEXT to the log
--   exit
-- and for ParlorNet (test/lab/gs.sh; /xchg/addr.txt has the program's first bytes and its targets):
--   waittext TEXT [N]    until the 40-column text screen (bank $E0) shows TEXT, at most N frames
--   title [N]            the title screen (Hi-Res, not Super Hi-Res), which waits for a key: Return each
--                        second while it is up, until it is gone; at most N frames
--   dumptext NAME        the text screen into /out/NAME.txt
--   click ID [CELL]      make the grid ID's cell CELL (row by row, 0 for the first, or for a button) the
--                        pointer's, as the arrow keys would, and press Return
--   point ID [CELL]      make it current without a key
--   arrows RLUD...       arrow keys, one after another
--   oa C                 Open-Apple and the key C
--   need WHAT            ask the orchestrator (orch.py) for the steps of a move, and run them next
--   findpn               log the bank the program runs in
--   dump HEX N NAME      N bytes from address HEX into /out/NAME.bin; dumppn: the address in the program's bank
--   dbg COMMAND          a MAME debugger command (when MAME runs with -debug)
--   joy BITS [N]         the Apple joystick held (bits: 1 up, 2 down, 4 left, 8 right, 16 button 0,
--                        32 button 1) for N frames (default 10), then let go, and 10 frames more
--   stick [X Y], button B V, nostick V, where, settle [N]: as in run.lua
local plan_path = os.getenv("GSPLAN") or "/scripts/plan.txt"
local steps = {}
for line in io.lines(plan_path) do
  line = line:gsub("%s+$", "")
  if line:match("%S") and not line:match("^%s*#") then steps[#steps + 1] = line end
end
local log = io.open("/out/run.log", "w")
local function L(s) log:write(s .. "\n"); log:flush() end
local space = manager.machine.devices[":maincpu"].spaces["program"]
-- Make the cell of a grid current in the program's bank (base): "ID [CELL]", the grid's id and the cell (row by
-- row, 0 if none), written to its t_cur, t_c and t_r. Returns the id, or nil when no grid has it.
local function aim(base, arg)
  local id, cell = arg:match("^(%d+)%s*(%d*)$")
  id = tonumber(id); cell = tonumber(cell) or 0
  local n = space:read_u8(base + ADDR.t_n)
  local found = nil
  for k = 0, n - 1 do if space:read_u8(base + ADDR.t_id + k) == id then found = k end end
  if not found then return nil end
  local cols = space:read_u8(base + ADDR.t_rc + found) >> 4
  if cols == 0 then cols = 1 end
  space:write_u8(base + ADDR.t_cur, found)
  space:write_u8(base + ADDR.t_c, cell % cols)
  space:write_u8(base + ADDR.t_r, cell // cols)
  return id
end
local ports = manager.machine.ioport.ports
-- (the keyboard's reads at $E0C000, which only kbd_get makes: the program waits for a key while they go on)
local kbd_reads = 0
kbd_tap = space:install_read_tap(0xE0C000, 0xE0C000, "kbd", function(offset, data, mask)
  kbd_reads = kbd_reads + 1
end)

-- The pointer position as the GS firmware keeps it (bank E1: x word at $00E9, y word at $00EB).
local function rd16(a) return space:read_u8(a) | (space:read_u8(a + 1) << 8) end
local function getpos()
  local x, y = rd16(0xE100E9), rd16(0xE100EB)
  if x >= 0x8000 then x = x - 0x10000 end
  if y >= 0x8000 then y = y - 0x10000 end
  return x, y
end

local function field(tag, name) local p = ports[tag]; return p and p.fields[name] end
local fx = field(":macadb:MOUSE1", "Mouse X")
local fy = field(":macadb:MOUSE2", "Mouse Y")
local fb = field(":macadb:MOUSE0", "Mouse Button 0")
local MX, MY = 0, 0              -- the ADB mouse counters we feed (8-bit, wrap)

-- Keys: every ADB key field by its first label, plus aliases.
local keys = {}
for tag, p in pairs(ports) do
  if tag:match("^:macadb:KEY") then
    for name, f in pairs(p.fields) do
      keys[name] = f
      local first = name:match("^(%S+)%s%s")
      if first then keys[first] = f end
    end
  end
end
local alias = { cmd = "Command / Open Apple", opt = "Option / Solid Apple", shift = "Shift", ctrl = "Control",
  ret = "Return", esc = "Esc", tab = "Tab", del = "Backspace", space = "Space",
  up = "Up Arrow", down = "Down Arrow", left = "Left Arrow", right = "Right Arrow" }
local function keyfield(k) return keys[alias[k] or k] or keys[k:lower()] end

-- ParlorNet additions: the 40-column text page in bank E0, the program's bank, its targets.
local rowbase = {}
for r = 0, 23 do rowbase[r] = 0xE00400 + (r % 8) * 0x80 + math.floor(r / 8) * 0x28 end
local function screen_text()
  local out = {}
  for r = 0, 23 do
    local t = {}
    for c = 0, 39 do
      local b = space:read_u8(rowbase[r] + c) & 0x7F
      if b < 0x20 then b = b + 0x40 end
      t[#t + 1] = string.char(b)
    end
    out[#out + 1] = table.concat(t)
  end
  return table.concat(out, "\n")
end
ADDR = {}
do
  local af = io.open("/xchg/addr.txt", "r")
  if af then
    for line in af:lines() do
      local name, hex = line:match("^(%S+)%s+(%x+)$")
      if name then ADDR[name] = tonumber(hex, 16) end
    end
    af:close()
  end
end
local PNBANK = nil
local function findpn()
  local sig = ADDR.sig
  if not sig then return nil end
  for bank = 2, 0x7F do
    local a = bank * 0x10000 + 0x4000
    local ok = true
    for k = 0, 3 do
      if space:read_u8(a + k) ~= ((sig >> (8 * (3 - k))) & 0xFF) then ok = false; break end
    end
    if ok then return bank end
  end
  return nil
end
local deadline = nil
local stack_step, stack_report, stack_mark
do
  local f = io.open("/xchg/stackwatch", "r")
  if f and ADDR.cstack_start then
    f:close()
    stack_step, stack_report, stack_mark = dofile("/scripts/stackwatch.lua")({
      start = ADDR.cstack_start, size = ADDR.cstack_size,
      -- (the stack pointer is in the direct page of bank 0, which is the program's while its code runs)
      spaddr = function()
        local cpu = manager.machine.devices[":maincpu"]
        PNBANK = PNBANK or findpn()
        if PNBANK and cpu.state["PB"].value == PNBANK and (cpu.state["PC"].value & 0xFFFF) < 0xD000 then
          return cpu.state["D"].value + ADDR.sp
        end
      end,
      log = function(s) L(frame .. " " .. s) end,
      base = function() PNBANK = PNBANK or findpn(); return PNBANK and PNBANK * 0x10000 end,
      skip = function() return false end,
    })
  end
end
local joy = dofile("/scripts/joy.lua")    -- the Apple joystick (gs.sh gives MAME -gameio joy)

local i, wait = 1, 0
frame = 0
local task = nil                 -- a coroutine-like table {fn=function() return done end}
local held = {}

-- (posfn gives the pointer's place when it is not the desktop's: the program keeps its own, which it reads
-- from the Miscellaneous Tool Set and puts in the AppleMouse II card's screen holes, as the card's firmware does)
local function start_move(tx, ty, timeout, posfn)
  local settle, t0, phase = 0, frame, 0
  return function()
    phase = phase + 1
    if phase % 2 == 1 then return false end -- move every second frame, let the ADB poll catch up
    local x, y = (posfn or getpos)()
    local ex, ey = tx - x, ty - y
    if ex == 0 and ey == 0 then
      settle = settle + 1
      if settle >= 4 then return true end
      return false
    end
    settle = 0
    local function step(e)
      if e == 0 then return 0 end
      local s = math.floor(math.abs(e) * 1.2 + 0.5)
      if s < 1 then s = 1 end
      if s > 12 then s = 12 end
      return e > 0 and s or -s
    end
    MX = MX + step(ex); MY = MY + step(ey)
    if frame - t0 > (timeout or 900) then L(frame .. " mto TIMEOUT at " .. x .. "," .. y); return true end
    return false
  end
end

-- The mouse's way to a cell of a grid ("ID [CELL]"): where the program puts its pointer for that cell (the middle of it, x in
-- half columns times 3.5, y in lines, worked out from the table of grids, whose columns t_x to t_id follow each
-- other in memory), then start_move there, by the position the program has for the mouse. A screen that is being drawn has no grids yet, so it tries again each
-- frame for ten seconds before it says there is no target.
local function mouse_cell(arg)
  local tries, inner = 0, nil
  return function()
    if inner then return inner() end
    PNBANK = PNBANK or findpn()
    local base = (PNBANK or 0) * 0x10000
    local id, cell = arg:match("^(%d+)%s*(%d*)$")
    id = tonumber(id); cell = tonumber(cell) or 0
    local n = space:read_u8(base + ADDR.t_n)
    local found = nil
    for k = 0, n - 1 do if space:read_u8(base + ADDR.t_id + k) == id then found = k end end
    if found then
      local function col(back) return space:read_u8(base + ADDR.t_id - back + found) end
      local cols = space:read_u8(base + ADDR.t_rc + found) >> 4
      if cols == 0 then cols = 1 end
      local c, r = cell % cols, cell // cols
      local hx = col(160) + c * col(96) + (col(96) >> 1)
      local hy = col(128) + r * col(64) + (col(64) >> 1)
      L(frame .. " mpoint " .. arg .. " at " .. ((hx * 7) >> 1) .. " " .. hy)
      inner = start_move((hx * 7) >> 1, hy, nil, function()
        local b = (PNBANK or 0) * 0x10000
        return space:read_u8(b + 0x47C) | (space:read_u8(b + 0x57C) << 8), space:read_u8(b + 0x4FC)
      end)
      return inner()
    end
    tries = tries + 1
    if tries > 600 then L(frame .. " NO TARGET " .. arg); return true end
    return false
  end
end

local function seq(list) -- run a list of task functions one after another
  local k = 1
  return function()
    while list[k] do
      if not list[k]() then return false end
      k = k + 1
    end
    return true
  end
end
local function delay(n) local c = 0; return function() c = c + 1; return c >= n end end
local function act(fn) return function() fn(); return true end end
-- Point at a grid's cell ("ID [CELL]"), then press Return when key is set (gap frames after it). A screen that is
-- being drawn has no grids yet, so it tries again each frame for ten seconds before it says there is no target.
local function aimed(arg, key, gap)
  local tries, inner = 0, nil
  return function()
    if inner then return inner() end
    PNBANK = PNBANK or findpn()
    if aim((PNBANK or 0) * 0x10000, arg) then
      L(frame .. (key and " click " or " point ") .. arg)
      if not key then return true end
      local f = keyfield("ret")
      inner = seq({ act(function() f:set_value(1) end), delay(4), act(function() f:clear_value() end), delay(gap) })
      return inner()
    end
    tries = tries + 1
    if tries > 600 then L(frame .. " NO TARGET " .. arg); return true end
    return false
  end
end
local function button(v) return act(function() if v then fb:set_value(1) else fb:clear_value() end end) end

local function dump_ports()
  local f = io.open("/out/ports.txt", "w")
  for tag, p in pairs(ports) do
    for name, fl in pairs(p.fields) do
      f:write(string.format("%s\t%s\tdef=%d\n", tag, name, fl.defvalue))
      local ok, st = pcall(function() return fl.settings end)
      if ok and st then
        for v, n in pairs(st) do f:write(string.format("\t\t%d = %s\n", v, n)) end
      end
    end
  end
  f:close()
end

sub = emu.add_machine_frame_notifier(function()
  frame = frame + 1
  if stack_step then stack_step() end
  if task then
    if task() then task = nil end
  elseif wait > 0 then
    wait = wait - 1
  else
    local s = steps[i]
    if s then
      i = i + 1
      local cmd, rest = s:match("^(%S+)%s*(.*)$")
      local a, b = rest:match("^(%-?%d+)%s+(%-?%d+)")
      a, b = tonumber(a), tonumber(b)
      if cmd == "wait" then wait = tonumber(rest)
      elseif cmd == "snap" then
        manager.machine.screens[":screen"]:snapshot("/out/" .. rest .. ".png"); L(frame .. " snap " .. rest)
      elseif cmd == "mto" then task = start_move(a, b)
      elseif cmd == "mpoint" then task = mouse_cell(rest)
      elseif cmd == "mrel" then
        -- (the mouse reports at most 63 counts at a time, so a long move goes in steps of 12)
        local ra, rb = a, b
        task = function()
          local sa, sb = math.max(-12, math.min(12, ra)), math.max(-12, math.min(12, rb))
          MX = MX + sa; MY = MY + sb; ra = ra - sa; rb = rb - sb
          if ra == 0 and rb == 0 then wait = 6; return true end
          return false
        end
      elseif cmd == "mhome" then
        local n = 0
        task = function() n = n + 1; MX = MX - 8; MY = MY - 8; return n >= 160 end
      elseif cmd == "mdown" then fb:set_value(1); wait = 6
      elseif cmd == "mup" then fb:clear_value(); wait = 6
      elseif cmd == "click" then
        task = aimed(rest, true, 10)
      elseif cmd == "need" then
        -- ask the lab's orchestrator for steps (xchg/need), then run the lines of xchg/steps.txt next
        local asked = frame
        local fo = io.open("/xchg/need.tmp", "w"); fo:write(rest .. "\n"); fo:close(); os.rename("/xchg/need.tmp", "/xchg/need")
        task = function()
          local f = io.open("/xchg/steps.txt", "r")
          if f then
            local new = {}
            for line in f:lines() do if line:match("%S") then new[#new + 1] = line end end
            f:close(); os.remove("/xchg/steps.txt")
            L(frame .. " steps for " .. rest .. ": " .. #new)
            for k = #new, 1, -1 do table.insert(steps, i, new[k]) end
            return true
          end
          if frame - asked > 3600 then L(frame .. " TIMEOUT need " .. rest); return true end
          return false
        end
      elseif cmd == "arrows" then
        local names = { R = "right", L = "left", U = "up", D = "down" }
        local l = {}
        for c in rest:gmatch(".") do
          local f = keyfield(names[c])
          l[#l + 1] = act(function() f:set_value(1) end); l[#l + 1] = delay(4)
          l[#l + 1] = act(function() f:clear_value() end); l[#l + 1] = delay(10)
        end
        task = seq(l)
      elseif cmd == "oa" then
        local f1, f2 = keyfield("cmd"), keyfield(rest:lower())
        task = seq({ act(function() f1:set_value(1) end), delay(3), act(function() f2:set_value(1) end), delay(6),
          act(function() f2:clear_value() end), delay(3), act(function() f1:clear_value() end), delay(20) })
      elseif cmd == "caps" then
        -- (the IIgs types capitals with Shift)
      elseif cmd == "mclick" or cmd == "dclick" then
        local l = {}
        if a then l[#l + 1] = start_move(a, b) end
        local n = (cmd == "dclick") and 2 or 1
        for k = 1, n do
          l[#l + 1] = button(true); l[#l + 1] = delay(5); l[#l + 1] = button(false); l[#l + 1] = delay(6)
        end
        l[#l + 1] = delay(10)
        task = seq(l)
      elseif cmd == "drag" then
        task = seq({ button(true), delay(8), start_move(a, b), delay(8), button(false), delay(10) })
      elseif cmd == "key" then
        local fs = {}
        for k in rest:gmatch("[^+]+") do
          local f = keyfield(k)
          if f then fs[#fs + 1] = f else L("no key " .. k) end
        end
        local l = {}
        for _, f in ipairs(fs) do l[#l + 1] = act(function() f:set_value(1) end); l[#l + 1] = delay(2) end
        l[#l + 1] = delay(6)
        for k = #fs, 1, -1 do local f = fs[k]; l[#l + 1] = act(function() f:clear_value() end) end
        l[#l + 1] = delay(8)
        task = seq(l)
      elseif cmd == "type" then
        manager.machine.natkeyboard:post_coded((rest:gsub("\\r", "\r")))
        local n = 0
        task = function() n = n + 1; return n > 10 and manager.machine.natkeyboard.empty end
      elseif cmd == "stack" then
        if stack_mark then stack_mark(rest) end
      elseif cmd == "pos" then local x, y = getpos(); L(frame .. " pos " .. x .. " " .. y)
      elseif cmd == "mpos" then
        PNBANK = PNBANK or findpn()
        local b = (PNBANK or 0) * 0x10000
        L(frame .. " mpos " .. (space:read_u8(b + 0x47C) | (space:read_u8(b + 0x57C) << 8)) .. " " .. space:read_u8(b + 0x4FC))
      elseif cmd == "setport" then
        local tag, name, v = rest:match("^(%S+)%s+(.-)%s+(%d+)$")
        local f = field(tag, name)
        if f then f.user_value = tonumber(v); L("set " .. tag .. " " .. name .. " " .. v)
        else L("no field " .. rest) end
      elseif cmd == "ports" then dump_ports()
      elseif cmd == "log" then L(frame .. " " .. rest)
      elseif cmd == "dbg" then
        local d = manager.machine.debugger
        if d then d:command(rest); L(frame .. " dbg " .. rest) else L("no debugger") end
      elseif cmd == "waittext" then
        local text, n = rest:match("^(.-)%s+(%d+)$")
        if not text then text, n = rest, 3600 end
        local t0 = frame
        task = function()
          if screen_text():find(text, 1, true) then L(frame .. " found " .. text); return true end
          if frame - t0 > tonumber(n) then L(frame .. " TIMEOUT waiting for " .. text); return true end
          return false
        end
      elseif cmd == "title" then
        local t0, n, pressed = frame, tonumber(rest) or 1800, nil
        task = function()
          local up = space:read_u8(0xE0C01A) < 0x80 and space:read_u8(0xE0C01D) >= 0x80
              and space:read_u8(0xE0C029) < 0x80
          if up and (not pressed or frame - pressed >= 60) then
            if not pressed then L(frame .. " title") end
            manager.machine.natkeyboard:post("\r"); pressed = frame
            return false
          end
          if not up and pressed then L(frame .. " title gone"); return true end
          if frame - t0 > n then L(frame .. (pressed and " title stays" or " no title")); return true end
          return false
        end
      elseif cmd == "settle" then
        local t0, n, k, px, reads = frame, tonumber(rest) or 1200, 0, nil, kbd_reads
        task = function()
          local p = manager.machine.screens[":screen"]:pixels()
          k = (kbd_reads > reads and p == px) and k + 1 or 0
          px = p; reads = kbd_reads
          if k >= 30 then L(frame .. " settled"); return true end
          if frame - t0 > n then L(frame .. " TIMEOUT settling"); return true end
          return false
        end
      elseif cmd == "dumptext" then
        local f = io.open("/out/" .. rest .. ".txt", "w"); f:write(screen_text()); f:close()
      elseif cmd == "dump" then
        local ad, n, name = rest:match("^(%x+)%s+(%d+)%s+(%S+)$")
        ad = tonumber(ad, 16)
        local f = io.open("/out/" .. name .. ".bin", "wb")
        for k = 0, tonumber(n) - 1 do f:write(string.char(space:read_u8(ad + k))) end
        f:close(); L(frame .. " dump " .. name)
      elseif cmd == "findpn" then
        PNBANK = findpn(); L(frame .. " program bank " .. tostring(PNBANK))
      elseif cmd == "dumppn" then
        -- dumppn HEXADDR LEN NAME: memory in the program's bank
        PNBANK = PNBANK or findpn()
        local ad, n, name = rest:match("^(%x+)%s+(%d+)%s+(%S+)$")
        ad = (PNBANK or 0) * 0x10000 + tonumber(ad, 16)
        local f = io.open("/out/" .. name .. ".bin", "wb")
        for k = 0, tonumber(n) - 1 do f:write(string.char(space:read_u8(ad + k))) end
        f:close(); L(frame .. " dumppn " .. name)
      elseif cmd == "target" or cmd == "point" then
        -- make the target with this id current (as the arrow keys would); target also presses Return
        task = aimed(rest, cmd == "target", 8)
      elseif cmd == "joy" then
        local bits, n = rest:match("^(%d+)%s*(%d*)$")
        L(frame .. " joy " .. rest)
        task = seq({ act(function() joy.bits(tonumber(bits)) end), delay(tonumber(n) or 10), act(joy.release),
          delay(10) })
      elseif cmd == "stick" then joy.stick(a, b)
      elseif cmd == "button" then joy.button(a, b)
      elseif cmd == "nostick" then joy.nostick(space, rest == "1", 0xE0C064)
      elseif cmd == "where" then
        PNBANK = PNBANK or findpn()
        local base = (PNBANK or 0) * 0x10000
        local c, n = space:read_u8(base + ADDR.t_cur), space:read_u8(base + ADDR.t_n)
        local what = "none"
        if c < n then
          local rc = space:read_u8(base + ADDR.t_rc + c)
          what = tostring(space:read_u8(base + ADDR.t_id + c))
          if rc ~= 0x11 then what = what .. " " .. (space:read_u8(base + ADDR.t_r) * (rc >> 4) + space:read_u8(base + ADDR.t_c)) end
        end
        L(frame .. " where " .. what)
      elseif cmd == "exit" then
        if stack_report then L(frame .. " " .. stack_report()) end
        L(frame .. " exit"); log:close(); manager.machine:exit()
      else L("unknown step " .. s) end
    end
  end
  fx:set_value(MX & 0xff); fy:set_value(MY & 0xff)
end)
