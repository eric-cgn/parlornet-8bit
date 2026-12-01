/* ParlorNet's template machine: Rummy Tile's drawing (core/games/rummytile.c includes it, after its rules and
   their variables, which it reads). It must define, as static functions:
     rt_draw(void)
     redraw(void)
   and draw, in the game's area (GAME_TOP to MSG_Y): the table's sets as rows and the rack below; each row of sets
   is a grid (the row is its id) with a cell for each tile, each row of the rack a grid (ID_RACK and the row) of
   up to 13 tiles, and the buttons are ID_DONE to ID_DOWN. The rules file's first comment is the contract, and
   src/c64/draw/rummytile.c is a finished one. */

static void rt_draw(void)
{
}

static void redraw(void)
{
}
