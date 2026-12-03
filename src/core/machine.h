/* ParlorNet: the machine interface. Everything the core (src/core) asks of a machine is declared here, and the
   core includes nothing else of a machine's. A machine's folder (src/apple2, src/c64, src/template) gives
   machdefs.h, with the constants below that differ from machine to machine, and implements the functions and
   variables in its own files, in C or assembly. PORTING.md describes the whole; src/template is a machine with
   every one of these stubbed, to start a port from.

   Timing: the core is single-threaded and polls. It calls kbd_get, tick_poll and ser_get in its loops and
   expects them to return at once; anything that must keep time (receiving bytes, the 60 Hz tick, a progress
   bar) is the machine's interrupt work. Memory: the core's code and data are linked by the machine's linker
   configuration (see Overlays and memory), and it needs about 32K for itself and 10K for the largest overlay.

   Notes on each group say what the Apple IIe and IIgs and the C64 do. */
#ifndef MACHINE_H
#define MACHINE_H

/* machdefs.h, from the machine's folder, defines:

   Capabilities
     MACHINE_SERIAL   1: the machine has a serial line, with the console (C on the start screen) and the
                      dialer; 0: it connects only through its network (the IIgs, through Marinetti).
     MACHINE_LOWBSS   defined: a table's move tokens and chat parts go in the LOWBSS segment (the IIgs, whose
                      program space is full; its low memory has no serial ring).
     MACHINE_LOW_LINES, MACHINE_LOW_GAMS, MACHINE_LOW_WORDS, MACHINE_LOW_NAMES, MACHINE_LOW_TB
                      defined: the line buffers q and r_text (256 bytes), the lobby's list of games (580), the
                      words of a dialog (128), the names at a table (104) and the line being typed (57) go in
                      the LOWBSS segment, low memory that is always in, when the program's own space is
                      short. The machine's linker configuration says how much LOWBSS has room for, and main
                      clears it as the start-up clears BSS.
     MACHINE_GRBSS    defined: the buffers of the command line, the dialogs and the status line go in the
                      GRBSS segment, memory that is theirs only while the graphics screen shows (the C64's
                      text screen).
     MACHINE_PHRASES  defined: the Chat screen lists the parlor's set phrases when chat is limited to them
                      (a machine with no room in its program for the code leaves it out; /phrases works anyway).
   Names and key legends
     MACHINE_NAME     "the Apple IIe", "the Apple IIgs", "the C64": in "This game is not on ... yet."
     OA, CA           the font's characters for the command key ("\x7F") and a second one ("\x80"). Every
                      screen that names the command key shows OA, the key's symbol, and the letter after it.
     K1, K3, K6       in a key legend on the graphics screen, the next 1, 3 or 6 characters are a key, drawn
                      in the keys' color or in bold.
   Key codes (kbd_get)
     K_LEFT 8, K_RIGHT 21, K_UP 11, K_DOWN 10, K_RET 13, K_ESC 27, K_TAB 9, K_DEL 127, on every machine so far,
     and K_BACK 28 for the second button of a joystick or a mouse, which cancels as Esc does but never
     leaves a table.
     KEY_RET, KEY_ESC  the Return and Esc keys' names in a sentence on the graphics screen, with their key
                      marks: "Return" and "Esc" on the Apple IIe, "RETURN" and "RUN/STOP" on the C64.
     COL_PX           a text column's width in pixels (7 on the Apple IIe, 8 on the C64), for ui_box.
   The table screen's frame, in lines of the graphics screen
     GAME_TOP         the game's area starts here, below the title row.
     MSG_Y            the message line (the bot's greeting, chat, a game's messages).
     STATUS_Y         the status line.
     BUTTON_Y         the row of buttons (Lobby, Resign, Chat, Keys).
   Overlays
     OVL_ADDR         where an overlay is loaded and runs ($D000 in the Apple's language card, $9900 on the
                      C64). */
#include "machdefs.h"

/* Around a variable that goes in LOWBSS: LOWBSS_BEGIN before it and LOWBSS_END after it. */
#define LOWBSS_BEGIN _Pragma("bss-name (push, \"LOWBSS\")")
#define LOWBSS_END _Pragma("bss-name (pop)")

/* ---------------------------------------------------------------------------------------------------
   The link: the serial line, or a network connection behind the same calls. */

/* The next byte from the line, or -1 when none has come. Called in tight loops (the reply reader, the
   console), so it only looks at a ring the machine fills by interrupt: the Super Serial Card's 6551 on the
   Apple IIe (or polled when its interrupt is off), CIA 2's NMI on the C64's user port, the SwiftLink's 6551. */
int ser_get(void);
/* Send a byte. May wait while the machine's send buffer is full; returns as soon as the byte is queued. */
void __fastcall__ ser_put(unsigned char c);
/* Forget what has come in and not been read (before a request, after a modem's echo). */
void ser_drop(void);
/* Open the line as the settings say (after start-up and after the settings screen). */
void serial_open(void);
/* The line as the start screen and console describe it: "9600 8N1", "2400 user port". */
const char *line_desc(void);

/* The reply reader (net.c): read a page of a reply, lines from ser_get into sr_buf, at most sr_max bytes,
   each ended by a 0, until a final line (OK, ERROR, ASK, or a modem's NO CARRIER) or the MORE that ends a
   part has ended, or with sr_any any line, or until sr_ticks ticks pass with no byte (sr_gap ticks once part of
   the page has come). A TAB is kept. Returns the bytes stored; sr_final is the last line's first letter (O, E,
   A, N, or M for MORE) or 0. It must keep up with the line at its full speed, so on the 6502 machines it is
   assembly shared by both (src/common/6502/reply.inc, which each sys.s includes); a machine on another
   processor writes its own. */
unsigned int ser_reply(void);
extern char *sr_buf;
extern unsigned int sr_max, sr_ticks;
extern unsigned int sr_gap;             /* ticks without a byte that end a reply once part of it has come */
extern unsigned char sr_any, sr_final;

/* A network connection (the Apple's Uthernet II, the IIgs's Marinetti; none on the C64 yet). While eth_on is
   1 the machine's ser_get, ser_put and ser_drop go to it, so nothing above them changes. cfg_conn is the
   setting that chooses it (0 the serial line, 1 the network) on a machine with both; with MACHINE_SERIAL 0
   the network is always used. eth_connect (the machine's signin_net.c, in the sign-in overlay) looks up the
   parlor and connects: 1 when connected, 0 with the reason in q (net.h). eth_close ends the connection. */
extern unsigned char eth_on;
extern unsigned char cfg_conn;
unsigned char eth_connect(void);
void eth_close(void);

/* ---------------------------------------------------------------------------------------------------
   Input */

/* A key, or 0 when none is waiting: ASCII, with the K_ codes above for the arrows, Return, Esc, Tab and
   Delete. The C64 reads its keyboard 60 times a second into a queue; the Apple IIe reads its keyboard latch. */
unsigned char kbd_get(void);
/* For the last key from kbd_get: bit 0 set when the command key (Open-Apple, the Commodore key) was held,
   bit 1 for a second one (Closed-Apple). */
unsigned char kbd_mods(void);

/* ---------------------------------------------------------------------------------------------------
   The text screen: 40 columns by 24 rows, for the console, the sign-in and the dialer. */

void txt_mode(void);                    /* show the text screen */
void gr_mode(void);                     /* show the graphics screen */
void txt_clear(void);                   /* clear rows txt_top to txt_bot - 1, the cursor to the top */
void __fastcall__ txt_goto(unsigned char x, unsigned char y);
/* A character at the cursor: printable ASCII, OA and CA, 13 (a new line, scrolling the window at its foot),
   8 (back a column). Inverse while txt_inv is 1. */
void __fastcall__ txt_putc(char c);
void __fastcall__ txt_puts(const char *s);
void txt_clreol(void);                  /* clear from the cursor to the end of its row */
void __fastcall__ txt_clrrow(unsigned char row);
void __fastcall__ txt_cursor(unsigned char code);  /* show code at the cursor as the cursor (0: what was there) */
unsigned char txt_peek(void);           /* the character at the cursor */
extern unsigned char txt_x, txt_y, txt_inv, txt_top, txt_bot;
/* 1 when OA prints as one character on the text screen; 0 on an Apple IIe without MouseText, where it is
   "OA-" (three columns), which title_bar counts. */
extern unsigned char txt_mt;

/* ---------------------------------------------------------------------------------------------------
   Drawing: the graphics screen kit, for the lobby, the tables and the games' frame. Positions are text
   columns (0 to 39) and lines (0 to 191 or 199); a pixel position (ui_box) is in the machine's pixels.
   Text is in the program's 7 or 8 by 8 font. src/common/ui_targets.c has the variables, the targets and
   ui_wait_key for every machine, and src/common/ui_hgr.c ui_text, ui_textn, ui_box and ui_button_draw for a
   machine with the Apple's Hi-Res primitives (the Apple IIe and the C64); the machine writes the rest. */

/* Fills: a color on a color screen; F_GREY, F_LIGHT, F_DARK and F_HATCH are grays or dithers, which
   monochrome uses. */
enum { F_BLACK, F_WHITE, F_GREEN, F_VIOLET, F_ORANGE, F_BLUE, F_GREY, F_LIGHT, F_DARK, F_HATCH };

extern unsigned char mono;              /* 1: the monochrome look (D on the start screen, OA-D at a table) */

void __fastcall__ ui_fill(unsigned char f);                     /* the fill for ui_rect */
void __fastcall__ ui_ink(unsigned char fg, unsigned char bg);   /* text colors (fills) */
void ui_rect(unsigned char x, unsigned char y, unsigned char w, unsigned char h, unsigned char f);
void ui_text(unsigned char x, unsigned char y, const char *s);
void ui_textn(unsigned char x, unsigned char y, const char *s, unsigned char w); /* padded or cut to w */
void ui_box(unsigned int px, unsigned char y, unsigned int w, unsigned char h);  /* an outline, in pixels */
extern unsigned char hg_xor;            /* 1: ui_box flips the pixels it draws, so a second one takes it away */
extern unsigned char ui_unlit;          /* 1: buttons and the keys in text are drawn unlit (the command line) */
void ui_button(unsigned char x, unsigned char y, const char *s, unsigned char id);   /* and its grid of one cell */
void ui_button_draw(unsigned char x, unsigned char y, const char *s);  /* without a target */
void ui_cls(void);                     /* clear the screen and the targets */
void ui_status(const char *s);         /* the status line (STATUS_Y) */
void ui_msg(const char *s);            /* the message line (MSG_Y) */

/* Targets: what the pointer can rest on and click. Every target is a grid, and a button is a grid of one cell.
   A grid has its left edge in half columns (a half column is half a character's width: 3.5 pixels on the
   Apple IIe, 4 on the C64) and its top edge in lines, the width and height of one cell in the same units, its
   columns and rows (up to 15 each), and an id the screen chose (a button's own, or one for a board). The table
   holds MAXE of them. A grid with no columns is out of use. A click or a pointer on a grid says which cell: the
   column in t_c and the row in t_r, and the pointer's grid is entry t_cur of the table. The arrows (and a
   joystick) move the pointer from cell to cell, and at a grid's edge to the nearest other target that way;
   Return (or a button) clicks it. */
#define MAXE 32
extern unsigned char t_n, t_cur, t_c, t_r;
extern unsigned char t_x[MAXE], t_y[MAXE], t_w[MAXE], t_h[MAXE], t_rc[MAXE], t_id[MAXE];
extern unsigned char t_hx, t_hy;        /* the middle of the current cell (ui_where) */
void ui_targets_clear(void);
unsigned char ui_grid(unsigned char x, unsigned char y, unsigned char w, unsigned char h, unsigned char cols,
                      unsigned char rows, unsigned char id);   /* the entry, or 255 when the table is full */
unsigned char ui_target(unsigned char x, unsigned char y, unsigned char w, unsigned char h,
                        unsigned char id);                      /* a grid of one cell */
void ui_cols(unsigned char i, unsigned char n);   /* entry i's columns (0: out of use) */
unsigned char ui_find(unsigned char id);   /* the first entry with this id, or 255 */
/* (src/common/ui_targets.c) the entry with the point (half columns, lines) in a cell of it, the cell in
   t_c and t_r, or 255; the entry's current cell set (kept inside the grid) and its middle worked out; the cell
   in the direction of an arrow key (the entry, with its cell in t_c and t_r, or 255), for the machine's
   ui_poll. ui_tie 1 makes the later of two cells as near the nearest. */
unsigned char ui_hit(unsigned char hx, unsigned char y);
void ui_cell(unsigned char i, unsigned char c, unsigned char r);
void ui_where(void);
unsigned char __fastcall__ ui_nearest(unsigned char key);
extern unsigned char ui_tie;
/* Where the pointer is, as one number that changes when it moves to another cell or target (0xFFFF: on none). */
#define UI_AT() (t_cur < t_n ? (unsigned int)t_cur << 8 | t_r << 4 | t_c : 0xFFFF)
void __fastcall__ ui_point(unsigned char i);    /* move the pointer to the first cell of entry i */
void ui_point_cell(unsigned char i, unsigned char c, unsigned char r);   /* ... or to a cell of it */

/* The pointer: a drawn arrow on the Apple IIe, a sprite on the C64. Hide it before drawing under it, show it
   after (on the C64 these do little, since a sprite is not in the bitmap). */
void ui_hide(void);
void ui_show(void);

/* Input on the graphics screen: a key (the arrows move the pointer and are not returned), U_CLICK when a
   target is clicked (ui_clicked is its id, t_c and t_r its cell), or 0 when nothing happened. A key with the
   command key comes with U_OA set (U_OA | key). ui_poll also keeps the pointer and the time signed in
   (clk_show) up to date. */
#define U_CLICK 0xFF
#define U_OA    0x80
extern unsigned char ui_clicked;
/* 0: Return and Space click the target under the pointer; 1: Return is a key for the screen, not a click;
   2: the arrows, Return and Space are all keys for the screen (a page of text), and only a pointer clicks. */
extern unsigned char ui_retkey;
unsigned char ui_poll(void);
/* The mouse (the AppleMouse II card, the C64's 1351 when the settings say so): found at start-up by the
   machine itself; ui_hasmouse is 1 when there is one. */
void ui_mouse_init(void);
extern unsigned char ui_hasmouse;

/* Line editing at (x, y), w characters wide, into buf (at most max characters; shown as * when secret).
   Returns 1 on Return, 0 on Esc. */
unsigned char ui_input(unsigned char x, unsigned char y, unsigned char w, char *buf, unsigned char max,
                       unsigned char secret);

void ui_wait_key(void);                 /* until a key */

/* ---------------------------------------------------------------------------------------------------
   The games' drawing. Each game's rules are in src/core/games/NAME.c, which reads the view's lines into its
   own static variables and #includes "draw/NAME.c" from the machine's folder: the drawing is compiled into the
   same file, sees those variables, and goes into the game's overlay. A draw file provides the static
   functions the rules file names in its first comment (NAME_draw always, which draws the table, everything
   when g_full is 1 and otherwise only what changed; and for some games a few more, such as Backgammon's
   mark or Cannon Fire's cf_event), and makes the grids with the ids that comment gives, so that the
   lab's plans and the orchestrator click the same grids and cells on every machine. It may use everything declared here,
   game.h's g_ variables and functions (the seats, whose turn, the legal moves m_tok and m_has), and its
   machine's own drawing code and pictures. It draws only in the game's area (GAME_TOP to MSG_Y) and the
   players' panels there. */

/* ---------------------------------------------------------------------------------------------------
   Storage and settings. The core keeps no files and has no calls here: the machine's setup overlay (setup.c)
   shows the settings, and reads and writes them (PARLOR.CFG under ProDOS, GS/OS and on the C64's disk) with
   a version byte first; a file of another version or size is left alone and the settings start as they
   always do. The settings the core itself keeps (cfg_echo, cfg_title, and the dialer's cfg_init, cfg_number
   and cfg_pulse) are in app.h, and the setup overlay reads and writes them with the machine's own. */

/* ---------------------------------------------------------------------------------------------------
   Overlays and memory. The sign-in (0), each game (1 to 10, in the catalog's order, games.c), the settings
   and start screen (OVL_SETUP) and the title screen (OVL_SPLASH) are overlays, loaded one at a time at
   OVL_ADDR (ovl.h has their headers). ovl_load returns 1 when the overlay is in memory (at once when it is
   already); 0 when it is not on the disk (a game not made for this machine). It may show a progress bar while
   it loads ("Loading Reversi..." and a bar on the C64's bottom row, from its IRQ), asks for the disk if it is
   not in the drive, and keeps the serial line's bytes safe meanwhile (the C64 holds the line with RTS while
   the KERNAL reads). The Apple IIe reads the self-booting disk's sectors itself or PARLOR.DAT under ProDOS;
   the C64 loads PN.<NAME> files through the KERNAL and unpacks them. */
unsigned char __fastcall__ ovl_load(unsigned char k);
/* Help k (0 the lobby, 1 to 10 the games in the catalog's order, 11 the tutorial; tools/help.py makes them)
   into memory from page page, which the reply buffer gives (net_rbuf): its lines, each ended by a 0, and a
   4 after the last. 1 when it is there. The Apple IIe reads it from the overlay OVL_HELP, the C64 from the
   file PN.HELPk. */
unsigned char __fastcall__ ovl_help(unsigned char k, unsigned char page);

/* Whether the line has been greeted (so the sign-in skips the opening and greeting), whether the player is
   signed in (from the end of the sign-in until signing out or the connection's end: the time signed in shows
   only then), and what the sign-in should say on its way in: 1 that the player signed out, 2 that the line
   was lost. */
extern unsigned char connected;
extern unsigned char signed_in;
extern unsigned char signin_note;

/* ---------------------------------------------------------------------------------------------------
   The progress bar. No call: a machine whose disk is slow shows the progress of a load itself, inside
   ovl_load and its start-up, as the C64 does from its interrupt (disk.s) while the KERNAL loads. The core
   says "Loading the game..." on the status line before a game's overlay is loaded. */

/* ---------------------------------------------------------------------------------------------------
   The clock. ticks counts 60 a second on every machine, from the 60 Hz interrupt (the C64's raster
   interrupt, with one more each fifth frame on PAL; the Apple IIe's VBL, or its own count, where tick_poll
   keeps it). The core calls tick_poll in its wait loops. */
extern unsigned int ticks;
void tick_poll(void);

/* The time signed in, from 0 when sign-in completes, shown in whole minutes: the seconds the parlor gave (TIME,
   asked by clk_sync about every 32 seconds), counted on between by the ticks. TIME's secs more than 30 seconds
   over the program's own count are not taken. On the 6502 machines this is assembly shared by both
   (src/common/6502/clock.inc and clockvars.inc). */
extern unsigned char clk_t[3];          /* seconds */
extern unsigned char clk_sub;           /* ticks left in this second */
extern unsigned char clk_shown;         /* clk_min when last shown; 255 to show it again */
void __fastcall__ clk_set(const char *secs);   /* from decimal seconds */
unsigned char clk_min(void);            /* the minutes within the hour, which change once a minute */
const char *clk_text(void);             /* whole minutes ("5m", "1h 5m"), right-aligned in 8 characters (clk_buf) */
extern char clk_buf[9];
void clk_sync(void);                    /* TIME, when 32 seconds have turned over */
extern unsigned char clk_tim_off, clk_tim_at;
void clk_show(void);                    /* at the right end of the graphics title row, when it changed */

/* ---------------------------------------------------------------------------------------------------
   Start-up and shutdown */

/* Everything the machine needs before the title screen: its memory and interrupts, the screen, the settings
   kept on its disk (through the setup overlay), the mouse and the line (serial_open). */
void sys_init(void);
/* Quit from the start screen (Commodore-Q, Open-Apple-Q): back to ProDOS or the Finder, or the C64 started
   afresh. Does not return. */
void sys_quit(void);

#endif
