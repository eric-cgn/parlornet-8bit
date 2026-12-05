# Backlog

## Games in the IIe's auxiliary 64K

This is not needed today, since every game fits, and the note is kept for a future large game.

On the IIe a game overlay has 12,032 bytes in the language card, since paged replies let the reply buffer shrink and a table's moves and chat moved to low memory. Running the games from the auxiliary 64K instead would give each one most of a 32K space. The switch between the two halves costs only a few cycles, so the work is in what the games share with the main program. This plan is for when a game outgrows 10K. It waits until the C64 and the IIgs program have an answer too, since the games share their rules and the room matters only if every machine can use it.

In release 3.2.3 Backgammon is the fullest overlay on all three machines, then Cannon Fire and Grid Words. The overlays have 12,032 bytes on the IIe and the IIgs and 10,208 on the C64, and Backgammon leaves 1,987 bytes on the IIe, 1,702 on the IIgs and 844 on the C64. The rules those games share are 1.9K, 4.5K and 5.7K, and the rest of each overlay is the machine's own drawing.

On the C64 the resident program is 34K and ends where the overlays begin. Making the lobby an overlay of its own would free about 6K for the games, at the cost of a disk load each time a player goes back to the lobby. Part of the 4K of RAM under the I/O at $D000 holds only sprite shapes and could hold data. On the IIgs the games would need 65816 code to run in another bank, with long calls and the data bank set, and memory from the GS/OS Memory Manager. A IIgs also runs the IIe disk, which would get the IIe plan as it is.

Every game would run this way, the small ones too, so that there is one mechanism and the code stays simple.

The IIe build of 2.0.8 shows what the games use from the main program.

| Game | Runtime and libc routines | Our functions | Our variables |
|---|---|---|---|
| Reversi | 19 | 12 | 9 |
| Mancala | 15 | 16 | 10 |
| Five in a Row | 21 | 12 | 8 |
| Checkers | 24 | 19 | 15 |
| Dots and Boxes | 26 | 17 | 11 |
| Naval Combat | 26 | 14 | 7 |
| Rummy Tile | 33 | 19 | 11 |
| Tutorial | 32 | 21 | 9 |
| Grid Words | 40 | 26 | 16 |
| Cannon Fire | 43 | 16 | 8 |
| Backgammon | 47 | 27 | 33 |

Together the games use 93 runtime and libc symbols, 47 of our functions and 45 of our variables. These are the parts of the plan.

- **The runtime.** The games use 75 of cc65's runtime and libc modules, about 2K of code. A second copy is linked into the auxiliary 64K.
- **Drawing.** The Double Hi-Res kit already runs in the auxiliary 64K, so games call it directly with no switch.
- **The other functions.** About 25 calls for the table, the moves, the clock and the keyboard go through a jump table in the language card, which both halves can see. One shared routine switches the halves, calls the function and switches back.
- **Variables.** The table's game state, the parsed reply words and the reply line move to memory that doesn't switch, which is the language card or zero page. The kit's parameter page at $0200 switches with the halves, so it moves too.
- **Pointers.** A pointer passed from a game to the main program, such as the string in a call to draw text, points into the wrong half. Such calls copy their data into a shared buffer first. The reply words point the other way and are covered by moving the reply line.
- **The C stack.** cc65 passes arguments on its own stack. Either the jump table copies each function's arguments between two stacks, or the C stack moves into the language card for about 1K.

Until then, a big game can keep its art and tables in the auxiliary 64K, as Backgammon does, or be split into two overlays.

## The C64's lobby kept packed in the sprite RAM

This is not needed today, since everything fits, and the note is kept for a future large game.

If the C64's resident program needs more room, the first step is to move the start of the overlays up. The constant `C64_OVL` in `build.sh` sets it, and today it is `$9820`. Release 3.2.0 moved it up by 256 bytes for the lobby's wait, and release 3.2.1 moved it up by another 256 for the set phrases on the chat view. The largest overlay, Backgammon, is 9,364 bytes and the overlay space is 10,208, so the start can move up by as much as 844 bytes more. A slide of a few hundred bytes costs nothing and changes nothing else. This section describes what to do if that is not enough.

The lobby code is 4,439 bytes (`lobby.o` in the current build), and `tools/c64_pack.py` packs code to about three quarters of its size. The program could keep the packed copy in the RAM under the I/O and unpack it into the overlay space each time the player enters the lobby. The sprite shapes use only blocks 64 to 66 (`$D000-$D0BF`), which hold the pointer, its outline and the one shape a game loads. The rest of that RAM, `$D0C0` to `$DFFF` (3,904 bytes), is free. The stash would start at `$D100` or `$D200` to leave room for a game that needs another shape.

How it would work:

- The first time the player enters the lobby, the program loads the packed lobby from its own file on the disk into the top of the overlay space. It then copies the packed bytes into the stash.
- Each later entry copies the stash back to the top of the overlay space and unpacks it in place with the unpacker that the overlays use (`unpack.inc`).
- The copy into and out of the RAM under the I/O is the same as `spr_load` does in `gfx.s`. It calls `ser_pause`, sets the interrupts off, sets `$01` to `$34`, copies, sets `$01` to `$35`, and calls `ser_resume`.
- The copy should take about 35 ms and the unpack 60 to 100 ms. A reload from a stock 1541 would take about 10 seconds. These figures are estimates and are not measured.

The lobby's 4,439 bytes would leave the resident program, which would then end near `$8663` in place of `$97BA`. The freed room can go to the resident program, to the overlay space or to both. Together with the slide above, the resident program could gain up to about 5.3 KB.

The catch is that the lobby would run from the overlay space, so it could not call another overlay and then return into itself. `lobby()` in `lobby.c` does this today for the new-game screen and the tutorial. It would have to return what to do next to the main loop. The main loop would load that screen and then enter the lobby again. The lobby's own data stays resident (630 bytes, mostly the list of games). The lists of tables and invitations already live in the `$C400` area and are read again after a table.

The table code cannot move this way, because the game overlays call it while they run.

## More room in the resident program

The resident program has 591 bytes free on the Apple IIe, 603 on the IIgs and 102 on the C64. The larger buffers live in low memory and the turn clock uses 16-bit numbers, which gave back room that the lobby's tags, rows, columns, wait and second part have since taken. These are the ways to get more, from the safest.

- **A smaller C stack.** The labs' stack watch (`test/README.md`) has seen at most 35 bytes of the C stack in use, in every game and screen. The Apple stack is 512 bytes and the C64's is 256. A 256 byte stack on the Apple machines would free another 256 bytes of low memory. On the IIe that is room for `m_tok` (128 bytes) and `g_names` (104 bytes).
- **A smaller reply buffer.** The reply buffer is 1,024 bytes. The reply reader hands out one line at a time, and the parlor may end a part after any line, so replies and events would work with 512 bytes. The help stops it. A help is read whole into the buffer and shown from there, up to four pages of 256 bytes on the Apple machines and 877 bytes on the C64, so a smaller buffer needs the help read a page at a time.
- **Library routines used in one place.** Grid Words alone uses `memcmp` (54 bytes), Dots and Boxes alone `strstr` (82 bytes) and Rummy Tile alone `memchr` (50 bytes). Each could be a few lines in the game, which would take them out of the resident program and put a little code in the overlay, which has room.
