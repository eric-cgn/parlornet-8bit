/* ParlorNet: a table. The view is fetched with VUE and drawn by the game; a move is
   sent with MOV and the view is fetched again, so the screen shows only what the server confirms. While
   it is another player's move, SIN asks every few seconds what has happened. */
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
char g_names[8][13];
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
char dlg_words[128];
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
   click; the newest then stays. ev_seq is where SIN asks from (the server's own mark moves on with VUE,
   which would skip chat), v_seq the view's: events up to it are drawn already. */
static unsigned char chat_n, chat_on, chat_run, chat_tk, in_view, stale;
static unsigned int chat_at, ev_seq, v_seq;
static const struct game *G;
static unsigned char clk_seat, have_clk, view_g;
static unsigned long clk_secs;
static unsigned int clk_at;
static char gtype[16];
static unsigned char hover_at = 255;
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

/* The table's line in LST: the names in its seats. Only that line is asked for (table=), and the reply
   stops once it has come. */
static void name_line(void)
{
    unsigned char s;
    char *p;
    if (strncmp(r_text, "TAB ", 4) != 0)
        return;
    words(r_text);
    if (wn < 7 || num(w[1]) != g_table)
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
    q_set("LST table=");
    q_cat(utoa10(g_table));
    r_each = name_line;
    net_req();
}

static void poll_events(void);

static unsigned char v_show, v_newer;

/* A line of the view. Its first, "V type seq", starts it: the last view's lines are forgotten (the game's
   begin), unless events came after the last SIN (v_show), which are read first; the reply then stops. (A
   parlor's notice, INF, may come before it.) */
static void view_line(void)
{
    static unsigned char n;
    static char *l;
    l = r_text;
    if (l[0] == 'V' && l[1] == ' ') {
        words(l);
        if (wn > 2) {
            if (v_show && num(w[2]) > ev_seq) {
                v_newer = r_stop = 1;
                return;
            }
            v_seq = num(w[2]);
            strncpy(gtype, w[1], 15);
        }
        m_n = 0;
        mused = 0;
        stale = 0;
        g_bot = 0;
        have_clk = 0;
        g_status[0] = 0;
        g_started = 0;
        if (G)
            G->begin();
        return;
    }
    if (l[0] == 'S' && l[1] == ' ') {
        strncpy(g_status, l + 2, 40);
        g_status[40] = 0;
        return;
    }
    if (l[0] == 'M' && l[1] == ' ') {
        n = strlen(l + 2);
        if (m_n < MAXM && mused + n + 1 <= sizeof mbuf) {
            m_tok[m_n++] = mbuf + mused;
            strcpy(mbuf + mused, l + 2);
            mused += n + 1;
        }
        return;
    }
    words(l);
    if (!wn)
        return;
    if (is(w[0], "W") && wn > 1) {
        g_started = 1;
        g_turn = (w[1][0] == '-') ? -1 : (signed char)num(w[1]);
    } else if (is(w[0], "CLK") && wn > 2) {
        g_started = 1;
        have_clk = 1;
        clk_seat = num(w[1]);
        clk_secs = 0;
        for (l = w[2]; *l >= '0' && *l <= '9'; ++l)
            clk_secs = clk_secs * 10 + (*l - '0');
        clk_at = ticks;
    } else if (is(w[0], "BOT")) {
        for (n = 1; n < wn; ++n)
            g_bot |= 1 << num(w[n]);
    } else if (is(w[0], "T") && wn > 2) {
        n = num(w[1]);
        if (n < 8)
            g_score[n] = snum(w[2]);
    }
    if (G)
        G->line();
}

/* Fetch the view: 1 if it came. With show (the table on the screen), events that came after the last SIN
   and before the view are shown first, as they would have been: SIN reads them, then the view is fetched
   again, up to show times. An opponent who moves while the player's own move is being shown (the bot
   answers within a second or two) would otherwise be seen only in the view, their move's events
   skipped. The view is drawn only after its final OK, so a broken one is never shown. */
static unsigned char __fastcall__ fetch(unsigned char show)
{
    unsigned char n, asked_g = !view_g;
again:
    q_set("VUE");
    q_num(g_table);
    q_add(view_g ? "T" : "GT");
    if (!G || !G->no_m)
        q_cat("M");
    v_show = show;
    v_newer = 0;
    r_each = view_line;
    if (net_req() != R_OK) {
        if (r_final)
            g_message(err_text(r_final));
        return 0;
    }
    if (v_newer) {
        --show;
        in_view = 1;                    /* (no refresh from SIN: this is one) */
        poll_events();
        in_view = 0;
        goto again;
    }
    if (strcmp(g_status, "Waiting for players") == 0)
        g_started = 0;
    if (!g_started) {                   /* the game's empty board, while the table waits */
        g_turn = -1;
        if (G && G->empty)
            G->empty();
    }
    g_over = strncmp(g_status, "Game over", 9) == 0 || (g_started && g_turn < 0);
    g_myturn = g_seat >= 0 && g_turn == g_seat && !g_over && g_started;
    /* The geometry (G) is asked for in every view until the game has begun, since a parlor may send it
       only then. Once a view of the game under way has brought it, draw everything, because a board drawn
       before it may lack what the geometry says. */
    if (asked_g && g_started) {
        view_g = 1;
        g_full = 1;
    }
    /* A seat filled since the names were read: read them again (the view has no names). */
    if (g_started)
        for (n = 0; n < g_seats; ++n)
            if (!g_names[n][0] || g_names[n][0] == '-') {
                load_names();
                g_full = 1;
                break;
            }
    fresh = 1;
    return 1;
}

/* The seconds left on the clock now. */
static unsigned long clk_left(void)
{
    unsigned int gone = (ticks - clk_at) / 60;
    return clk_secs > gone ? clk_secs - gone : 0;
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
    unsigned long left;
    unsigned int m;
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
        strncpy(ov, g_status + 10, 40);
        words(ov);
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
    if (have_clk && !g_over && g_started && (left = clk_left()) != 0) {
        if (clk_seat == (unsigned char)g_seat)
            put(" You have ");
        else {
            put(" ");
            put(g_name(clk_seat));
            put(" has ");
        }
        if (left < 60) {
            put(left < 10 ? "0:0" : "0:");
            putn(left);
        } else {
            m = left / 60;
            if (m >= 1440) {
                putn(m / 1440);
                put("d ");
                putn(m / 60 % 24);
                put("h");
            } else if (m >= 60) {
                putn(m / 60);
                put("h ");
                putn(m % 60);
                put("m");
            } else {
                putn(m);
                put("m");
            }
        }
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
    unsigned char keep = t_cur < t_n ? t_id[t_cur] : 255;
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
    if (keep != 255 && ui_find(keep) != 255)
        ui_point(ui_find(keep));
    else
        ui_point(0);
    hover_at = t_cur;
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

/* Fetch and draw again. */
static void refresh(void)
{
    unsigned char was = g_started, wasover = g_over;
    if (!fetch(3))
        return;
    if (g_full || was != g_started || wasover != g_over)
        draw_all();
    else
        redraw();
}

/* A roll with no legal step passes the turn at once: the events after our move say so with our own PASS
   (pass_watch, while send_move reads them). */
static unsigned char passed, pass_watch;

static unsigned char send_move(const char *verb, const char *tokens)
{
    unsigned char k;
    q_set(verb);
    q_num(g_table);
    if (tokens)
        q_add(tokens);
    k = net_req();
    g_reply_more = g_reply_done = 0;
    if (k == R_OK) {
        if (strcmp(r_final, "OK more") == 0)
            g_reply_more = 1;
        if (strcmp(r_final, "OK done") == 0)
            g_reply_done = 1;
        g_message("");
        /* the events since the view, ours and any that came after them (the bot answers at once and
           the view may show its turn already), then the view: the game draws from both */
        stale = 1;
        passed = 0;
        pass_watch = !tokens || !is(tokens, "PASS");    /* (but not after a pass of our own) */
        poll_events();
        pass_watch = 0;
        if (stale)
            refresh();
        if (passed)
            g_message("No legal move, so the turn passed.");
        return 1;
    }
    if (net_unsure) {
        /* the reply came broken: the events and the view say whether the move took */
        stale = 1;
        poll_events();
        if (stale)
            refresh();
    } else if (r_final)
        g_message(err_text(r_final));
    return 0;
}

unsigned char __fastcall__ g_move(const char *tokens)
{
    return send_move("MOV", tokens);
}

unsigned char g_end(void)
{
    return send_move("END", 0);
}

unsigned char g_undo(void)
{
    return send_move("UND", 0);
}

unsigned char __fastcall__ g_chk(const char *tokens)
{
    q_set("CHK");
    q_num(g_table);
    q_add(tokens);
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

/* SIN: keep chat, and fetch the view again if anything else happened since it. What a player plays with
   (CLIENT seat text, right after their JOIN or when it changes) goes into the chat too: "ann joined with
   GameMaster 1.0.0 on a Macintosh Plus". */
static unsigned char said, join, jseat, chat_was;
static char jname[13];                  /* the name in the last JOIN, for the CLIENT and chat that follow it
                                           (the names are read after the events) */

/* An event from SIN. The first line starts afresh (a reply asked for again after a broken one). */
static void event_line(void)
{
    static unsigned char j, n, s;
    static char *b;
    static const char *who, *tail;
    if (!r_n) {
        said = join = 0;
        jseat = 255;
        chat_n = chat_was;
    }
    words(r_text);
    if (wn < 4 || !is(w[0], "EVT"))
        return;
    s = num(w[4]);
    who = g_name(s);
    tail = ":";
    if (is(w[3], "JOIN") && wn > 5) {
        jseat = s;
        strncpy(jname, w[5], 12);
    }
    if (is(w[3], "CLIENT")) {
        if (s == (unsigned char)g_seat)
            return;
        tail = " now plays";
        if (s == jseat) {
            who = jname;
            tail = " joined";
        }
    } else if (is(w[3], "CHT")) {
        if (w[4][0] == 0x2D)
            who = "watcher";
        else if (s == jseat)
            who = jname;
    } else {
        if (pass_watch && is(w[3], "PASS") && s == (unsigned char)g_seat)
            passed = 1;
        if (!g_over && num(w[2]) > v_seq) {
            stale = 1;
            if (G && G->event)
                G->event();
            if (is(w[3], "JOIN") || is(w[3], "LEAVE") || is(w[3], "GONE"))
                join = 1;
        }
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
    for (j = 5; j < wn; ++j) {
        n = strlen(b);
        if (n >= CHAT_W - 2)
            break;
        b[n] = ' ';
        b[++n] = 0;
        strncat(b, w[j], CHAT_W - 1 - n);
    }
    ++said;
}

static void poll_events(void)
{
    q_set("SIN");
    q_num(g_table);
    q_num(ev_seq);
    chat_was = chat_n;
    r_each = event_line;
    if (net_req() != R_OK)
        return;
    if (r_final[2])
        ev_seq = num(r_final + 3);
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
    }
    if (stale && !in_view)
        refresh();
    if (g_last[0] && !said && !in_view)     /* the other player's move, in a sentence (the game's event) */
        g_message(g_last);
    g_last[0] = 0;
}


#ifdef MACHINE_PHRASES
/* With set phrases (CHL): each phrase as "n text", one after another along the rows from GAME_TOP, a row's
   end starting the next. At most PHRASE_ROWS rows, and /phrases lists them all. */
#define PHRASE_ROWS 9
#define PHRASE_END (GAME_TOP + PHRASE_ROWS * 8)
static unsigned char phrase_x, phrase_y;
static void phrase_line(void)
{
    unsigned char n = strlen(r_text + 4) + 2;
    if (r_text[4] == 'M' || phrase_y >= PHRASE_END)     /* (CHL MODE) */
        return;
    if (phrase_x + n > 42) {
        phrase_x = 0;
        phrase_y += 8;
        if (phrase_y >= PHRASE_END)
            return;
    }
    ui_textn(phrase_x, phrase_y, r_text + 4, 40 - phrase_x);
    phrase_x += n;
}
#endif

/* A line being typed or made, one at a time: the chat line (chat), a command for g_cmd and the note that a
   key means nothing (keys). */
static char tb[57];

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
            q_set("CHL");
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
        q_set("CHT");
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
    if (stale)
        fetch(0);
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
    view_g = 0;
    ui_retkey = 0;
    chat_n = chat_on = chat_run = in_view = 0;
    ev_seq = v_seq = 0;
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
    fetch(0);
    draw_all();
    /* what was said lately (the bot says hello as it sits down, before this) */
    ev_seq = v_seq > 16 ? v_seq - 16 : 0;
    poll_events();
    last = ticks;
    for (;;) {
        if (net_lost)
            return 0;
        if (fresh) {
            fresh = 0;
            offer_look();
        }
        k = ui_poll();
        if (t_cur != hover_at) {        /* the pointer moved: what Return would do there */
            hover_at = t_cur;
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
        if (have_clk && !st_dirty && ticks - st_at >= 60 && clk_left() < 61)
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
