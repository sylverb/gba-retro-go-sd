/* hle_thps3_ram.cc -- Tony Hawk's Pro Skater 3's native loops that do not
 * fit its ITCM routine (hle_thps3.cc), run from the RAM window
 * (src/hle/hle_loops_body.h; ld __gba_hle_ram_window).
 *
 * tools/gba_hle_loops_gen.py thps3_ram -> hle_thps3_ram.inc: the 3D
 * skater's back-face test (its branch rewritten by the game at each call:
 * read at each entry), its vertex transform (another scale in the menus:
 * 8 words), the loop that calls the triangle drawer (the BL done here, the
 * drawer the ITCM routine's), and the mixer's loop adding two samples a
 * word. hle_thps3_run hands it the landings it does not own. Fetched
 * through the I-cache, not a TCM: the less hot loops.
 */
#define HLE_LOOPS_INC "hle_thps3_ram.inc"
#define HLE_LOOPS_RUN hle_thps3_ram_run
#include "hle_loops_body.h"
