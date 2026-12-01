/* ParlorNet: Reversi (docs/types/reversi-1.md). The view's R lines give the board, C the disc counts; a move
   is a square, a column letter and a row number. The machine draws the board (draw/reversi.c, included
   below: rv_draw) from size, board and count,and makes the board a grid of squares, G_BOARD, the cell t_r * size + t_c. */
#include <string.h>
#include "machine.h"
#include "net.h"
#include "game.h"

#define G_BOARD 1                       /* the board's grid, size by size squares */

static unsigned char size;
static char board[10][11];              /* rows of '.', '0', '1' */
static unsigned int count[2];

static void rv_begin(void)
{
}

static void rv_line(void)
{
    unsigned char y;
    if (is(w[0], "BRD") && wn > 1) {
        size = num(w[1]);
        if (size > 10)
            size = 10;
    } else if (is(w[0], "R") && wn > 2) {
        y = num(w[1]) - 1;
        if (y < 10)
            strncpy(board[y], w[2], 10);
    } else if (is(w[0], "C") && wn > 2) {
        count[0] = num(w[1]);
        count[1] = num(w[2]);
    }
}

/* The machine's drawing: rv_draw. */
#include "draw/reversi.c"

static char sq[4];

/* The square the pointer is on, as its name ("d3"), in sq. */
static void sq_of(void)
{
    unsigned char y = t_r;
    sq[0] = 'a' + t_c;
    if (y < 9) {
        sq[1] = '1' + y;
        sq[2] = 0;
    } else {
        sq[1] = '1';
        sq[2] = '0';
        sq[3] = 0;
    }
}

static void rv_click(unsigned char id)
{
    if (!g_myturn) {
        g_message("It's not your turn.");
        return;
    }
    sq_of();
    g_move(sq);
}

/* What Return does on the square under the pointer. */
static void rv_hover(unsigned char id)
{
    static char b[42];
    if (id != G_BOARD) {
        g_message("Move to a square with a dot.");
        return;
    }
    sq_of();
    strcpy(b, m_has(sq) ? "Press " KEY_RET " to place a disc on " : "You can't place a disc on ");
    strcat(b, sq);
    strcat(b, ".");
    g_message(b);
}

/* The other player's move in words: "ann placed a disc on d3 and flipped 2." */
static void rv_event(void)
{
    if (num(w[4]) == (unsigned char)g_seat)
        return;
    if (ev_kind == RP_PASS)
        strcat(g_who(num(w[4])), " passed.");
    else if (ev_kind == RP_PUT && wn > 5) {
        strcat(g_who(num(w[4])), " placed a disc on ");
        strcat(g_last, w[5]);
        strcat(g_last, " and flipped ");
        strcat(g_last, utoa10(wn > 7 ? wn - 7 : 0));
        strcat(g_last, ".");
    }
}

/* The empty board, while the table waits (game.h). */
static void rv_empty(void)
{
    size = 8;
    memset(board, '.', sizeof board);
    count[0] = count[1] = 0;
}

/* The kinds of event the game shows (table.c asks for them while the game runs). */
static const unsigned char kinds[] = {RP_PUT, RP_PASS, 0};

#pragma rodata-name (push, "OVHDR")
const struct game g_reversi = {"reversi", "Reversi", rv_begin, rv_line, rv_draw, rv_click, 0, 0, rv_event, rv_hover,
                               0, 0, rv_empty, kinds};
#pragma rodata-name (pop)
