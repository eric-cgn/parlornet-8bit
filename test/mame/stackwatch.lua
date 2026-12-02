-- Stack watch for the MAME runners (run.lua, gsrun.lua), switched on by STACKWATCH=1 in run.sh and gs.sh.
-- It measures how much of cc65's C stack a plan uses. When the program is first running, it fills the stack
-- area below the stack pointer with $A5. Every frame it reads how far up from the bottom the pattern has
-- been written over, and it logs each new high-water mark with the 6502 stack at that moment ("stack N
-- bytes ..."). A write tap on the part of the area the program has not reached yet logs the exact place and
-- the return addresses on the first write that goes deeper, so the log has the call chain of the deepest
-- point (when it is 8 bytes deeper than the last one logged). At the end of a plan (the step exit) it logs
-- the deepest write's place and chain, and the mark once more ("stack max N of SIZE"). The third result
-- is a function for the step "stack NAME", which logs the mark of the screen just shown ("stack NAME used N")
-- and fills the area again, so that each screen of a plan has a mark of its own.
--
-- The runner calls the file's function once, with cfg.start and cfg.size (the C stack's address in the program's
-- memory), cfg.spaddr (a function giving the address of the stack pointer, or nil when it cannot be told at the
-- moment: on the IIgs it is in the direct page, which the program has only while it runs), cfg.log (a function taking a line), cfg.base (a function giving the
-- address of the program's first byte: 0, or on the IIgs the bank's) and cfg.skip (a function that is true
-- while the memory the CPU sees is not the program's, as when the Double Hi-Res kit has the auxiliary
-- memory in). It returns a function to call every frame, a function giving the report and one for the step "stack".
return function(cfg)
  local PAT = 0xA5
  local cpu = manager.machine.devices[":maincpu"]
  local space = cpu.spaces["program"]
  local painted, best, tap, tap_to = false, 0, nil, nil
  local lowest, logged, deepest = nil, nil, nil
  local function rd(a) return space:read_u8(a) end
  local function chain()
    local s = cpu.state["S"].value
    local out = {}
    for k = 1, 40 do
      local a = (s > 0x1FF) and (s + k) or (0x100 + ((s + k) & 0xFF))     -- (the IIgs's is not in page 1)
      out[#out + 1] = string.format("%02X", rd(a))
    end
    return string.format("S=%04X PC=%04X stack=%s", s, cpu.state["PC"].value, table.concat(out, ""))
  end
  local function set_tap(base, to)
    if tap then tap:remove(); tap = nil end
    if to <= cfg.start then return end
    tap_to = to
    tap = space:install_write_tap(base + cfg.start, base + to - 1, "stackdeep", function(offset, data, mask)
      local a = offset - base
      if not lowest or a < lowest then
        lowest = a
        deepest = string.format("stack write at %04X (%d bytes) %s", a, cfg.start + cfg.size - a, chain())
        if not logged or a <= logged - 8 then logged = a; cfg.log(deepest) end
      end
    end)
  end
  local function step()
    if cfg.skip() then return end
    local base = cfg.base()
    if not base then return end
    local top = cfg.start + cfg.size
    if not painted then
      local spa = cfg.spaddr()
      if not spa then return end
      local sp = rd(spa) | (rd(spa + 1) << 8)
      if sp > cfg.start + 8 and sp <= top then
        for a = cfg.start, sp - 1 do space:write_u8(base + a, PAT) end
        painted = true
        cfg.log(string.format("stack painted %04X-%04X, sp %04X", cfg.start, sp - 1, sp))
        set_tap(base, sp)
      end
      return
    end
    local a = cfg.start
    while a < top and rd(base + a) == PAT do a = a + 1 end
    local used = top - a
    if used > best then
      best = used
      lowest = a
      cfg.log(string.format("stack %d bytes, lowest %04X", used, a))
      set_tap(base, a)
    end
  end
  local overall = 0
  -- The step "stack NAME": log the mark since the last one (or the start), "stack NAME used N", and fill the
  -- area again, so that the next screen of the plan has its own.
  local function mark(name)
    step()
    if not painted then cfg.log("stack " .. name .. " used 0 (not painted)"); return end
    cfg.log(string.format("stack %s used %d", name, best))
    if best > overall then overall = best end
    local base = cfg.base()
    local spa = cfg.spaddr()
    if not (base and spa) then return end
    local sp = rd(spa) | (rd(spa + 1) << 8)
    if sp > cfg.start + 8 and sp <= cfg.start + cfg.size then
      if tap then tap:remove(); tap = nil end         -- (the fill would trigger it)
      for a = cfg.start, sp - 1 do space:write_u8(base + a, PAT) end
      best, lowest, logged, deepest = 0, nil, nil, nil
      set_tap(base, sp)
    end
  end
  local function report()
    if deepest then cfg.log(deepest) end
    if best > overall then overall = best end
    return string.format("stack max %d of %d", overall, cfg.size)
  end
  return step, report, mark
end
