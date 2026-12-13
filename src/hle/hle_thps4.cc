/* hle_thps4.cc -- Tony Hawk's Pro Skater 4's triangle drawer and sound
 * mixing loops, run natively (src/hle/hle_loops_body.h).
 *
 * tools/gba_hle_loops_gen.py thps4 -> hle_thps4.inc: the 3D skater's
 * triangle drawer, whole but its returns (in the menus with 128-byte
 * lines, which the game patches in), and the mixer's loops: a channel's
 * four samples a pass into the mix, the mix to the output (in the menus 192
 * bytes higher, the first with other shifts). The landings it does not own
 * go to its RAM part (hle_thps4_ram.cc).
 */
#define HLE_LOOPS_INC "hle_thps4.inc"
#define HLE_LOOPS_RUN hle_thps4_run
#define HLE_LOOPS_NEXT hle_thps4_ram_run     /* the loops in the RAM window */
#include "hle_loops_body.h"
