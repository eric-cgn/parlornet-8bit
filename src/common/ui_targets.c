/* ParlorNet: the machine-neutral part of the screen kit (core/machine.h), shared by every machine: the
   variables, the table of grids and the nearest cell in a direction, and waiting for a key. Plain C on
   machine.h alone, so a port on any processor can build it as it is.

   Everything the pointer can rest on is a grid, a button being a grid of one cell. An entry of the table has
   its left edge in half columns and its top edge in lines, the size of one cell, its columns and rows (two
   nibbles) and the id the screen gave it. A grid with no columns is out of use.

   Positions are bytes that wrap round: a grid may start a little left of the screen's edge (the dots of Dots
   and Boxes do, their first cell being half a spacing either side of the dot), its edge then a number just
   below 256, and every distance from it comes out right. */
#include "machine.h"

unsigned char mono;
unsigned char t_n, t_cur = 255, t_c, t_r;
unsigned char t_x[MAXE], t_y[MAXE], t_w[MAXE], t_h[MAXE], t_rc[MAXE], t_id[MAXE];
unsigned char t_hx, t_hy;
unsigned char ui_clicked;
unsigned char ui_hasmouse;
unsigned char ui_retkey;
unsigned char ui_unlit;
unsigned char ui_tie;

unsigned char ui_grid(unsigned char x, unsigned char y, unsigned char w, unsigned char h, unsigned char cols,
                      unsigned char rows, unsigned char id)
{
    if (t_n >= MAXE)
        return 255;
    t_x[t_n] = x;
    t_y[t_n] = y;
    t_w[t_n] = w;
    t_h[t_n] = h;
    t_rc[t_n] = cols << 4 | rows;
    t_id[t_n] = id;
    return t_n++;
}

unsigned char ui_target(unsigned char x, unsigned char y, unsigned char w, unsigned char h, unsigned char id)
{
    return ui_grid(x, y, w, h, 1, 1, id);
}

void ui_cols(unsigned char i, unsigned char n)
{
    t_rc[i] = n << 4 | (t_rc[i] & 15);
}

unsigned char ui_find(unsigned char id)
{
    unsigned char i;
    for (i = 0; i < t_n; ++i)
        if (t_id[i] == id)
            return i;
    return 255;
}

/* The cell of one axis: n cells of width w and d from the grid's edge, or 255 outside them. */
static unsigned char cell_at(unsigned char d, unsigned char w, unsigned char n)
{
    static unsigned char c;
    for (c = 0; d >= w; ++c) {
        d -= w;
        if (c + 1 == n)
            return 255;
    }
    return c;
}

/* The entry with the point (hx half columns, y lines) in one of its cells, its cell in t_c and t_r; or 255. */
unsigned char ui_hit(unsigned char hx, unsigned char y)
{
    static unsigned char i, c, r;
    for (i = 0; i < t_n; ++i) {
        if (!(t_rc[i] >> 4))
            continue;
        c = cell_at(hx - t_x[i], t_w[i], t_rc[i] >> 4);
        r = cell_at(y - t_y[i], t_h[i], t_rc[i] & 15);
        if (c != 255 && r != 255) {
            t_c = c;
            t_r = r;
            return i;
        }
    }
    return 255;
}

/* Make cell (c, r) of entry i the current one, or its nearest cell when the grid has changed. */
void ui_cell(unsigned char i, unsigned char c, unsigned char r)
{
    unsigned char n = t_rc[i] >> 4;
    t_cur = i;
    t_c = c < n ? c : n ? n - 1 : 0;
    n = t_rc[i] & 15;
    t_r = r < n ? r : n ? n - 1 : 0;
}

/* The middle of the current cell, in t_hx (half columns) and t_hy (lines). */
void ui_where(void)
{
    static unsigned char k;
    t_hx = t_x[t_cur] + (t_w[t_cur] >> 1);
    for (k = 0; k < t_c; ++k)
        t_hx += t_w[t_cur];
    t_hy = t_y[t_cur] + (t_h[t_cur] >> 1);
    for (k = 0; k < t_r; ++k)
        t_hy += t_h[t_cur];
}

/* The next cell in the direction of an arrow key: the next one in the current grid, and at its edge the nearest
   other entry's cell (along the key plus three times sideways, the first entry when two are as near). The entry,
   with its cell in t_c and t_r, or 255 (and t_c and t_r as they were).

   For each entry and each axis (0 columns, 1 rows) it picks the cell whose middle is nearest the current
   cell's: among those past it along the key's axis (the first one, to the right or below, or the last one, to
   the left or above), and any along the other axis. The lower cell wins when two are as near, the higher with
   ui_tie. */
unsigned char __fastcall__ ui_nearest(unsigned char key)
{
    static unsigned int d, best;
    static unsigned char i, a, k, m, w, p, n, mode, bd, bk, bi, bc, br, mv, dir, dd;
    static unsigned char cell[2], away[2];
    if (t_cur >= t_n) {
        t_c = t_r = 0;
        return t_n ? 0 : 255;
    }
    mv = key == K_UP || key == K_DOWN;
    dir = key == K_RIGHT || key == K_DOWN ? 1 : 2;
    ui_where();
    bi = 255;
    best = 0xFFFFU;
    for (i = 0; i < t_n; ++i) {
        if (!(t_rc[i] >> 4))
            continue;
        for (a = 0; a < 2; ++a) {
            n = a ? t_rc[i] & 15 : t_rc[i] >> 4;
            w = a ? t_h[i] : t_w[i];
            m = (a ? t_y[i] : t_x[i]) + (w >> 1);
            p = a ? t_hy : t_hx;
            mode = a == mv ? dir : 0;
            bk = bd = 255;
            for (k = 0; k < n; ++k, m += w) {
                if ((mode == 1 && m <= p) || (mode == 2 && m >= p))
                    continue;
                dd = m > p ? m - p : p - m;
                if (dd < bd || (dd == bd && ui_tie)) {
                    bd = dd;
                    bk = k;
                }
            }
            cell[a] = bk;
            away[a] = bd;
        }
        if (cell[0] == 255 || cell[1] == 255)
            continue;
        d = mv ? (unsigned int)away[0] * (3 * COL_PX) + (unsigned int)away[1] * 2 : (unsigned int)away[0] * COL_PX + (unsigned int)away[1] * 6;
        if (i == t_cur || d < best) {       /* a next cell in this grid comes first */
            best = d;
            bi = i;
            bc = cell[0];
            br = cell[1];
            if (i == t_cur)
                break;
        }
    }
    if (bi != 255) {
        t_c = bc;
        t_r = br;
    }
    return bi;
}

void ui_wait_key(void)
{
    while (!kbd_get())
        ;
}
