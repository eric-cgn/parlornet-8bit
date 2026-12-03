/* ParlorNet on the Apple IIe and IIgs: the constants the machine interface (core/machine.h) leaves to the
   machine. The IIgs program is this machine built with IIGS defined. */
#ifndef MACHDEFS_H
#define MACHDEFS_H


#ifdef IIGS
#define MACHINE_SERIAL 0                /* Marinetti only: no console, no dialer */
#define MACHINE_LOWBSS                  /* the move tokens and chat parts in low memory (parlorgs.cfg) */
#define MACHINE_LOW_NAMES               /* the names at the table too */
#else
#define MACHINE_SERIAL 1                /* the Super Serial Card (or the Uthernet II) */
#define MACHINE_LOW_TB                  /* the line being typed in low memory (parlor.cfg) */
#endif
#define MACHINE_LOW_LINES               /* the line buffers, the lobby's list of games and a dialog's */
#define MACHINE_LOW_GAMS                /* words in low memory, which the program's own space has no room for */
#define MACHINE_LOW_WORDS

#define MACHINE_PHRASES                 /* the Chat screen lists the set phrases */
#define MAXTAB 29                       /* the tables the lobby keeps: what fits in LOBBY's $0600 bytes (parlor.cfg) */

#ifdef IIGS
#define MACHINE_NAME "the Apple IIgs"
#define MACHINE_LABEL "Apple IIgs"     /* the computer, for its sign-in key (KEY NEW) */
#else
#define MACHINE_NAME "the Apple IIe"
#define MACHINE_LABEL "Apple IIe"
#endif

/* The Open-Apple and Closed-Apple keys in text: MouseText's apples on an enhanced IIe, a IIc or a IIgs
   (txt_mt), "OA-" and "CA-" on an older IIe (txt_putc); the Hi-Res font has them on every machine. */
#define OA "\x7F"
#define CA "\x80"
/* Key legends on the Hi-Res screen: the next 1, 3 or 6 characters are a key, drawn in bold in monochrome
   (as the Open-Apple glyph and the character after it are). K1 "D" done, K3 "Esc", K6 "Return". */
#define K1 "\x01"
#define K3 "\x03"
#define K6 "\x06"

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
#define COL_PX 7

/* Where overlays are loaded (ovl.h): the language card's RAM, up to OVL_TOP. */
#define OVL_ADDR 0xD000
#define OVL_TOP 0xFF00

/* The table screen's frame (game.h): a title line at the top, then the game's area (lines 9 to 166), a
   message line (167), the status line (176) and the buttons (184). */
#define GAME_TOP 9
#define MSG_Y 167
#define STATUS_Y 176
#define BUTTON_Y 184


#endif
