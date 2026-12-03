/* ParlorNet's template machine: the constants the machine interface (core/machine.h) leaves to the machine.
   Copy src/template to src/<your machine> and set these for it. */
#ifndef MACHDEFS_H
#define MACHDEFS_H

/* 1: a serial line, with the console and the dialer (most machines); 0: only a network connection. */
#define MACHINE_SERIAL 1
/* MAXTAB: the most tables the lobby keeps, 43 bytes each in the LOBBY segment of the linker configuration with
   the invitations and the lobby's two line buffers (the linker stops if it does not fit). It is 24 when not set. */
/* Define MACHINE_LOWBSS to put the table's move tokens in a LOWBSS segment of the linker configuration, and
   MACHINE_LOW_LINES, MACHINE_LOW_GAMS, MACHINE_LOW_WORDS, MACHINE_LOW_NAMES and MACHINE_LOW_TB for more
   buffers (core/machine.h says which and how big), if its program's own space runs short. */

#define MACHINE_NAME "this computer"    /* "This game is not on this computer yet." */
#define MACHINE_LABEL "Computer"       /* the computer, for its sign-in key (KEY NEW) */

/* The font's characters for the command key and a second one, and the key-legend marks. */
#define OA "\x7F"
#define CA "\x80"
#define K1 "\x01"
#define K3 "\x03"
#define K6 "\x06"

/* What kbd_get returns for these keys. */
#define K_LEFT  8
#define K_RIGHT 21
#define K_UP    11
#define K_DOWN  10
#define K_RET   13
#define K_ESC   27
#define K_TAB   9
#define K_DEL   127
#define K_BACK  28                      /* the second button of a joystick or a mouse */
#define KEY_RET K6 "Return"
#define KEY_ESC K3 "Esc"
#define COL_PX 8

/* Where overlays are loaded and run (template.cfg's OVL area). */
#define OVL_ADDR 0x9000

/* The table screen's frame, in lines of the graphics screen (192 lines here, as on the Apple IIe). */
#define GAME_TOP 9
#define MSG_Y 167
#define STATUS_Y 176
#define BUTTON_Y 184


#endif
