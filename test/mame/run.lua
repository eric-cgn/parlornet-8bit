-- A small test runner for MAME: reads /scripts/plan.txt, one step per line.
--   wait N             N frames (60 a second)
--   waittext TEXT [N]  until the 40-column text screen shows TEXT (at most N frames, default 1800)
--   title [N]          the title screen (Hi-Res, at start-up), which waits for a key: Return each second
--                      while it is up, until it is gone; at most N frames (default 1800)
--   type TEXT          type it (post_coded: {ENTER}, {LEFT}, {UP} ... and \r for Return)
--   oa C               Open-Apple and the key C
--   ctrl C             Control and the key C
--   snap NAME          save the screen as /out/NAME.png
--   settle [N]         until the program waits for a key with everything drawn: for 30 frames it has read
--                      the keyboard every frame and the screen has not changed; at most N frames (default
--                      1200). Before a snap, so that a screen still being drawn is not taken.
--   set TAG FIELD V    set an input field's value (DIP switches, configs)
--   hold NAME V N      keep the byte at the program's variable NAME (from the link map) at V for the
--                      next N frames, while the steps go on (the program's settings before it draws)
--   dumptext NAME      write the text screen to /out/NAME.txt
--   joy BITS [N]       the Apple joystick held (bits: 1 up, 2 down, 4 left, 8 right, 16 button 0, 32 button 1)
--                      for N frames (default 10), the stick all the way over, then let go, and 10 frames more
--   stick [X Y]        the stick held at X and Y (0 to 255, 128 the middle) until the next stick step; a
--                      stick step with no numbers lets it go back to the middle
--   button B V         joystick button B (0 or 1) down (V 1) or up (V 0) until the next button step for it
--   click ID [CELL]    point at the grid with this id, at the cell CELL of it (row by row, 0 for the first, or when
--                      the grid is a button), as the arrow keys would, and press Return
--   point ID [CELL]    the same without the key (an arrow key then moves on from it)
--   where              log the id of the grid the pointer is on and, for a grid of more than one cell, the cell
--                      ("where 3", "where 1 19", or "where none")
--   nostick V          V 1: the game port reads as a real one does with no joystick in it, its timers never
--                      running out; V 0: the joystick again
--   mrel DX DY         move the AppleMouse II card's mouse by DX and DY counts (about a pixel each; positive is
--                      right and down), a few counts a frame, and wait until it is done
--   mto X Y            put the pointer at X and Y (0 to 279, 0 to 191): the mouse is moved until the card's
--                      position (which the program's last read left in the screen holes) is there. The program
--                      has to be reading the card, so after a screen has been drawn the plan settles first.
--   mpoint ID [CELL]   move the mouse until the pointer is on the middle of that cell of the grid with this id (as
--                      `point` does, but by the mouse: the position is worked out from the table of grids)
--   mbutton V          the mouse button down (V 1) or up (V 0)
--   mclick             the button down for 8 frames and up again
--   poke HEX V ...     write the bytes V (negative ones as their two's complement) from address HEX on; at
--                      $D000-$DFFF it waits for a frame where the language card's bank 2 (the overlays') is in
--   watch HEX          from now on, log the frame whenever the byte at HEX changes ("120 mark 3"): a build
--                      with DHR_TIMING marks Backgammon's drawing at $FEFF (draw/backgammon.c)
--   stack NAME         (with STACKWATCH=1) log the C stack's mark since the last one as "stack NAME used N", and start over
--   exit               (with STACKWATCH=1 in run.sh the log also has the C stack's high-water mark: stackwatch.lua)
-- Addresses of the pointer's targets, from the link map (/xchg/addr.txt: name hex per line).
-- The Uthernet II test double, when the lab asks for it.
do
  local m = io.open("/xchg/use_w5100", "r")
  if m then m:close(); dofile("/scripts/w5100.lua") end
end
ADDR = {}
local af = io.open("/xchg/addr.txt", "r")
if af then
  for line in af:lines() do
    local name, hex = line:match("^(%S+)%s+(%x+)$")
    if name then ADDR[name] = tonumber(hex, 16) end
  end
  af:close()
end
-- Make the cell of a grid current: "ID [CELL]", the grid's id and the cell (row by row, 0 if none). Writes the
-- program's t_cur, t_c and t_r. Returns the id, or nil when no grid has it.
function aim(arg)
  local id, cell = arg:match("^(%d+)%s*(%d*)$")
  id = tonumber(id); cell = tonumber(cell) or 0
  local space = manager.machine.devices[":maincpu"].spaces["program"]
  local n = space:read_u8(ADDR.t_n)
  local found = nil
  for k = 0, n - 1 do if space:read_u8(ADDR.t_id + k) == id then found = k end end
  if not found then return nil end
  local cols = space:read_u8(ADDR.t_rc + found) >> 4
  if cols == 0 then cols = 1 end
  space:write_u8(ADDR.t_cur, found)
  space:write_u8(ADDR.t_c, cell % cols)
  space:write_u8(ADDR.t_r, cell // cols)
  return id
end
-- Where the pointer sits when it is on the cell CELL of the grid ID ("ID [CELL]"): pixel x and y, worked out from
-- the table of grids as the program places it for the arrow keys (the middle of the cell, x in half columns), or
-- nil when no grid has that id. The table's columns t_x to t_id follow each other in memory.
function cellpos(arg)
  local id, cell = arg:match("^(%d+)%s*(%d*)$")
  id = tonumber(id); cell = tonumber(cell) or 0
  local space = manager.machine.devices[":maincpu"].spaces["program"]
  local n = space:read_u8(ADDR.t_n)
  local found = nil
  for k = 0, n - 1 do if space:read_u8(ADDR.t_id + k) == id then found = k end end
  if not found then return nil end
  local function col(back) return space:read_u8(ADDR.t_id - back + found) end
  local cols = space:read_u8(ADDR.t_rc + found) >> 4
  if cols == 0 then cols = 1 end
  local c, r = cell % cols, cell // cols
  local hx = col(160) + c * col(96) + (col(96) >> 1)
  local hy = col(128) + r * col(64) + (col(64) >> 1)
  return (hx * 7) >> 1, hy
end
local steps = {}
for line in io.lines("/scripts/plan.txt") do
  if line:match("%S") and not line:match("^#") then table.insert(steps, line) end
end
local i, waiting, deadline, release_oa = 1, 0, nil, nil
local hold_addr, hold_v, hold_until = nil, 0, 0
local log = io.open("/out/run.log", "w")
local space = manager.machine.devices[":maincpu"].spaces["program"]
local rowbase = {}
for r = 0, 23 do rowbase[r] = 0x400 + (r % 8) * 0x80 + math.floor(r / 8) * 0x28 end

local function screen_text()
  local out = {}
  for r = 0, 23 do
    local s = {}
    for c = 0, 39 do
      local b = space:read_u8(rowbase[r] + c) & 0x7F
      if b < 0x20 then b = b + 0x40 end
      s[#s + 1] = string.char(b)
    end
    out[#out + 1] = table.concat(s)
  end
  return table.concat(out, "\n")
end

local function field(tag, name)
  local port = manager.machine.ioport.ports[tag]
  return port and port.fields[name]
end

-- (the keyboard's reads, which only kbd_get makes: the program waits for a key while they go on)
local kbd_reads = 0
kbd_tap = space:install_read_tap(0xC000, 0xC000, "kbd", function(offset, data, mask)
  kbd_reads = kbd_reads + 1
end)

local joy = dofile("/scripts/joy.lua")    -- the Apple joystick (run.sh gives MAME -gameio joy)
-- The mouse card's X and Y ports (run.sh gives MAME -sl4 mouse) hold a count, 0 to 255, that the card's
-- firmware reads and compares with the last one, so a move is a count raised or lowered. A field is left at
-- its count when the move is done (letting go would put it back to 0, which the firmware reads as a move).
local mouse_cnt = {x = 0, y = 0}
local mouse_left, mouse_to = nil, nil
local function mouse_field(axis)
  return field(":sl4:mouse:a2mse_" .. axis, axis == "x" and "Mouse X" or "Mouse Y")
end
local stack_step, stack_report, stack_mark
do
  local f = io.open("/xchg/stackwatch", "r")
  if f and ADDR.cstack_start then
    f:close()
    stack_step, stack_report, stack_mark = dofile("/scripts/stackwatch.lua")({
      start = ADDR.cstack_start, size = ADDR.cstack_size, spaddr = function() return ADDR.sp end,
      log = function(s) log:write(string.format("%d %s\n", frame, s)) end,
      base = function() return 0 end,
      -- (the kit's reads and writes of the auxiliary memory and zero page: RAMRD, RAMWRT, ALTZP)
      skip = function() return space:read_u8(0xC013) >= 0x80 or space:read_u8(0xC014) >= 0x80
        or space:read_u8(0xC016) >= 0x80 end,
    })
  end
end
local joy_until = nil

frame = 0
local watch_addr, watch_v = nil, nil
sub = emu.add_machine_frame_notifier(function()
  frame = frame + 1
  if stack_step then stack_step() end
  if watch_addr then
    local v = space:read_u8(watch_addr)
    if v ~= watch_v then log:write(frame .. " mark " .. v .. "\n"); watch_v = v end
  end
  if hold_addr and frame < hold_until then space:write_u8(hold_addr, hold_v) end
  if release_oa and frame >= release_oa then
    field(":keyb_special", "Open Apple"):clear_value()
    release_oa = nil
  end
  if release_ctrl and frame >= release_ctrl then
    field(":keyb_special", "Control"):clear_value()
    release_ctrl = nil
  end
  if release_caps and frame >= release_caps then
    field(":keyb_special", "Caps Lock"):clear_value()
    release_caps = nil
  end
  if joy_until and frame >= joy_until then
    joy.release(); joy_until = nil
  end
  if waiting > 0 then waiting = waiting - 1 return end
  local step = steps[i]
  if not step then return end
  local cmd, rest = step:match("^(%S+)%s*(.*)$")
  if cmd == "wait" then
    waiting = tonumber(rest); i = i + 1
  elseif cmd == "waittext" then
    local text, n = rest:match("^(.-)%s+(%d+)$")
    if not text then text, n = rest, 1800 end
    if not deadline then deadline = frame + tonumber(n) end
    if screen_text():find(text, 1, true) then
      log:write(frame .. " found " .. text .. "\n"); deadline = nil; i = i + 1
    elseif frame > deadline then
      log:write(frame .. " TIMEOUT waiting for " .. text .. "\n"); deadline = nil; i = i + 1
    end
  elseif cmd == "title" then
    -- the title screen: graphics ($C01A bit 7 clear) in Hi-Res ($C01D bit 7 set). Return every second
    -- while it is up (one pressed while the program still loads is not taken), until text mode is back.
    -- (up after 30 frames of Hi-Res, and gone after 30 of text: the start-up shows Hi-Res for a moment
    -- before the title)
    if not deadline then deadline = frame + (tonumber(rest) or 1800); title_key = nil; title_text = 0; title_up = 0 end
    local up = space:read_u8(0xC01A) < 0x80 and space:read_u8(0xC01D) >= 0x80
    title_text = up and 0 or title_text + 1
    title_up = up and title_up + 1 or 0
    if title_up >= 30 and (not title_key or frame - title_key >= 60) then
      if not title_key then log:write(frame .. " title\n") end
      manager.machine.natkeyboard:post("\r"); title_key = frame
    elseif title_text >= 30 and title_key then
      log:write(frame .. " title gone\n"); deadline = nil; i = i + 1
    elseif frame > deadline then
      log:write(frame .. (title_key and " title stays\n" or " no title\n")); deadline = nil; i = i + 1
    end
  elseif cmd == "type" then
    manager.machine.natkeyboard:post_coded((rest:gsub("\\r", "\r"))); i = i + 1
  elseif cmd == "oa" then
    field(":keyb_special", "Open Apple"):set_value(1)
    manager.machine.natkeyboard:post_coded(rest)
    release_oa = frame + 20; waiting = 25; i = i + 1
  elseif cmd == "ctrl" then
    field(":keyb_special", "Control"):set_value(1)
    manager.machine.natkeyboard:post_coded(rest)
    release_ctrl = frame + 20; waiting = 25; i = i + 1
  elseif cmd == "need" then
    -- ask the lab's orchestrator for steps: write /xchg/need, wait for /xchg/steps.txt, run its lines next
    if not need_asked then
      local f = io.open("/xchg/need.tmp", "w"); f:write(rest .. "\n"); f:close(); os.rename("/xchg/need.tmp", "/xchg/need"); need_asked = frame
    end
    local f = io.open("/xchg/steps.txt", "r")
    if f then
      local new = {}
      for line in f:lines() do if line:match("%S") then table.insert(new, line) end end
      f:close(); os.remove("/xchg/steps.txt")
      log:write(frame .. " steps for " .. rest .. ": " .. #new .. "\n")
      for k = #new, 1, -1 do table.insert(steps, i + 1, new[k]) end
      need_asked = nil; i = i + 1
    elseif frame - need_asked > 3600 then
      log:write(frame .. " TIMEOUT need " .. rest .. "\n"); need_asked = nil; i = i + 1
    end
  elseif cmd == "click" then
    -- point at the grid whose id is given, at its cell (as the arrow keys would) and press Return
    -- (a screen that is being drawn has no grids yet: it tries again for ten seconds)
    if aim(rest) then
      manager.machine.natkeyboard:post("\r")
      log:write(frame .. " click " .. rest .. "\n")
      aim_tries = 0; waiting = 10; i = i + 1
    else
      aim_tries = (aim_tries or 0) + 1
      if aim_tries > 600 then
        local ids = {}
        for k = 0, space:read_u8(ADDR.t_n) - 1 do ids[#ids + 1] = space:read_u8(ADDR.t_id + k) end
        log:write(frame .. " NO TARGET " .. rest .. " (the grids' ids: " .. table.concat(ids, " ") .. ")\n")
        aim_tries = 0; waiting = 10; i = i + 1
      end
    end
  elseif cmd == "point" then
    -- make the cell the current one, without a key (an arrow key then moves on from it)
    aim_tries = (aim_tries or 0) + 1
    if aim(rest) or aim_tries > 600 then
      if aim_tries > 600 then log:write(frame .. " NO TARGET " .. rest .. "\n") end
      aim_tries = 0; i = i + 1
    end
  elseif cmd == "arrows" then
    -- e.g. "RRRDD": each arrow key pressed for 4 frames, 12 frames apart
    local map = {R = {":X7", "→"}, L = {":X7", "←"}, D = {":X7", "↓"}, U = {":X6", "↑"}}
    if not arrow_q then arrow_q = rest; arrow_t = 0 end
    if arrow_t == 0 then
      local c = arrow_q:sub(1, 1)
      if c == "" then arrow_q = nil; i = i + 1; return end
      arrow_f = field(map[c][1], map[c][2]); arrow_f:set_value(1); arrow_t = 1
    elseif arrow_t == 4 then
      arrow_f:clear_value(); arrow_t = arrow_t + 1
    elseif arrow_t >= 12 then
      arrow_q = arrow_q:sub(2); arrow_t = 0; return
    else
      arrow_t = arrow_t + 1
    end
    if arrow_t > 1 then arrow_t = arrow_t end
  elseif cmd == "key" then
    -- the IIe's own codes: left 8, right 21, up 11, down 10, return 13, escape 27, delete 127
    local codes = {left = 8, right = 21, up = 11, down = 10, ret = 13, esc = 27, del = 127, tab = 9}
    local s = {}
    for word in rest:gmatch("%S+") do
      local n, name = word:match("^(%d*)(%a+)$")
      for k = 1, (tonumber(n) or 1) do s[#s + 1] = string.char(codes[name]) end
    end
    manager.machine.natkeyboard:post(table.concat(s)); i = i + 1
  elseif cmd == "caps" then
    field(":keyb_special", "Caps Lock"):set_value(1)
    release_caps = frame + 10; waiting = 15; i = i + 1
  elseif cmd == "oaraw" then
    -- Open-Apple held while the next steps type (released by oaup)
    field(":keyb_special", "Open Apple"):set_value(1); i = i + 1
  elseif cmd == "oaup" then
    field(":keyb_special", "Open Apple"):clear_value(); i = i + 1
  elseif cmd == "settle" then
    if not deadline then
      deadline = frame + (tonumber(rest) or 1200); settle_n = 0; settle_px = nil; settle_reads = kbd_reads
    end
    local px = manager.machine.screens[":screen"]:pixels()
    settle_n = (kbd_reads > settle_reads and px == settle_px) and settle_n + 1 or 0
    settle_px = px; settle_reads = kbd_reads
    if settle_n >= 30 then
      log:write(frame .. " settled\n"); deadline = nil; settle_px = nil; i = i + 1
    elseif frame > deadline then
      log:write(frame .. " TIMEOUT settling\n"); deadline = nil; settle_px = nil; i = i + 1
    end
  elseif cmd == "snap" then
    manager.machine.screens[":screen"]:snapshot("/out/" .. rest .. ".png")
    log:write(frame .. " snap " .. rest .. "\n"); i = i + 1
  elseif cmd == "dumpmem" then
    local a, n, name = rest:match("^(%x+)%s+(%d+)%s+(%S+)$")
    a = tonumber(a, 16)
    local f = io.open("/out/" .. name .. ".bin", "wb")
    for k = 0, tonumber(n) - 1 do f:write(string.char(space:read_u8(a + k))) end
    f:close(); i = i + 1
  elseif cmd == "dumptext" then
    local f = io.open("/out/" .. rest .. ".txt", "w"); f:write(screen_text()); f:close(); i = i + 1
  elseif cmd == "set" then
    local tag, name, v = rest:match("^(%S+)%s+(.-)%s+(%d+)$")
    local f = field(tag, name)
    if f then f.user_value = tonumber(v) else log:write("no field " .. rest .. "\n") end
    i = i + 1
  elseif cmd == "hold" then
    local name, v, n = rest:match("^(%S+)%s+(%d+)%s+(%d+)$")
    hold_addr, hold_v, hold_until = ADDR[name], tonumber(v), frame + tonumber(n)
    if not hold_addr then log:write("no address for " .. name .. "\n") end
    i = i + 1
  elseif cmd == "joy" then
    local bits, n = rest:match("^(%d+)%s*(%d*)$")
    n = tonumber(n) or 10
    joy.bits(tonumber(bits))
    log:write(frame .. " joy " .. rest .. "\n")
    joy_until = frame + n; waiting = n + 10; i = i + 1
  elseif cmd == "where" then
    local c = space:read_u8(ADDR.t_cur)
    local n = space:read_u8(ADDR.t_n)
    local what = "none"
    if c < n then
      local rc = space:read_u8(ADDR.t_rc + c)
      what = tostring(space:read_u8(ADDR.t_id + c))
      if rc ~= 0x11 then what = what .. " " .. (space:read_u8(ADDR.t_r) * (rc >> 4) + space:read_u8(ADDR.t_c)) end
    end
    log:write(frame .. " where " .. what .. "\n")
    i = i + 1
  elseif cmd == "stick" then
    local x, y = rest:match("^(%d+)%s+(%d+)$")
    joy.stick(tonumber(x), tonumber(y)); i = i + 1
  elseif cmd == "button" then
    local b, v = rest:match("^(%d)%s+(%d)$")
    joy.button(tonumber(b), tonumber(v)); i = i + 1
  elseif cmd == "poke" then
    local a = tonumber(rest:match("^(%x+)"), 16)
    if a >= 0xD000 and a < 0xE000 and space:read_u8(0xC011) < 0x80 then return end
    local k = 0
    for word in rest:gmatch("%S+") do
      if k > 0 then space:write_u8(a + k - 1, tonumber(word) & 0xFF) end
      k = k + 1
    end
    i = i + 1
  elseif cmd == "watch" then
    watch_addr = tonumber(rest, 16); watch_v = space:read_u8(watch_addr)
    log:write(frame .. " mark " .. watch_v .. "\n"); i = i + 1
  elseif cmd == "mrel" then
    if not mouse_left then
      local dx, dy = rest:match("^(-?%d+)%s+(-?%d+)$")
      mouse_left = {tonumber(dx), tonumber(dy)}
    end
    local function part(d) return d > 6 and 6 or d < -6 and -6 or d end
    local sx, sy = part(mouse_left[1]), part(mouse_left[2])
    mouse_cnt.x = (mouse_cnt.x + sx) % 256
    mouse_cnt.y = (mouse_cnt.y + sy) % 256
    mouse_field("x"):set_value(mouse_cnt.x)
    mouse_field("y"):set_value(mouse_cnt.y)
    mouse_left = {mouse_left[1] - sx, mouse_left[2] - sy}
    if mouse_left[1] == 0 and mouse_left[2] == 0 then
      mouse_left = nil; waiting = 6; i = i + 1
    end
  elseif cmd == "mto" then
    -- the card's position as the last READMOUSE left it in the screen holes of slot 4 (x at $47C and $57C, y at
    -- $4FC), which is where the program's pointer is: the mouse moves toward it each third frame, and the step
    -- is done when the position has been there for four checks. The card passes on a little less than the
    -- counts it is given, so the step is the error and a tenth over, at most 8 counts.
    if not mouse_to then
      local x, y = rest:match("^(%d+)%s+(%d+)$")
      mouse_to = {tonumber(x), tonumber(y), 0, 0, frame}
    end
    if frame % 3 == 0 then
      local mx = space:read_u8(0x47C) | (space:read_u8(0x57C) << 8)
      local my = space:read_u8(0x4FC)
      local ex, ey = mouse_to[1] - mx, mouse_to[2] - my
      if ex == 0 and ey == 0 then
        mouse_to[3] = mouse_to[3] + 1
      else
        mouse_to[3] = 0
        local function step(e)
          if e == 0 then return 0 end
          local n = math.floor(math.abs(e) * 1.1 + 0.5)
          if n < 1 then n = 1 elseif n > 8 then n = 8 end
          return e > 0 and n or -n
        end
        mouse_cnt.x = (mouse_cnt.x + step(ex)) % 256
        mouse_cnt.y = (mouse_cnt.y + step(ey)) % 256
        mouse_field("x"):set_value(mouse_cnt.x)
        mouse_field("y"):set_value(mouse_cnt.y)
      end
      if mouse_to[3] >= 4 then
        mouse_to = nil; i = i + 1
      elseif frame - mouse_to[5] > 900 then
        log:write(frame .. " mto TIMEOUT at " .. mx .. "," .. my .. "\n"); mouse_to = nil; i = i + 1
      end
    end
  elseif cmd == "mpoint" then
    -- (a screen that is being drawn has no grids yet: it tries again for ten seconds)
    local x, y = cellpos(rest)
    if x then
      aim_tries = 0
      steps[i] = "mto " .. x .. " " .. y
    else
      aim_tries = (aim_tries or 0) + 1
      if aim_tries > 600 then
        log:write(frame .. " NO TARGET " .. rest .. "\n"); aim_tries = 0; i = i + 1
      end
    end
  elseif cmd == "mbutton" then
    local f = field(":sl4:mouse:a2mse_button", "Mouse Button")
    if rest == "1" then f:set_value(1) else f:clear_value() end
    waiting = 4; i = i + 1
  elseif cmd == "mclick" then
    steps[i] = "mbutton 1"
    table.insert(steps, i + 1, "wait 8")
    table.insert(steps, i + 2, "mbutton 0")
    table.insert(steps, i + 3, "wait 8")
  elseif cmd == "nostick" then
    joy.nostick(space, rest == "1"); i = i + 1
  elseif cmd == "stack" then
    if stack_mark then stack_mark(rest) end
    i = i + 1
  elseif cmd == "exit" then
    if stack_report then log:write(frame .. " " .. stack_report() .. "\n") end
    log:write(frame .. " exit\n"); log:close()
    manager.machine:exit()
    i = i + 1
  else
    log:write("unknown step " .. step .. "\n"); i = i + 1
  end
end)
