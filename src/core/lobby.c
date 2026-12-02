/* ParlorNet: the lobby. Your games (from LIST: the tables where you sit), your
   invitations (INVITATIONS), the tables where someone waits for a player, and a new game against the bot, anyone,
   or a player you invite. */
#include <string.h>
#include "machine.h"
#include "net.h"
#include "app.h"
#include "games.h"
#include "frame.h"
#include "lobby.h"
#include "ovl.h"
#include "game.h"

struct tab {
    unsigned int id;
    char type[16];
    char who[22];                       /* the other players, shortened */
    unsigned char mine, open, full;
};
struct inv {
    unsigned int id;
    char type[16];
    char from[13];
};

#ifndef MAXTAB
#define MAXTAB 24
#endif
#define MAXI 6
#ifdef MACHINE_LOW_GAMS
LOWBSS_BEGIN
#endif
struct gam gams[MAXG];
#ifdef MACHINE_LOW_GAMS
LOWBSS_END
#endif
unsigned char ngam;
#pragma bss-name (push, "LOWBSS")
char gnames[160];                       /* (in low memory with the reply buffer) */
#pragma bss-name (pop)
/* The tables and invitations share the language card's RAM above the overlays with a table's moves and
   chat (LOBBY and TABLE in parlor.cfg), so they are read again after a table. */
#pragma bss-name (push, "LOBBY")
static struct tab tabs[MAXTAB];
static struct inv invs[MAXI];
#pragma bss-name (pop)
static unsigned char ntab;
static unsigned char ninv;
static unsigned char first;             /* the list's first line on the screen (draw_lobby; More pages on) */
static unsigned int tag_t, tag_i;       /* the tags the parlor gave the lists of tables and of invitations */
static unsigned int new_tag;            /* the tag in the reply being read */
static unsigned char held;              /* bit 0: the tables in memory are the list tag_t is for, bit 1: the invitations, for tag_i */
static unsigned char redraw;            /* the screen is to be drawn again, whether or not a list changed */
static unsigned char got_tag;           /* the TAG line of the reply has come: what follows is in later parts */

#define ID_TAB 0                        /* + index: open a table of yours, or join one */
#define ID_ACC 40                       /* + index: an invitation, answered in its dialog */
#define ID_TUTOR 199                    /* the tutorial, last in the list */
#define B_NEW 200
#define B_REFRESH 201
#define B_DISPLAY 202
#define B_OUT 203
#define B_MORE 205

static const char *nice_name(const char *type)
{
    unsigned char i, n = strlen(type);
    const char *p = strchr(type, '/');
    if (p)
        n = p - type;
    for (i = 0; i < ngam; ++i)
        if (strncmp(gams[i].type, type, n) == 0 && gams[i].type[n] == '/')
            return gnames + gams[i].name;
    return type;
}

static unsigned char gk;                /* gnames' bytes used */

/* A line of GAMES: a game and its rules. */
static void gam_line(void)
{
    static struct gam *g, *h;
    static char *p;
    if (!r_n)
        ngam = gk = 0;
    words(r_text);
    if (wn < 6 || !is_rp(w[0], RP_GAME) || ngam == MAXG)
        return;
    g = gams + ngam;
    strncpy(g->type, w[1], 15);
    strncpy(g->rules, w[2], 9);
    for (h = gams; h < g && strcmp(h->type, w[1]); ++h)
        ;
    if (h < g)
        g->name = h->name;          /* the same game with other rules */
    else {
        if (gk + 20 > sizeof gnames)
            return;
        g->name = gk;
        p = gnames + gk;
        strncpy(p, w[3], 19);
        p[19] = 0;
        gk += strlen(p) + 1;
    }
    g->min = num(w[4]);
    g->max = num(w[5]);
    ++ngam;
}

static void load_gam(void)
{
    q_req(RQ_GAMES);
    r_each = gam_line;
    net_req();
}

static unsigned char names_have_me(char *names, char *who)
{
    unsigned char mine = 0;
    char *p = names, *e;
    who[0] = 0;
    for (;;) {
        e = strchr(p, ',');
        if (e)
            *e = 0;
        if (strcmp(p, me) == 0)
            mine = 1;
        else if (strlen(who) + strlen(p) < 20) {
            if (who[0])
                strcat(who, ",");
            strcat(who, p);
        }
        if (!e)
            break;
        p = e + 1;
    }
    return mine;
}

/* The line TAG n, which ends the rows of a list: the number to send with the next request for the same list.
   Whatever the parlor has left after it is not read (r_stop), and ask asks for the next part of a cut list. */
static unsigned char tag_line(void)
{
    if (wn < 2 || !is_rp(w[0], RP_TAG))
        return 0;
    new_tag = num(w[1]);
    r_stop = 1;
    got_tag = 1;
    return 1;
}

/* A line of LIST (the columns the lobby asks for: the table's number, its game, the seats filled, its status and
   its players): a table of yours, or one open to join. Tables past the lobby's room are let go. LOBBY's
   memory is a table's too and is not zeroed, so the strings copied into it are ended here. The parlor lists
   your tables, then the open ones, then the ones being played. So after the TAG line, a row that is not
   listed ends the reading, and so does the row that fills the room. */
static void tab_line(void)
{
    static char *p;
    static struct tab *t;
    static unsigned char c;
    if (!r_n)
        ntab = 0;
    words(r_text);
    if (tag_line() || wn < 6 || ntab == MAXTAB || !is_rp(w[0], RP_TABLE))
        return;
    t = tabs + ntab;
    t->id = num(w[1]);
    strncpy(t->type, w[2], 15);
    t->type[15] = 0;
    t->open = is(w[4], "open");
    p = strchr(w[3], '/');
    t->full = p != 0 && num(w[3]) >= num(p + 1);
    t->mine = names_have_me(w[5], t->who);
    c = t->mine || (t->open && !t->full);
    ntab += c;
    if (got_tag && (!c || ntab == MAXTAB))
        r_stop = 1;
}

/* A line of INVITATIONS: an invitation. */
static void inv_line(void)
{
    static struct inv *v;
    if (!r_n)
        ninv = 0;
    words(r_text);
    if (tag_line() || wn < 5 || ninv == MAXI || !is_rp(w[0], RP_INVITATION))
        return;
    v = invs + ninv;
    v->id = num(w[1]);
    strncpy(v->type, w[2], 15);
    v->type[15] = 0;
    strncpy(v->from, w[4], 12);
    v->from[12] = 0;
    ++ninv;
}

/* One list, LIST or INVITATIONS. When the list in memory is the one the parlor has a tag for, the request
   carries it, and the parlor answers OK = if nothing has changed: no lines come, and the list stays as it is.
   The request asks for as many rows as one screen shows, and a list longer than that ends the part with MORE n.
   The lobby then asks for the next part (MORE) as soon as the first has come, and goes on until MAXTAB tables
   are in memory or the list is read. The tag is for the whole list, so a tagged request is answered with OK =
   while the list is as it was, however much of it the lobby has room for. A parlor that allows fewer rows than
   that refuses the request (ERROR SYNTAX), and then the lobby asks for the parlor's own number of rows. With secs, the parlor holds the request until
   the list changes or secs seconds are up (the list must be held, since a wait needs the tag), and net_req
   looks at the keyboard and the mouse meanwhile: net_key is what the player did. Returns 1 when a new list
   has come. */
#define WAIT 30                         /* the seconds that the parlor may hold the request for the tables */
#define ROWS 17                         /* the rows of tables that one screenful of the lobby shows, about */
static unsigned char norows;            /* the parlor refused ROWS */

static unsigned char ask(unsigned char rq, unsigned int *tag, unsigned char bit, unsigned char secs)
{
    unsigned char k;
again:
    q_req(rq);
    if (held & bit) {
        q_add("tag=");
        q_cat(utoa10(*tag));
    }
    if (!norows) {
        q_add("rows=");
        q_cat(utoa10(rq == RQ_LIST ? ROWS : MAXI));
    }
    if (rq == RQ_LIST)
        q_add("fields=id,game,fill,status,names");
    if (secs) {
        q_add("wait=");
        q_cat(utoa10(secs));
        net_wait = secs;
    }
    r_each = rq == RQ_LIST ? tab_line : inv_line;
    new_tag = *tag;
    got_tag = 0;
    k = net_req();
    if (k == R_ERR && !norows) {
        norows = 1;
        goto again;
    }
    if (k != R_OK) {
        held &= ~bit;
        return 0;
    }
    held |= bit;
    if (!r_n)
        return 0;
    *tag = new_tag;
    if (rq == RQ_LIST && r_more && !net_stopped && ntab < MAXTAB) {
        r_each = tab_line;
        if (net_more() != R_OK)
            held &= ~bit;               /* (the list asked for again, whole) */
        r_each = 0;
    }
    return 1;
}

/* The lists again: 1 when either one has changed. */
static unsigned char load_lists(void)
{
    unsigned char c = ask(RQ_LIST, &tag_t, 1, 0);
    c |= ask(RQ_INVITATIONS, &tag_i, 2, 0);
    clk_sync();
    return c;
}

static unsigned char row;

static void heading(const char *s)
{
    ++row;
    ui_ink(F_BLACK, F_WHITE);
    ui_textn(mono ? 0 : 1, row * 8, s, mono ? 40 : 39);
    ui_ink(F_WHITE, F_BLACK);
    if (!mono)
        ui_rect(0, row * 8, 1, 8, F_ORANGE);
    ++row;
}

/* The lobby's buttons and its status line, which show its keys: lit, or unlit while the command line is open
   (cmd_line), when they are drawn again without their targets. */
static unsigned char frame_new;         /* 1: the screen is new, and the buttons' targets are made */
static void lobby_frame(void)
{
    unsigned char n = t_n;
    ui_rect(0, BUTTON_Y, 40, 8, F_BLACK);
    ui_button(0, BUTTON_Y, "New game", B_NEW);
    ui_button(11, BUTTON_Y, "Refresh", B_REFRESH);
    ui_button(21, BUTTON_Y, "Display", B_DISPLAY);
    ui_button(31, BUTTON_Y, "Sign out", B_OUT);
    ui_status("Press " KEY_RET " to open it, or ? for help.");
    if (!frame_new)
        t_n = n;
    frame_new = 0;
}

/* The lobby's own working buffers below go in LOBBY too: nothing in them outlives the lobby screen. */
#pragma bss-name (push, "LOBBY")
static void entry(const char *a, const char *b, const char *c)
{
    static char s[42];
    strncpy(s, a, 13);
    s[13] = 0;
    while (strlen(s) < 14)
        strcat(s, " ");
    strncat(s, b, 14);
    ui_textn(1, row * 8, s, 28);
    if (c)
        ui_textn(30, row * 8, c, 10);
}

/* The lobby's list is the player's own tables, then the invitations, then the tables waiting for a player.
   It is shown a screenful at a time, from its line number first, in the rows above LIST_END, where the
   More button is. More shows the next screenful, and on the last one goes back to the start. */
#define LIST_END 20
static unsigned char seen;              /* the lines of the list counted so far */
static unsigned char next;              /* the first line that did not fit, 0 when the rest all fit */
static const char *part;                /* the heading on the screen last */

/* Whether the list's next line, under heading h, is on the screen; the heading comes first when it is
   not there yet. */
static unsigned char __fastcall__ list_line(const char *h)
{
    if (seen++ < first)
        return 0;
    if (row + (part == h ? 1 : 3) > LIST_END) {
        if (!next)
            next = seen - 1;
        return 0;
    }
    if (part != h)
        heading(part = h);
    return 1;
}

static const char h_mine[] = "Your games";

static void draw_lobby(void)
{
    static char b[42];
    unsigned char i, n;
    struct tab *t;
    struct inv *v;
    if (first > ntab + ninv)            /* (the tutorial's line is the one after the last table or invitation) */
        first = 0;
    gr_mode();
    ui_cls();
    ui_ink(F_BLACK, F_WHITE);
    /* "ParlorNet: name at server", in the 32 columns before the time signed in (clk_show): without
       "ParlorNet: " when that does not fit, then with the server's name cut short (b holds 41) */
    b[0] = 0;
    if (strlen(me) + strlen(server_name) <= 32 - 15)
        strcpy(b, "ParlorNet: ");
    strcat(b, me);
    strcat(b, " at ");
    strncat(b, server_name, 32 - strlen(b));
    ui_textn(0, 0, b, 40);
    ui_ink(F_WHITE, F_BLACK);
    row = 1;
    seen = next = 0;
    part = 0;
    n = 0;
    for (i = 0, t = tabs; i < ntab; ++i, ++t) {
        if (!t->mine)
            continue;
        ++n;
        if (!list_line(h_mine))
            continue;
        strcpy(b, "v ");
        strcat(b, t->who);
        entry(nice_name(t->type), b, t->open ? "waiting" : game_for(t->type) ? "playing" : "(web)");
        ui_target(0, row * 8, 80, 8, ID_TAB + i);
        ++row;
    }
    if (!n && !first) {
        heading(h_mine);
        ui_text(1, row * 8, "None yet: start one with New game.");
        ++row;
    }
    for (i = 0, v = invs; i < ninv; ++i, ++v) {
        if (!list_line("Invitations"))
            continue;
        strcpy(b, "from ");
        strcat(b, v->from);
        entry(nice_name(v->type), b, 0);
        ui_target(0, row * 8, 80, 8, ID_ACC + i);
        ++row;
    }
    for (i = 0, t = tabs; i < ntab; ++i, ++t) {
        if (t->mine || !list_line("Waiting for a player"))
            continue;
        entry(nice_name(t->type), t->who, 0);
        ui_button(32, row * 8, "Join", ID_TAB + i);
        ++row;
    }
    if (list_line("The tutorial")) {
        ui_text(1, row * 8, "Tic Tac Toe, how every game works");
        ui_target(0, row * 8, 80, 8, ID_TUTOR);
        ++row;
    }
    if (first || next)
        ui_button(1, LIST_END * 8, next ? "More" : "Back to the start", B_MORE);
    frame_new = 1;
    lobby_frame();
    ui_point(ntab + ninv ? 0 : ui_find(B_NEW));     /* (with nothing listed, on New game, not the tutorial) */
}
#pragma bss-name (pop)


/* A table, and the tutorial when /tutorial was typed there. */
static unsigned char __fastcall__ at_table(unsigned int id)
{
    unsigned char k = table_play(id);
    held = 0;                           /* (the table has used the memory that holds the lists) */
    if (k != 4)
        return k;
    tutorial();
    return 0;
}

/* The lobby. Returns 1 for the console, 0 to sign out, 2 to close the connection, 3 when signed out
   already (/quit). */
unsigned char lobby(void)
{
    unsigned char k, i, said = 0;
    unsigned int last, id;
    load_gam();
    first = 0;
    held = 0;
    norows = 0;
redo:
    redraw = 1;
refresh:
    if (net_lost)
        return 0;
    if (load_lists() | redraw)
        draw_lobby();
    redraw = 0;
    if (said)
        cmd_show();
    said = 0;
    last = ticks;
    for (;;) {
        if (held == 3) {
            /* The parlor holds a request for the tables until they change (or WAIT seconds are up), and
               the player's key or click ends it (net_key). When the time is up or the tables have
               changed, the invitations are looked at, and the lobby waits again. */
            net_key = 0;
            i = ask(RQ_LIST, &tag_t, 1, WAIT);
            k = net_key;
            if (!k || i) {
                if (!k) {
                    i |= ask(RQ_INVITATIONS, &tag_i, 2, 0);
                    clk_sync();
                }
                if (i)
                    draw_lobby();       /* (a key that came as the tables changed is let go) */
                if (net_lost)
                    return 0;
                continue;
            }
        } else
            k = ui_poll();
        if (net_lost)
            return 0;
        if (k == '?') {
            k = C_HELP;
            goto help;
        }
        if (k == '/') {
            k = cmd_line(0, lobby_frame);
help:
            if (k & C_HELP) {
                g_help(0);
                k = C_REDRAW;
            }
            if (k & C_TUTORIAL) {
                tutorial();
                k = C_REDRAW;
            }
            if (k & C_OUT)
                return 3;
            said = k & C_SAID;
            if (k & (C_SENT | C_REDRAW))
                goto redo;
            if (said)
                cmd_show();
            continue;
        }
        if (k == (U_OA | 'C'))
            return 1;
        if (k == (U_OA | 'Q')) {
            k = U_CLICK;
            ui_clicked = B_OUT;
        }
        if (k == K_ESC)
            continue;
        if (k == (U_OA | 'N')) {        /* (no game uses N) */
            k = U_CLICK;
            ui_clicked = B_NEW;
        }
        if (k == U_CLICK) {
            k = ui_clicked;
            if (k == B_OUT) {           /* the sign-out dialog first */
                k = cmd_send(0, "/quit");
                if (k & C_OUT)
                    return 3;
                draw_lobby();
                continue;
            }
            if (k == B_REFRESH)
                goto refresh;
            if (k == B_MORE) {
                first = next;
                draw_lobby();
                continue;
            }
            if (k == B_DISPLAY) {
                mono ^= 1;
                q_req(RQ_PREFS);
                q_add("SET");
                q_add("a2disp");
                q_add(mono ? "mono" : "colour");
                net_req();
                goto redo;
            }
            if (k == ID_TUTOR) {
                tutorial();
                goto redo;
            }
            if (k == B_NEW) {
                id = ovl_load(OVL_NEWGAME) ? NEWGAME->run() : 0;
                if (id && (i = at_table(id)) != 0)
                    return i;
                goto redo;
            }
            if (k >= ID_ACC && k < ID_ACC + MAXI) {
                /* the invitation's dialog: Accept sits down there, Decline declines it */
                i = k - ID_ACC;
                strcpy(dlg_words, invs[i].from);
                strcat(dlg_words, " invites you to play ");
                strcat(dlg_words, nice_name(invs[i].type));
                strcat(dlg_words, " at table ");
                strcat(dlg_words, utoa10(invs[i].id));
                strcat(dlg_words, ". If you accept, you sit down there.");
                k = dialog(dlg_words, D_OFFER | D_FIRST);
                if (k == D_AWAY) {
                    draw_lobby();
                    continue;
                }
                if (k == D_NO) {
                    q_req(RQ_UNINVITE);
                    q_num(invs[i].id);
                    q_add(me);
                    net_req();
                    goto redo;
                }
                q_req(RQ_JOIN);
                q_num(invs[i].id);
                if (net_req() != R_OK && !net_unsure) {   /* (unsure: the table's view says) */
                    ui_status(r_final ? err_text(r_final) : "No answer.");
                    continue;
                }
                if ((i = at_table(invs[i].id)) != 0)
                    return i;
                goto redo;
            }
            if (k < MAXTAB) {
                if (!tabs[k].mine) {
                    q_req(RQ_JOIN);
                    q_num(tabs[k].id);
                    if (net_req() != R_OK && !net_unsure) {
                        ui_status(r_final ? err_text(r_final) : "No answer.");
                        continue;
                    }
                }
                if ((i = at_table(tabs[k].id)) != 0)
                    return i;
                goto redo;
            }
        }
        if (held != 3 && ticks - last > 1800)   /* (lists that are not held: every 30 seconds) */
            goto refresh;
    }
}
