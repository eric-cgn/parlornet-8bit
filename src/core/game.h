/* ParlorNet: the table screen (table.c) and what each game gives it. */
#ifndef GAME_H
#define GAME_H

/* A game: the lines of a board that it reads and how it draws and plays. */
struct game {
    const char *type;                   /* "reversi" */
    const char *name;                   /* "Reversi" */
    void (*begin)(void);                /* a board is coming: forget the last one's lines */
    void (*line)(void);                 /* one line of a board's body or of the static data, in w[] and wn
                                           (net.h), as it comes: what the game keeps it copies, since the line is
                                           gone when the next one comes */
    void (*draw)(void);                 /* draw the table; everything when g_full */
    void (*click)(unsigned char id);    /* a grid of the game's was clicked (its id; the cell is in t_c and t_r) */
    unsigned char (*key)(unsigned char k);  /* a key; 1 if the game took it */
    unsigned char no_m;                 /* 1: the board is asked for without its M lines (too many) */
    void (*event)(void);                /* an EVENT line of one of the game's kinds (below), in w[] (w[3] its
                                           kind), before the board that follows it is drawn; or 0 */
    /* The pointer rests on a grid (255: none; the cell is in t_c and t_r) on the player's turn: the second
       sentence of the sentence line, what Return does there and the shortcuts that apply, with g_message; or 0. */
    void (*hover)(unsigned char id);
    /* An offer waiting for the player's answer (a double, a draw offer, an offer to resign), or 0. With 0,
       whether one waits: its dialog's words in dlg_words (frame.h) and the dialog's flags (D_OFFER, and
       D_FIRST to start on Accept), or 0 for none. With 1 or 2, the answer: Accept or Decline. */
    unsigned char (*offer)(unsigned char answer);
    /* The first sentence of the sentence line when the game has its own ("Take your shot.", "You must
       jump."), or 0 for the table's ("Your turn.", "Waiting for ann."); or 0 for none. */
    const char *(*say)(void);
    /* The game's empty board, made ready for draw, which a table shows while it waits for players (the
       parlor has no view of a game that has not begun); or 0 when begin leaves it empty. */
    void (*empty)(void);
    /* The event kinds (RP_xxx of names.txt, ended by 0) that event takes, or 0 for none. */
    const unsigned char *kinds;
};

/* The kind of the event that the game's event is called for (RP_xxx of names.txt), and w[] the line. */
extern unsigned char ev_kind;

/* The table, as the last board and the lobby list say. */
extern unsigned int g_table;
extern signed char g_seat;              /* my seat, or -1 when watching */
extern unsigned char g_seats;           /* seats at the table */
extern char g_names[8][13];
extern signed char g_turn;              /* W: whose move, -1 when over */
extern unsigned char g_over;
extern unsigned char g_full;            /* draw everything */
extern unsigned char g_started;
extern unsigned char g_myturn;
extern char g_status[42];
extern char g_rules[13];
extern int g_score[8];                  /* T lines */
extern unsigned char g_bot;             /* bit per seat held by the bot */

/* Moves from the board's M lines, each a string as the parlor sent it: the tokens of a move with a TAB between
   them, as g_move takes one. m_has compares a whole move. */
#define MAXM 64
extern unsigned char m_n;
extern char *m_tok[MAXM];
unsigned char __fastcall__ m_has(const char *tok);

/* Play: send MOVE with a move. The events and the board that follow come with the reply, and the result is 1
   if the parlor accepted the move. A move is one string with a TAB between its tokens, which is how the request
   has them as fields: "e6" is one token and "FIRE\t45\t70" is three. The game that builds the move puts the TABs
   in. The request takes the string as it is and changes nothing in it, so a token must not hold a TAB, and only
   text the program made itself goes into a move, never text the player typed. */
unsigned char __fastcall__ g_move(const char *move);
unsigned char __fastcall__ g_chk(const char *move);     /* CHECK a move built the same way; the OK text in g_chkinfo */
extern char g_chkinfo[42];
unsigned char g_end(void);
unsigned char g_undo(void);
void __fastcall__ g_cmd(const char *line);  /* a command line run as if typed, such as "/pass" */
extern unsigned char g_reply_more;      /* the last MOVE said OK more (staged) */
extern unsigned char g_reply_done;      /* ... OK done */

/* The screen's frame, from the machine (machdefs.h): a title line at the top, then the game's area (from
   line GAME_TOP), a message line (MSG_Y), the status line (STATUS_Y) and the buttons (BUTTON_Y). */
void g_message(const char *s);          /* until the next key; "" for the second sentence (hover) */
/* The other player's move in a sentence, made by the game's event as it comes ("ann placed a disc on d3
   and flipped 2."): g_who(seat) starts it with the player's name and returns it to add to. */
extern char g_last[48];
char *__fastcall__ g_who(unsigned char seat);
void g_redraw(void);                    /* clear the screen and draw it all again */
void __fastcall__ g_help(unsigned char k);  /* help k (machine.h, ovl_help) as pages over the screen */
void g_title(void);
const char *__fastcall__ g_name(unsigned char seat);   /* the seat's player, or "open seat" */

/* Ids of the frame's buttons; games use ids below 200. */
#define B_LOBBY 250
#define B_RESIGN 249
#define B_CHAT 248
#define B_HELP 247

#endif
