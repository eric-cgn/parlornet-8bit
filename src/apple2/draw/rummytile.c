/* ParlorNet on the Apple IIe and IIgs: Rummy Tile's table and rack (core/games/rummytile.c includes it). A
   tile is its color letter and number, with a bar in its color underneath on a color monitor. */
#include "apple2.h"
#define TY 10                           /* the table's first row */
#define RH 11                           /* a row: 10 lines of tile, 1 apart */
#define BTY 100                         /* the buttons */
#define RY 111                          /* the rack */
static const unsigned char tile_fill[] = {F_ORANGE, F_BLUE, F_WHITE, F_GREEN, F_VIOLET};

static void draw_tile(unsigned char x, unsigned char y, unsigned char t, unsigned char chosen)
{
    static char b[4];
    ui_rect(x, y, 3, RH, F_BLACK);
    if (t == 0xFF)
        return;
    tile_name(b, t);
    if (chosen)
        ui_ink(F_BLACK, F_WHITE);
    hg_x = x;
    hg_y = y;
    hgr_char(b[0]);
    hgr_char(b[1] ? b[1] : ' ');
    hgr_char(b[1] && b[2] ? b[2] : ' ');
    ui_ink(F_WHITE, F_BLACK);
    if (!mono)
        ui_rect(x, y + 8, 3, 2, tile_fill[t >> 4]);
    else
        ui_rect(x, y + 9, 3, 1, F_GREY);
    /* a line at the tile's left edge, so that tiles side by side stay apart */
    hg_px = x * 7;
    hg_y = y;
    hg_h = 10;
    hgr_vline();
}

static void draw_table(void)
{
    unsigned char r, i, k;
    for (r = 0; r < ROWS; ++r) {
        k = top + r;
        ui_rect(0, TY + r * RH, 40, RH, F_BLACK);
        if (k >= nsets)
            continue;
        hg_x = 0;
        hg_y = TY + r * RH;
        /* a set that is not valid: !; one made or changed this turn: * */
        hgr_char((set_k[k] & 0x7F) == 'x' ? '!' : set_k[k] & 0x80 ? '*' : ' ');
        for (i = 0; i < set_n[k]; ++i)
            draw_tile(1 + 3 * i, TY + r * RH, set_t[k][i], tsel_k == k && tsel_p == i);
    }
    if (nsets > ROWS) {
        static char b[12];
        strcpy(b, utoa10(top + 1));
        strcat(b, "-");
        strcat(b, utoa10(top + ROWS < nsets ? top + ROWS : nsets));
        strcat(b, "/");
        strcat(b, utoa10(nsets));
        ui_textn(31, BTY, b, 9);
    }
}

static void draw_rack(void)
{
    unsigned char i;
    ui_rect(0, RY, 40, 3 * RH, F_BLACK);
    for (i = 0; i < nrack; ++i)
        draw_tile((i % 13) * 3, RY + (i / 13) * RH, rack[i], rsel[i]);
}

static void info(void)
{
    static char b[42];
    unsigned char s;
    strcpy(b, "Pool ");
    strcat(b, utoa10(pool));
    for (s = 0; s < g_seats && s < 4; ++s) {
        strcat(b, s == g_turn && !g_over ? " >" : "  ");
        strncat(b, g_name(s), 6);
        strcat(b, " ");
        strcat(b, gone[s] ? "-" : utoa10(cnt[s]));
    }
    ui_textn(0, RY + 3 * RH + 2, b, 40);
    b[0] = 0;
    if (g_myturn) {
        if (tp_code == 'n')
            strcpy(b, "Nothing played. End takes a tile.");
        else {
            strcpy(b, utoa10(tp_n));
            strcat(b, tp_n == 1 ? " tile played" : " tiles played");
            if (tp_pts[0] != '-') {
                strcat(b, " for ");
                strcat(b, tp_pts);
            }
            strcat(b, tp_code == 'o' ? ". End keeps them." : tp_code == 's' ? ". A set is not valid."
                          : tp_code == 'm' ? ". A meld needs 30." : tp_code == 'j' ? ". A joker needs its tile." : ".");
        }
    }
    ui_textn(0, MSG_Y - 9, b, 40);
}

static void rt_draw(void)
{
    unsigned char r;
    if (g_full) {
        for (r = 0; r < ROWS; ++r)
            ui_grid(2, TY + r * RH - 1, 6, RH, SETMAX, 1, r);
        for (r = 0; r < 3; ++r)
            ui_grid(0, RY + r * RH - 1, 6, RH, 13, 1, ID_RACK + r);
        ui_button(0, BTY, "End", ID_DONE);
        ui_button(6, BTY, "Undo", ID_UNDO);
        ui_button(12, BTY, "Reset", ID_RESET);
        ui_button(19, BTY, "New", ID_NEW);
        ui_button(24, BTY, "Split", ID_SPLIT);
        ui_target(71, BTY, 4, 8, ID_UP);
        ui_target(75, BTY, 4, 8, ID_DOWN);
    }
    if (top && top >= nsets)
        top = nsets > ROWS ? nsets - ROWS : 0;
    /* a row of places has a cell for each tile of its set (one for the first place of an empty set), a row of the
       rack one for each tile there, and none when it is empty */
    for (r = 0; r < ROWS; ++r)
        ui_cols(r, top + r < nsets ? (set_n[top + r] ? set_n[top + r] : 1) : 0);
    for (r = 0; r < 3; ++r)
        ui_cols(ROWS + r, nrack > r * 13 ? (nrack - r * 13 > 13 ? 13 : nrack - r * 13) : 0);
    draw_table();
    draw_rack();
    hg_x = 35;
    hg_y = BTY;
    hgr_text(nsets > ROWS ? " ^ v" : "    ");
    /* ^ and v, the last two targets, are out of use while they are not shown */
    ui_cols(ROWS + 3 + 5, nsets > ROWS);
    ui_cols(ROWS + 3 + 6, nsets > ROWS);
    info();
}

static void redraw(void)
{
    ui_hide();
    rt_draw();
    ui_show();
}
