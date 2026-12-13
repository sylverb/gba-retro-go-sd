/* hle_thps3.cc -- Tony Hawk's Pro Skater 3's triangle drawer and sound
 * mixing loops, run natively (src/hle/hle_loops_body.h).
 *
 * Its range is 0x03002290-0x03003B08 (tools/gba_hle_loops_gen.py thps3 ->
 * hle_thps3.inc): the 3D skater's triangle drawer, whole but its return
 * (sort, setup, both halves' lines; in the menus with 128-byte lines, which
 * the game patches in), the mixer's output stage and the loops that
 * mix a channel in, stored or added, forward or backward (the game rewrites
 * their step and branch before each use: those words are read at every
 * entry), in play's layout and the menus'.
 */
#define HLE_LOOPS_INC "hle_thps3.inc"
#define HLE_LOOPS_RUN hle_thps3_run
#define HLE_LOOPS_NEXT hle_thps3_ram_run     /* the loops in the RAM window (hle_thps3_ram.cc) */
#include "hle_loops_body.h"
