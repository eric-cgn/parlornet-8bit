/* ParlorNet's template machine: Backgammon's drawing (core/games/backgammon.c includes it, after its rules
   and their variables, which it reads). It must define, as static functions:
     bg_draw(void)
     mark(unsigned char on)
     col_of(unsigned char p, unsigned char *top), qx(unsigned char h) and QS
   and draw, in the game's area (GAME_TOP to MSG_Y): the points, the bar, the dice and the cube from the rules
   file's variables. mark shows or takes away the chosen point and where it can go. The points are four grids
   of six cells with the ids 0 to 3: the bottom row's two halves (ids 0 and 1) and the top row's (ids 2 and 3),
   each half the left or the right one of the bar, and the cells run left to right. The bar is ID_BAR, the
   tray ID_OFF, and the buttons are ID_A and ID_B. The rules file turns a grid's cell into its point with
   col_of, which gives where the screen shows point p (its column, and in top whether it is in the top row), qx,
   which gives the column of the first point of half h, and QS, the step in columns from one point to the
   next. The other player's steps come queued (bg_event) for the drawing to glide one after another, with four
   checkers and +n on a tall point. The rules file's first comment is the contract, and
   src/c64/draw/backgammon.c is a finished one. */

#define QS 1

static unsigned char qx(unsigned char h)
{
    return h;
}

static unsigned char col_of(unsigned char p, unsigned char *top)
{
    *top = p > 12;
    return 0;
}

static void bg_draw(void)
{
}

static void mark(unsigned char on)
{
    (void)on;
}
