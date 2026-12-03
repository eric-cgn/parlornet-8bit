/* ParlorNet on the Commodore 64: the constants the machine interface (core/machine.h) leaves to the machine. */
#ifndef MACHDEFS_H
#define MACHDEFS_H

#define MACHINE_SERIAL 1                /* the user port or a SwiftLink: the console and the dialer */
#define MACHINE_GRBSS                   /* frame.c's buffers in the text screen while the bitmap shows */
#define MACHINE_LOW_LINES               /* the line buffers in low memory (parlor.cfg) */
#define RBUF 1024                       /* the reply buffer (net.h), from $0800 */
#define MACHINE_PHRASES                 /* the Chat screen lists the set phrases */
#define MAXTAB 28                       /* the tables the lobby keeps: what fits in LOBBY's $05E0 bytes (parlor.cfg) */

/* The Commodore key, which stands for commands as Open-Apple does on the Apple IIe: OA, wherever a screen
   names it, is the font's Commodore logo (C=), on the text screen and the bitmap alike. */
#define OA "\x7F"
#define CA "\x80"
#define MACHINE_NAME "the C64"
#define MACHINE_LABEL "Commodore 64"   /* the computer, for its sign-in key (KEY NEW) */
/* Key legends on the bitmap: the next 1, 3 or 6 characters are a key, drawn in the keys' color. */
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
#define K8 "\x08"
#define KEY_RET K6 "RETURN"
#define KEY_ESC K8 "RUN/STOP"
#define COL_PX 8

/* Where overlays are loaded (ovl.h). build.sh sets it (C64_OVL) for the linker too. */
#ifndef OVL_ADDR
#define OVL_ADDR 0x9420
#endif

/* The table screen's frame (game.h), on whole rows of 8 lines: the title on row 0, the game on rows 1 to
   21, the message line on row 22, the status line on row 23 and the buttons on row 24. */
#define GAME_TOP 8
#define MSG_Y 176
#define STATUS_Y 184
#define BUTTON_Y 192


#endif
