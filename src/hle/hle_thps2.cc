/* hle_thps2.cc -- Tony Hawk's Pro Skater 2's sound mixing loops and the
 * hottest loops of its 3D skater, run natively (src/hle/hle_loops_body.h).
 *
 * Its range is 0x030018D8-0x03004300 (tools/gba_hle_loops_gen.py thps2 ->
 * hle_thps2.inc): the mixer's output stage and the loops that mix a channel
 * in; the skater's back-face test; a triangle's two halves (their line loops
 * and the lower half's setup); in two layouts, play and the menus. The
 * back-face test's branch is rewritten by the game at each call (bgt or
 * blt): read at each entry.
 */
#define HLE_LOOPS_INC "hle_thps2.inc"
#define HLE_LOOPS_RUN hle_thps2_run
#include "hle_loops_body.h"
