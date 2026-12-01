/* ParlorNet: Mancala, Kalah and Oware (docs/types/mancala-1.md). The view's B line gives the 14 counts in
   sowing order; a move is a pit number, 1 to 6 along the mover's own row. The machine draws the board
   (draw/mancala.c, included below: mc_draw), the player's row along the bottom, pit 1 on the left and their
   store on the right, the other row along the top, read right to left, with its store on the left; the
   player's pits are one grid, G_PITS, of 6 cells by 1. */
#include <string.h>
#include "machine.h"
#include "net.h"
#include "game.h"

#define G_PITS 1                        /* the player's pits, pit 1 on the left (the cell t_c is pit t_c + 1) */

static unsigned char cnt[14];
static unsigned char last_seat = 255, last_pit;
static unsigned char me;                /* the viewer's seat: 1 for seat 1, else 0 (mc_draw sets it) */
static char rules[8];
static unsigned char seeds;

static void mc_begin(void)
{
    last_seat = 255;
}

static void mc_line(void)
{
    unsigned char i;
    if (is(w[0], "B")) {
        for (i = 1; i < wn && i <= 14; ++i)
            cnt[i - 1] = num(w[i]);
    } else if (is(w[0], "LM") && wn > 2) {
        last_seat = num(w[1]);
        last_pit = num(w[2]);
    } else if (is(w[0], "RU") && wn > 2) {
        strncpy(rules, w[1], 7);
        seeds = num(w[2]);
    }
}

/* The machine's drawing: mc_draw. */
#include "draw/mancala.c"

static void mc_click(unsigned char id)
{
    static char t[2];
    (void)id;
    if (!g_myturn) {
        g_message("It's not your turn.");
        return;
    }
    t[0] = '1' + t_c;
    t[1] = 0;
    if (!m_has(t)) {
        g_message(cnt[me * 7 + t_c] ? "That pit may not be played now." : "That pit is empty.");
        return;
    }
    g_move(t);
}

/* What Return does on the pit under the pointer: "Press Return to sow the 4 seeds in pit 3." */
static void mc_hover(unsigned char id)
{
    static char b[48];
    unsigned char n;
    if (id != G_PITS) {
        g_message("Move to a pit of your row.");
        return;
    }
    id = t_c + 1;
    n = cnt[me * 7 + id - 1];
    if (!n) {
        strcpy(b, "Pit ");
        strcat(b, utoa10(id));
        strcat(b, " is empty.");
    } else {
        strcpy(b, "Press " KEY_RET " to sow the ");
        strcat(b, utoa10(n));
        strcat(b, n == 1 ? " seed in pit " : " seeds in pit ");
        strcat(b, utoa10(id));
        strcat(b, ".");
        if (strlen(b) > 41) {           /* (40 columns, and the key's mark) */
            strcpy(b, "Press " KEY_RET " to sow pit ");
            strcat(b, utoa10(id));
            strcat(b, ".");
        }
    }
    g_message(b);
}

/* The other player's move in words: "ann sowed pit 3." */
static void mc_event(void)
{
    if (ev_kind == RP_SOW && wn > 5 && num(w[4]) != (unsigned char)g_seat) {
        strcat(g_who(num(w[4])), " sowed pit ");
        strcat(g_last, w[5]);
        strcat(g_last, ".");
    }
}

/* 1 to 6 move the pointer to that pit, and Return sows it. */
static unsigned char mc_key(unsigned char k)
{
    unsigned char i = ui_find(G_PITS);
    if (k >= '1' && k <= '6' && i != 255) {
        ui_point_cell(i, k - '1', 0);
        return 1;
    }
    return 0;
}

/* The empty board, while the table waits (game.h). */
static void mc_empty(void)
{
    memset(cnt, 0, sizeof cnt);
    strncpy(rules, g_rules, 7);         /* (the table's rules, as the lobby's list says) */
    seeds = 4;
}

/* The kinds of event the game shows (table.c asks for them while the game runs). */
static const unsigned char kinds[] = {RP_SOW, 0};

#pragma rodata-name (push, "OVHDR")
const struct game g_mancala = {"mancala", "Mancala", mc_begin, mc_line, mc_draw, mc_click, mc_key, 0, mc_event,
                               mc_hover, 0, 0, mc_empty, kinds};
#pragma rodata-name (pop)
