/* ParlorNet: a table. The table is read with EVENTS, which brings the events after the program's own number
   n and, as the newest BOARD's body, the board that the game draws. A move is sent with MOVE and a read word,
   so the reply carries the events and the board that follow it, and the screen shows only what the server
   confirms. While it is another player's move, EVENTS asks every few seconds what has happened. The
   numbers of the events run on without a gap, so a reply that breaks them has lost a line and is read again. */
#include <string.h>
#include "machine.h"
#include "net.h"
#include "app.h"
#include "game.h"
#include "games.h"
#include "ovl.h"
#include "frame.h"

unsigned int g_table;
signed char g_seat;
unsigned char g_seats;
#ifdef MACHINE_LOW_NAMES
LOWBSS_BEGIN
#endif
char g_names[8][13];
#ifdef MACHINE_LOW_NAMES
LOWBSS_END
#endif
signed char g_turn;
unsigned char g_over, g_full, g_started, g_myturn;
char g_status[42];
char g_rules[13];
int g_score[8];
unsigned char g_bot;
unsigned char m_n;
#ifdef MACHINE_LOWBSS
/* On the IIgs, which has no serial ring, its place in low memory (parlorgs.cfg) keeps these; the program's
   own space is full. */
#pragma bss-name (push, "LOWBSS")
#endif
char *m_tok[MAXM];
static char part[42];
#ifdef MACHINE_LOWBSS
#pragma bss-name (pop)
#endif
char g_chkinfo[42];
#ifdef MACHINE_LOW_WORDS
LOWBSS_BEGIN
#endif
char dlg_words[128];
#ifdef MACHINE_LOW_WORDS
LOWBSS_END
#endif
char g_last[48];

char *__fastcall__ g_who(unsigned char seat)
{
    strcpy(g_last, g_name(seat));
    return g_last;
}
unsigned char g_reply_more, g_reply_done;

/* The move tokens' text and the chat, in the language card's RAM above the overlays (TABLE in parlor.cfg). */
#pragma bss-name (push, "TABLE")
static char mbuf[640];
/* Chat: the last CHAT_N lines said at the table ("name: text"), oldest first. */
#define CHAT_N 12
#define CHAT_W 72
static char chat_l[CHAT_N][CHAT_W];
#pragma bss-name (pop)
static unsigned int mused;
/* The message line shows chat (chat_on): line chat_tk, and a line longer than the screen goes on over the
   status line (msg_line). New lines step past on it (chat_run), one every 3 seconds, until a key or a
   click; the newest then stays. ev_n is the number of the last event read, where the next request
   starts. */
static unsigned char chat_n, chat_on, chat_run, chat_tk, in_view;
static unsigned char board_in;          /* a board came with the events just read */
unsigned char ev_kind;                  /* the kind of the event the game's event handler is given (RP_xxx) */
static unsigned char ev_mode;           /* what is asked for (ev_kinds) */
static unsigned int chat_at, ev_n;
static const struct game *G;
static unsigned char clk_seat, have_clk;
static unsigned int clk_at;
static char gtype[16];
static unsigned int hover_at = 0xFFFF;
static unsigned char g_ovl;             /* the game's overlay, which is its help's number too */
static unsigned char fresh;             /* a view has come since the offers were looked at */
static unsigned char offer_away;        /* an offer's dialog was put away unanswered (Esc) */

unsigned char __fastcall__ m_has(const char *tok)
{
    unsigned char i;
    for (i = 0; i < m_n; ++i)
        if (strcmp(m_tok[i], tok) == 0)
            return 1;
    return 0;
}

const char *__fastcall__ g_name(unsigned char seat)
{
    if (seat < 8 && g_names[seat][0] && g_names[seat][0] != '-')
        return g_names[seat];
    return "open seat";
}

/* The first line of s that fits the screen, cut at a space, into part; returns the rest ("" for none). */
static const char *__fastcall__ cut40(const char *s)
{
    unsigned char c = 40;
    if (strlen(s) <= 40)
        c = strlen(s);
    else {
        while (c && s[c] != ' ')
            --c;
        if (!c)
            c = 40;
    }
    memcpy(part, s, c);
    part[c] = 0;
    s += c;
    if (*s == ' ')
        ++s;
    return s;
}

static unsigned char st_dirty;          /* something else is on the status line until the next key */
static void show_status(void);

/* Text on the message line. A text longer than the screen goes on over the status line, cut at a space,
   until the next key; whatever was over the status line before goes away first. */
static void __fastcall__ msg_line(const char *s)
{
    if (st_dirty) {
        st_dirty = 0;
        show_status();
    }
    s = cut40(s);
    ui_msg(part);
    if (*s) {
        ui_status(s);
        st_dirty = 1;
    }
}

static void chat_show(void)
{
    if (chat_on)
        msg_line(chat_l[chat_tk]);
}

/* A message; with nothing to say, the line shows the last thing said. */
/* A message on the message line, kept there until the next key or click; with nothing to say, the
   second sentence of the sentence line (hint). */
static unsigned char g_hold;
static void hint(void);
void g_message(const char *s)
{
    chat_run = 0;
    chat_on = 0;
    if (!*s) {
        hint();
        return;
    }
    msg_line(s);
    g_hold = 1;
}

/* The second sentence: what Return does on the target under the pointer and which keys apply now, which
   the game says on its turn (hover), and otherwise the table's own. */
static void hint(void)
{
    if (G && G->hover && g_myturn && !offer_away)
        G->hover(t_cur < t_n ? t_id[t_cur] : 255);
    else
        msg_line(offer_away ? "Press " KEY_RET " to answer." : g_over ? "Press " KEY_ESC " to go back to the lobby."
               : !g_started && g_seat >= 0 ? "Type /invite bot to play the bot."  /* (your own table, waiting) */
               : "Press " OA "T to chat, or ? for help.");
    g_hold = 0;
}

/* The next line of new chat on the message line, or the last once more (an answer may have been over it). */
static void chat_step(void)
{
    if (chat_tk + 1 < chat_n)
        ++chat_tk;
    else
        chat_run = 0;
    chat_at = ticks;
    chat_show();
}

/* The table's line in LIST: the names in its seats. Only that line is asked for (table=), and the reply
   stops once it has come. */
static void name_line(void)
{
    unsigned char s;
    char *p;
    words(r_text);
    if (wn < 7 || !is_rp(w[0], RP_TABLE) || num(w[1]) != g_table)
        return;
    r_stop = 1;
    strncpy(g_rules, w[3], 12);
    strncpy(gtype, w[2], 15);
    p = strchr(w[4], '/');
    g_seats = p ? num(p + 1) : 2;
    if (g_seats > 8)
        g_seats = 8;
    memset(g_names, 0, sizeof g_names);
    s = 0;
    p = w[6];
    while (*p && s < 8) {
        char *e = strchr(p, ',');
        if (e)
            *e = 0;
        strncpy(g_names[s], p, 12);
        if (strcmp(p, me) == 0)
            g_seat = s;
        ++s;
        if (!e)
            break;
        p = e + 1;
    }
}

static void load_names(void)
{
    q_req(RQ_LIST);
    q_add("table=");
    q_cat(utoa10(g_table));
    r_each = name_line;
    net_req();
}

static void poll_events(void);

static void __fastcall__ put(const char *s);
static void __fastcall__ putn(unsigned int n);

/* The turn clock. The parlor sends the seconds a turn has left, and the program keeps them as minutes in 16
   bits and seconds in a byte, so that none of its sums needs 32 bits. That holds 45 days (65,535 minutes).
   The parlor's time per turn is 5 days at most unless the operator sets games.turn_max_days higher, and
   that setting goes up to 30 days. A longer time is held at 65,535 minutes and 59 seconds, so it never wraps.
   test/test_clock.py compiles this part (up to the line that ends it) and checks the sums. */
static unsigned int turn_min;
static unsigned char turn_sec;
static unsigned int left_min;
static unsigned char left_sec;

/* The seconds the parlor sent, as the digits of a number of any length. */
static void clk_parse(const char *s)
{
    static unsigned int cs;
    turn_min = turn_sec = 0;
    for (; *s >= '0' && *s <= '9'; ++s) {
        if (turn_min > 6552) {
            turn_min = 65535;
            turn_sec = 59;
            break;
        }
        cs = turn_sec * 10 + (*s - '0');         /* (the seconds so far, times ten, and a digit) */
        turn_sec = cs % 60;
        turn_min = turn_min * 10 + cs / 60;
    }
}

/* The time left on the clock now, in left_min minutes and left_sec seconds, when gone seconds have passed
   since the parlor sent it. Returns 0 when none is left. */
static unsigned char clk_left(unsigned int gone)
{
    unsigned int gm = gone / 60;
    unsigned char gs = gone % 60;
    left_sec = turn_sec;
    if (left_sec < gs) {
        left_sec += 60;
        ++gm;
    }
    left_sec -= gs;
    if (turn_min >= gm)
        left_min = turn_min - gm;
    else
        left_min = left_sec = 0;
    return left_min || left_sec;
}

/* The time left (clk_left) in words: "0:45" in the last minute, then minutes, hours and minutes, or days and hours. */
static void clk_left_text(void)
{
    if (!left_min) {
        put(left_sec < 10 ? "0:0" : "0:");
        putn(left_sec);
    } else if (left_min >= 1440) {
        putn(left_min / 1440);
        put("d ");
        putn(left_min / 60 % 24);
        put("h");
    } else if (left_min >= 60) {
        putn(left_min / 60);
        put("h ");
        putn(left_min % 60);
        put("m");
    } else {
        putn(left_min);
        put("m");
    }
}
/* end of the turn clock */

/* A line of a body: of the static data (RULES) or of the board (BOARD). The game reads what it draws from. */
static void body_line(void)
{
    static unsigned char n;
    static char *l;
    l = r_text;
    if (l[0] == 'S' && l[1] == 9) {
        strncpy(g_status, l + 2, 40);
        g_status[40] = 0;
        return;
    }
    if (l[0] == 'M' && l[1] == 9) {
        n = strlen(l + 2);
        if (m_n < MAXM && mused + n + 1 <= sizeof mbuf) {
            m_tok[m_n++] = mbuf + mused;
            strcpy(mbuf + mused, l + 2);        /* (as it came: the tokens of a move apart by a TAB) */
            mused += n + 1;
        }
        return;
    }
    words(l);
    if (!wn)
        return;
    n = rp_find(w[0]);
    if (w[0][0] == 'W' && !w[0][1] && wn > 1) {
        g_started = 1;
        g_turn = (w[1][0] == '-') ? -1 : (signed char)num(w[1]);
    } else if (n == RP_CLK && wn > 2) {
        g_started = 1;
        have_clk = 1;
        clk_seat = num(w[1]);
        clk_parse(w[2]);
        clk_at = ticks;
    } else if (n == RP_BOT) {
        for (n = 1; n < wn; ++n)
            g_bot |= 1 << num(w[n]);
    } else if (w[0][0] == 'T' && !w[0][1] && wn > 2) {
        n = num(w[1]);
        if (n < 8)
            g_score[n] = snum(w[2]);
    }
    if (G)
        G->line();
}

/* The status line: the first sentence of the sentence line (docs/design.md), whose turn it is in the
   shared words, then the clock: "Your turn. You have 4m left." or "Waiting for ann. ann has 2m left." */
static unsigned int st_at;              /* (ticks when it was drawn, to count the last minute down) */
#ifdef MACHINE_GRBSS
#pragma bss-name (push, "GRBSS")
#endif
static char sb[80];                     /* the status line being made */
static char ov[42];                     /* (show_status's copy of the parlor's words at the game's end) */
#ifdef MACHINE_GRBSS
#pragma bss-name (pop)
#endif

static void __fastcall__ put(const char *s)
{
    strcat(sb, s);
}

static void __fastcall__ putn(unsigned int n)
{
    put(utoa10(n));
}

static void show_status(void)
{
    char *p;
    if (st_dirty)                       /* (until the next key: the end of a long message is there) */
        return;
    sb[0] = 0;
    if (offer_away) {
        /* the offer's first sentence (the dialog's words), the message line saying how to answer */
        strncpy(sb, dlg_words, 40);
        sb[40] = 0;
        if ((p = strchr(sb, '.')) != 0)
            p[1] = 0;
    } else if (!g_started)
        put("Waiting for a second player.");
    else if (g_over) {
        /* "Game over: win 1 37-27", "Game over: ann resigned": the parlor's words, in a sentence */
        put("Game over.");
        strncpy(ov, g_status + 11, 39);     /* (after "Game over: ") */
        w_sep = ' ';
        words(ov);
        w_sep = 9;
        if (wn > 1 && is(w[0], "win")) {
            put(" ");
            put(g_name(num(w[1])));
            put(" won.");
        } else if (wn && (is(w[0], "draw") || is(w[0], "a")))
            put(" It's a draw.");
        else if (wn > 1 && is(w[1], "resigned")) {
            put(" ");
            put(w[0]);
            put(" resigned.");
        }
    } else if (g_seat < 0) {
        put("You are watching ");
        put(g_name(0));
        put(" and ");
        put(g_name(1));
        put(".");
    } else if (G && G->say && (p = (char *)G->say()) != 0)
        put(p);
    else if (g_myturn)
        put("Your turn.");
    else if (g_turn >= 0) {
        put("Waiting for ");
        put(g_name(g_turn));
        put(".");
    }
    if (have_clk && !g_over && g_started && clk_left((ticks - clk_at) / 60)) {
        if (clk_seat == (unsigned char)g_seat)
            put(" You have ");
        else {
            put(" ");
            put(g_name(clk_seat));
            put(" has ");
        }
        clk_left_text();
        put(" left.");
    }
    st_at = ticks;
    ui_status(sb);
}

/* (the title is made in part, which cut40 uses for one line at a time) */
void g_title(void)
{
    unsigned char s;
    ui_ink(F_BLACK, F_WHITE);
    strcpy(part, G ? G->name : (const char *)gtype);
    strcat(part, " ");
    strcat(part, utoa10(g_table));
    strcat(part, ":");
    for (s = 0; s < g_seats && strlen(part) < 26; ++s) {   /* (part: 25, " v " and 12 at most) */
        strcat(part, s ? " v " : " ");
        strncat(part, g_name(s), 40 - strlen(part));     /* names of 12 at 3 or 4 seats would overrun part */
    }
    part[32] = 0;                          /* then the time signed in (clk_show) */
    ui_textn(0, 0, part, 40);
    ui_ink(F_WHITE, F_BLACK);
}

/* Chat, Help, Resign and Lobby, in that order, Resign only while the player plays. */
static void frame_buttons(void)
{
    if (chat_mode != CHAT_OFF)
        ui_button(0, BUTTON_Y, "Chat", B_CHAT);
    ui_button(7, BUTTON_Y, "Help", B_HELP);
    if (g_seat >= 0 && g_started && !g_over)
        ui_button(14, BUTTON_Y, "Resign", B_RESIGN);
    ui_button(23, BUTTON_Y, "Lobby", B_LOBBY);
}

/* The buttons drawn again, unlit while the command line is open, without making their targets again. */
static void frame_lit(void)
{
    unsigned char n = t_n;
    ui_rect(0, BUTTON_Y, 40, 8, F_BLACK);
    frame_buttons();
    t_n = n;
}

static void draw_all(void)
{
    unsigned char keep = t_cur < t_n ? t_id[t_cur] : 255, kc = t_c, kr = t_r, e;
    ui_cls();
    g_title();
    g_full = 1;
    if (G)
        G->draw();
    else
        ui_text(2, 60, "This game is not on " MACHINE_NAME " yet.");
    g_full = 0;
    frame_buttons();
    show_status();
    if (keep != 255 && (e = ui_find(keep)) != 255)
        ui_point_cell(e, kc, kr);
    else
        ui_point(0);
    hover_at = UI_AT();
    if (chat_on)
        chat_show();
    else
        hint();
}

void g_redraw(void)
{
    draw_all();
}

static void redraw(void)
{
    ui_hide();
    if (G)
        G->draw();
    show_status();
    ui_show();
}

/* A new board has come: drawn, everything when the game or the table changed. */
static void show_board(unsigned char was, unsigned char wasover)
{
    if (g_full || was != g_started || wasover != g_over)
        draw_all();
    else
        redraw();
}

/* A roll with no legal step passes the turn at once: the events after our move say so with our own PASS
   (pass_watch, while send_move reads them). */
static unsigned char passed, pass_watch;

/* What EVENTS asks for: the kinds that show at the table. The first read (ev_n 0) also takes the static data
   (RULES) and, with the flag L, only the last few events. A table that waits takes who joins and leaves. A
   running game adds its own kinds, which it shows as the other player's move. Mode 2 asks for the board alone
   again, from the start. The names go on while they fit the line with room more characters. */
static const unsigned char k_board[] = {RP_BOARD, 0};
static const unsigned char k_first[] = {RP_BOARD, RP_CHAT, RP_CLIENT, RP_RULES, RP_JOIN, 0};
static const unsigned char k_wait[] = {RP_BOARD, RP_CHAT, RP_CLIENT, RP_JOIN, RP_LEAVE, 0};
static const unsigned char k_run[] = {RP_BOARD, RP_CHAT, RP_CLIENT, 0};

static void __fastcall__ ev_kinds(unsigned char room)
{
    q_room = room;
    q_kinds(ev_mode == 2 ? k_board : !ev_n ? k_first : g_started ? k_run : k_wait);
    if (ev_n && g_started && G && G->kinds)
        q_kinds(G->kinds);
}

/* Events from EVENTS or from a move's reply (ev_line, below), and what they showed. */
static unsigned char said, join, jseat, chat_was;
static char jname[13];                  /* the name in the last JOIN, for the CLIENT and chat that follow it
                                           (the names are read after the events) */
static unsigned int ev_next;            /* the number the next line has to start at */
static unsigned char ev_gap;            /* the numbers broke, or a body was cut short */
static unsigned char body_n;            /* the lines of an event's body still to come */

/* The start of a reply: what an earlier try of it showed is forgotten. */
static void ev_reset(void)
{
    said = join = board_in = ev_gap = body_n = 0;
    jseat = 255;
    chat_n = chat_was;
    ev_next = ev_mode == 2 ? 1 : ev_n + 1;
}

/* A line of the reply to EVENTS, or to a move with a read word. The numbers of the lines follow one another,
   a placeholder (a number or a range with "-") standing for the events that this player gets no line of, and
   a body follows the event line that says how long it is. */
static void ev_line(void)
{
    static unsigned char j, n, s;
    static char *b;
    static const char *who, *tail;
    static unsigned int last;
    if (!r_n)
        ev_reset();
    if (body_n) {
        --body_n;
        body_line();
        return;
    }
    words(r_text);
    if (wn < 4 || !is_rp(w[0], RP_EVENT))
        return;
    last = num(w[2]);
    if (last != ev_next)
        ev_gap = 1;
    b = strchr(w[2], '.');
    if (b)
        last = num(b + 2);
    ev_next = last + 1;
    if (w[3][0] == '-')
        return;
    ev_kind = rp_find(w[3]);
    s = num(w[4]);
    who = g_name(s);
    tail = ":";
    if (ev_kind == RP_BOARD || ev_kind == RP_RULES) {
        if (wn > 4 && (body_n = num(w[4])) != 0 && ev_kind == RP_BOARD) {   /* (the newest board: the last one's lines go) */
            board_in = 1;
            m_n = 0;
            mused = 0;
            g_bot = 0;
            have_clk = 0;
            g_status[0] = 0;
            g_started = 0;
            if (G)
                G->begin();
        }
        return;
    }
    if (ev_kind == RP_JOIN && wn > 5) {
        jseat = s;
        strncpy(jname, w[5], 12);
        join = 1;
        return;
    }
    if (ev_kind == RP_CLIENT) {
        if (s == (unsigned char)g_seat)
            return;
        tail = " now plays";
        if (s == jseat) {
            who = jname;
            tail = " joined";
        }
    } else if (ev_kind == RP_CHAT) {
        if (w[4][0] == 0x2D)
            who = "watcher";
        else if (s == jseat)
            who = jname;
    } else {
        if (pass_watch && ev_kind == RP_PASS && s == (unsigned char)g_seat)
            passed = 1;
        if (ev_kind == RP_LEAVE || ev_kind == RP_GONE)
            join = 1;
        else if (ev_n && !g_over && G && G->event)
            G->event();
        return;
    }
    if (wn < 6)
        return;
    if (chat_n == CHAT_N) {
        memmove(chat_l[0], chat_l[1], (CHAT_N - 1) * CHAT_W);
        --chat_n;
        if (chat_tk)
            --chat_tk;
        if (chat_was)
            --chat_was;
    }
    b = chat_l[chat_n++];
    strcpy(b, who);
    strcat(b, tail);
    strcat(b, " ");
    strncat(b, w[5], CHAT_W - 2 - strlen(b));
    ++said;
}

/* The final line, in words (OK, then more or done for a move, then the number of the newest event), says the
   reply is whole when its lines run from the number after n to that one and no body is short. Then n moves
   on. */
static unsigned char ev_whole(void)
{
    static unsigned int seq;
    seq = num(w[wn - 1]);
    if (ev_gap || body_n || !seq || ev_next != seq + 1)
        return 0;
    if (ev_mode != 2)
        ev_n = seq;
    return 1;
}

/* What the events showed, once they are all in: chat, a seat that came or went, and the board with what the
   table takes from it. */
static void ev_shown(unsigned char was, unsigned char wasover)
{
    unsigned char n;
    if (said) {
        if (!chat_run || !chat_on) {
            chat_tk = said < chat_n ? chat_n - said : 0;
        }
        chat_on = chat_run = 1;
        chat_at = ticks;
        if (!in_view)
            chat_show();
    }
    if (join) {
        load_names();
        g_full = 1;
        if (!board_in && !in_view)
            draw_all();
    }
    if (board_in) {
        g_over = strncmp(g_status, "Game over", 9) == 0 || (g_started && g_turn < 0);
        g_myturn = g_seat >= 0 && g_turn == g_seat && !g_over && g_started;
        /* A seat filled since the names were read: read them again (the board has no names). */
        if (g_started)
            for (n = 0; n < g_seats; ++n)
                if (!g_names[n][0] || g_names[n][0] == '-') {
                    load_names();
                    g_full = 1;
                    break;
                }
        fresh = 1;
        if (!in_view)
            show_board(was, wasover);
    }
    if (g_last[0] && !said && !in_view)     /* the other player's move, in a sentence (the game's event) */
        g_message(g_last);
    g_last[0] = 0;
}

/* Read the events after n (ev_n) from the table, and show them. The first read (ev_n 0) takes the static
   data. A reply that breaks the numbers is asked for again, once. */
static void poll_events(void)
{
    static unsigned char was, wasover, tries, k;
    for (tries = 2; tries; --tries) {
        was = g_started;
        wasover = g_over;
        q_req(RQ_EVENTS);
        q_num(g_table);
        q_num(ev_mode == 2 ? 0 : ev_n);
        q_add("kinds=");
        ev_kinds(10);
        q_add("flags=");
        if (!G || !G->no_m)
            q_cat("M");
        if (!ev_n && ev_mode != 2)
            q_cat("L8");
        chat_was = chat_n;
        ev_reset();
        r_each = ev_line;
        k = net_req();
        if (k == R_OK) {
            words(r_final);
            if (ev_whole()) {
                ev_shown(was, wasover);
                break;
            }
        }
        chat_n = chat_was;              /* (what the broken reply said is read again) */
        if (k == R_ERR) {
            if (err_is(r_final, "RANGE"))
                ev_n = 0;
            else if (!ev_n)
                g_message(err_text(r_final));
            break;
        }
        if (net_lost)
            break;
    }
    ev_mode = 0;
}

/* The board again, from the server. */
static void refresh(void)
{
    ev_mode = 2;
    poll_events();
}

static unsigned char send_move(unsigned char rq, const char *move)
{
    static unsigned char k, was, wasover;
    q_req(rq);
    q_num(g_table);
    /* the read word: the events after n come with the reply, as EVENTS gives them */
    ev_mode = 0;
    q_add("@");
    q_cat(utoa10(ev_n));
    q_cat("/");
    ev_kinds(2 + (move ? strlen(move) + 1 : 0));
    if (!G || !G->no_m)
        q_cat("/M");
    if (move)
        q_fields(move);
    was = g_started;
    wasover = g_over;
    chat_was = chat_n;
    ev_reset();
    r_each = ev_line;
    k = net_req();
    g_reply_more = g_reply_done = 0;
    if (k == R_OK) {
        words(r_final);
        if (wn > 2) {
            g_reply_more = w[1][0] == 'm';
            g_reply_done = w[1][0] == 'd';
        }
        g_message("");
        passed = 0;
        pass_watch = !move || !is(move, "PASS");    /* (but not after a pass of our own) */
        if (ev_whole())
            ev_shown(was, wasover);
        else {
            chat_n = chat_was;
            poll_events();
        }
        pass_watch = 0;
        if (passed)
            g_message("No legal move, so the turn passed.");
        return 1;
    }
    if (net_unsure) {
        /* the reply came broken: the events say whether the move took */
        chat_n = chat_was;
        poll_events();
    } else if (r_final)
        g_message(err_text(r_final));
    return 0;
}

unsigned char __fastcall__ g_move(const char *move)
{
    return send_move(RQ_MOVE, move);
}

unsigned char g_end(void)
{
    return send_move(RQ_END, 0);
}

unsigned char g_undo(void)
{
    return send_move(RQ_UNDO, 0);
}

unsigned char __fastcall__ g_chk(const char *move)
{
    q_req(RQ_CHECK);
    q_num(g_table);
    q_fields(move);
    g_chkinfo[0] = 0;
    if (net_req() == R_OK) {
        strncpy(g_chkinfo, r_final[2] ? r_final + 3 : "", 40);
        return 1;
    }
    if (r_final)
        strncpy(g_chkinfo, err_text(r_final), 40);
    g_chkinfo[40] = 0;
    return 0;
}

#ifdef MACHINE_PHRASES
/* With set phrases (CHATMODE): each phrase as "n text", one after another along the rows from GAME_TOP, a row's
   end starting the next. At most PHRASE_ROWS rows, and /phrases lists them all. */
#define PHRASE_ROWS 9
#define PHRASE_END (GAME_TOP + PHRASE_ROWS * 8)
static unsigned char phrase_x, phrase_y;
static void phrase_line(void)
{
    static char *p;
    unsigned char n;
    p = strchr(r_text, 9) + 1;          /* after CHATMODE: the number, a TAB and the phrase */
    if (p[0] == 'M' || phrase_y >= PHRASE_END)     /* (CHATMODE MODE) */
        return;
    *strchr(p, 9) = ' ';
    n = strlen(p) + 2;
    if (phrase_x + n > 42) {
        phrase_x = 0;
        phrase_y += 8;
        if (phrase_y >= PHRASE_END)
            return;
    }
    ui_textn(phrase_x, phrase_y, p, 40 - phrase_x);
    phrase_x += n;
}
#endif

/* A line being typed or made, one at a time: the chat line (chat), a command for g_cmd and the note that a
   key means nothing (keys). */
#ifdef MACHINE_LOW_TB
LOWBSS_BEGIN
#endif
static char tb[57];
#ifdef MACHINE_LOW_TB
LOWBSS_END
#endif

/* OA-T or Chat: what has been said at the table, the newest at the bottom, and a line to say more. In
   set-phrase mode the phrases are on top, and a number says one. A line that starts with a slash is a
   command (/phrases, /report, /ignore ...): chat ends and returns 1, and tb holds the line. */
static unsigned char chat(void)
{
    const char *note = 0, *s;
    unsigned char i, y;
#ifdef MACHINE_PHRASES
    unsigned char top = GAME_TOP;
#else
#define top GAME_TOP
#endif
    in_view = 1;
    for (;;) {
        ui_cls();
        g_title();
#ifdef MACHINE_PHRASES
        if (chat_mode == CHAT_PRESET) {
            phrase_x = 0;
            phrase_y = GAME_TOP;
            q_req(RQ_CHATMODE);
            r_each = phrase_line;
            net_req();
            top = phrase_y + 16;
        }
#endif
        y = MSG_Y - 24;                 /* (the two rows above the Say line are for a note) */
        if (!chat_n)
            ui_text(0, y, "Nothing has been said here yet.");
        for (i = chat_n; i && y >= top;) {
            s = cut40(chat_l[--i]);     /* (a long line's second part, indented, is drawn first) */
            if (*s) {
                ui_textn(2, y, s, 38);
                y -= 8;
                if (y < top)
                    break;
            }
            ui_text(0, y, part);
            y -= 8;
        }
        ui_text(0, MSG_Y, "Say:");
        if (note) {                     /* a note over 40 columns goes on over two rows */
            s = cut40(note);
            ui_text(0, MSG_Y - 16, part);
            ui_text(0, MSG_Y - 8, s);
            note = 0;
        }
        ui_status(K6 "Return: say it. " K3 "Esc: back to the game.");
        tb[0] = 0;
        if (!ui_input(5, MSG_Y, 35, tb, 56, 0))
            tb[0] = 0;
        if (!tb[0] || tb[0] == '/')
            break;
        q_req(RQ_CHAT);
        q_num(g_table);
        q_add(tb);
        if (net_req() == R_OK)
            poll_events();
        else if (r_final) {             /* (the text is copied: the next reply takes the reply buffer) */
            strncpy(tb, err_text(r_final), 56);
            note = tb;
        }
    }
    in_view = 0;
    chat_run = 0;
    chat_on = chat_n;
    chat_tk = chat_n - 1;
    draw_all();
    return tb[0];
}
#undef top

/* Help k (machine.h, ovl_help) as pages over the screen: its first line is the title. The caller draws its
   screen again after. */
void __fastcall__ g_help(unsigned char k)
{
    char *p = net_rbuf();               /* (a page's start) */
    unsigned char n;
    if (!ovl_help(k, (unsigned int)p >> 8))
        return;
    for (n = 0; *p != 4 && n < PG_LINES; ++n) {
        pg_line[n] = p;
        p += strlen(p) + 1;
    }
    pages(pg_line[0], pg_line + 1, n - 1);
}


/* After a command (frame.h): what it did comes as events, and its answer goes on the message line. Returns
   what table_play returns for a command that leaves the table, or 255 to stay. */
static unsigned char __fastcall__ after_cmd(unsigned char c)
{
    if (c & C_OUT)
        return 3;
    if (c & C_LEAVE)
        return 0;
    if (c & C_TUTORIAL)
        return 4;                       /* (the lobby runs it: it takes the game's memory) */
    if (c & C_HELP) {
        g_help(g_ovl);
        c |= C_REDRAW;
    }
    if (c & C_SENT)
        poll_events();
    if (c & C_REDRAW)
        draw_all();
    if (c & C_SAID) {
        cmd_show();
        g_hold = st_dirty = 1;
    }
    return 255;
}

/* An offer waiting for the player's answer (the game's offer): its dialog, or the line that says it waits
   when the dialog was put away. */
static void offer_look(void)
{
    unsigned char how;
    if (!G || !G->offer || !(how = G->offer(0))) {
        if (offer_away)
            ui_retkey = 0;
        offer_away = 0;
        return;
    }
    if (!offer_away) {
        how = dialog(dlg_words, how);
        if (how == D_AWAY) {
            offer_away = 1;
            ui_retkey = 1;              /* (Return brings the dialog back) */
        } else
            G->offer(how == D_YES ? 1 : 2);
        draw_all();
    }
    show_status();
}

void __fastcall__ g_cmd(const char *line)
{
    strcpy(tb, line);                   /* (out of the game's overlay, for frame.c on the IIe) */
    after_cmd(cmd_send(g_table, tb));
}

/* A key or a click at the table: what table_play returns when it leaves the table, or 255 to stay. */
static unsigned char __fastcall__ keys(unsigned char k)
{
    static unsigned char back;
    if (k == U_CLICK) {
        k = ui_clicked;
        if (k == B_LOBBY)
            return 0;
        if (k == B_RESIGN)
            k = U_OA | 'R';
        else if (k == B_CHAT)
            k = U_OA | 'T';
        else if (k == B_HELP)
            k = '?';
        else {
            if (G && k < 240 && g_started)     /* (a waiting table's board only shows) */
                G->click(k);
            return 255;
        }
    }
    if (k == K_RET && offer_away) {
        offer_away = 0;
        ui_retkey = 0;
        offer_look();
        return 255;
    }
    /* The game's keys first, then the table's: Esc (or a pointer's second button) cancels the game's
       pick when there is one, and Esc alone goes back to the lobby when there is none. */
    back = k == K_BACK;
    if (back)
        k = K_ESC;
    if ((G && G->key && G->key(k)) || back)
        return 255;
    if (k == K_ESC)
        return 0;
    if (k == '/')
        return after_cmd(cmd_line(g_table, frame_lit));
    if (k == '?') {
        g_help(g_ovl);
        draw_all();
    }
    else if (k == (U_OA | 'T') || k == K_TAB) {
        if (chat())
            return after_cmd(cmd_send(g_table, tb));
    }
    else if (k == (U_OA | 'L'))
        refresh();
    else if (k == (U_OA | 'Q') || k == (U_OA | 'R'))
        return after_cmd(cmd_send(k == (U_OA | 'Q') ? 0 : g_table, k == (U_OA | 'Q') ? "/quit" : "/resign"));
    else if (k > U_OA && k < U_OA + 'Z' + 1) {
        /* a letter that means nothing in this game */
        strcpy(tb, OA "H does nothing in ");
        tb[1] = k & 0x7F;
        strcat(tb, G ? G->name : (const char *)"this game");
        strcat(tb, ".");
        g_message(tb);
        ui_status("Press ? to see the keys.");
        st_dirty = 1;
    }
    return 255;
}

/* Play at a table. Returns 0 for the lobby, 3 when signed out (/quit), 4 for the tutorial (/tutorial). */
unsigned char table_play(unsigned int id)
{
    unsigned char k;
    unsigned int last;
    g_table = id;
    g_seat = -1;
    g_seats = 2;
    g_turn = -1;
    g_over = 0;
    g_started = 0;
    ui_retkey = 0;
    ui_tie = 0;
    chat_n = chat_on = chat_run = in_view = board_in = 0;
    ev_n = 0;
    ev_mode = 0;
    gtype[0] = 0;
    G = 0;
    memset(g_names, 0, sizeof g_names);
    memset(g_score, 0, sizeof g_score);
    load_names();
    gr_mode();
    ui_cls();
    {
        const struct gameinfo *gi = game_for(gtype);
        g_ovl = 0;
        if (gi) {
            g_ovl = gi->ovl;
            ui_status("Loading the game...");
            if (ovl_load(gi->ovl)) {
                G = GAME;
                G->begin();
            }
        }
    }
    ui_status("Fetching the table...");
    /* the static data, the board and what was said lately (the bot says hello as it sits down, before this) */
    in_view = 1;                        /* (the screen is drawn once, below) */
    poll_events();
    in_view = 0;
    if (!g_started && !board_in) {      /* no board came: the empty board of a table that waits */
        g_turn = -1;
        if (G && G->empty)
            G->empty();
    }
    draw_all();
    last = ticks;
    for (;;) {
        if (net_lost)
            return 0;
        if (fresh) {
            fresh = 0;
            offer_look();
        }
        k = ui_poll();
        if (UI_AT() != hover_at) {      /* the pointer moved: what Return would do there */
            hover_at = UI_AT();
            chat_run = 0;
            hint();
        }
        if (!k)
            goto idle;
        last = ticks;
        g_hold = 0;
        if (st_dirty) {                 /* (a second line of an answer, or a refusal's, was there) */
            st_dirty = 0;
            show_status();
        }
        if (chat_run)
            g_message("");
        k = keys(k);
        if (k != 255)
            return k;
        if (!g_hold && !chat_run)       /* (a refusal or a move said stays until the next key) */
            hint();
        continue;
idle:
        if (chat_run && ticks - chat_at > 180)
            chat_step();
        if (have_clk && !st_dirty && ticks - st_at >= 60 && (!clk_left((ticks - clk_at) / 60) || !left_min || (left_min == 1 && !left_sec)))
            show_status();              /* (the last minute, in seconds) */
        /* While waiting for others, ask what happened every 3 seconds; on our own move, every 15. After
           the game, for what is said. */
        if (ticks - last > (g_myturn ? 900 : 180)) {
            last = ticks;
            poll_events();
            clk_sync();
        }
    }
}
