/* ParlorNet's template machine: Checkers's drawing (core/games/checkers.c includes it, after its rules and
   their variables, which it reads). It must define, as static functions:
     ck_draw(void)
     redraw(void)
   and draw, in the game's area (GAME_TOP to MSG_Y): each dark square as sq_want says, round pieces, kings
   marked. The dark squares are eight grids of four cells, one for each row on the screen, with the row (0 at the
   top) as the id, and the buttons are ID_A and ID_B. The rules file's first comment is the contract, and src/c64/draw/checkers.c is a finished one. */

static void ck_draw(void)
{
}

static void redraw(void)
{
}
