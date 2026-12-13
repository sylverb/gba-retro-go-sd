/* hle_thps4_ram.cc -- Tony Hawk's Pro Skater 4's native loops in the RAM
 * window (src/hle/hle_loops_body.h; ld __gba_hle_ram_window), as Tony
 * Hawk's Pro Skater 3's.
 *
 * tools/gba_hle_loops_gen.py thps4_ram -> hle_thps4_ram.inc: the 3D
 * skater's back-face test (its branch rewritten by the game at each call:
 * read at each entry), its vertex transform (another scale in the menus:
 * 8 words) and the loop that calls the triangle drawer (the BL done here,
 * the drawer the ITCM routine's). hle_thps4_run hands it the landings it
 * does not own.
 */
#define HLE_LOOPS_INC "hle_thps4_ram.inc"
#define HLE_LOOPS_RUN hle_thps4_ram_run
#include "hle_loops_body.h"
