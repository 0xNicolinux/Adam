/* Os dois arquivos do Lua que sorteiam alguma coisa pela hora ou pela memória.
   Com valores fixos, a mesma partida dá sempre o mesmo resultado. */
#define luai_makeseed(L) (0x41u)
#include "lstate.c"

#define l_randomizePivot() (0u)
#include "ltablib.c"
