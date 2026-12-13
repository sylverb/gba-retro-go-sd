/* hle_maxmod.cc -- the Maxmod sound library's mixing loops, run natively
 * in any game that has them (src/hle/hle_loops_body.h).
 *
 * Maxmod (the sound library of Butano and other homebrew kits) runs its
 * mixer from IWRAM: the three loops that mix a channel in (6, 8 or 10
 * samples a pass) and the copy of the mix to the output. Their words are
 * the same in the games seen (Demons of Asteborg DX, Butano Fighter,
 * Banana Peel Out), at the same distances from each other; only the
 * block's place differs. So the code is Demons of Asteborg DX's
 * (hle_asteborg.inc, tools/gba_hle_loops_gen.py asteborg), run at mm_base
 * from its addresses there.
 *
 * Games are not known by their code (Butano's default, SBTP, is several
 * games'): hle_maxmod_find looks for the loops in IWRAM, called by
 * gba_hle_scan (gba_hle_table.c) from the M4A driver's scan, a few times
 * in a game's first seconds and never once either is found. As every
 * frame after, each loop's words are hashed where it runs.
 */
extern "C" {
#include <stdint.h>
}
/* This unit's variables go behind the RAM window (ld .gba_post_bss), not
 * the end of .bss: there they would move the window, and the code the
 * other games run from it, by 64 bytes. Not zeroed by anyone:
 * hle_maxmod_find sets them all before the routine is armed.
 * mm_base: the mixer's place, from Demons of Asteborg DX's. */
#define HLE_LOOPS_BSS ".gba_post_bss"
#ifndef HOST_BUILD
static int mm_base __attribute__((section(HLE_LOOPS_BSS)));
#else
static int mm_base;
#endif

#define HLE_LOOPS_INC "hle_asteborg.inc"
#define HLE_LOOPS_RUN hle_maxmod_run
#define HLE_LOOPS_BASE mm_base
#include "hle_loops_body.h"

#define MM_FIRST_WORD 0xE4906004u   /* the lowest loop's first: ldr r6, [r0], #4 */

/* Where the loops are in IWRAM (their lowest address, *size to their end),
 * or 0: every place the lowest loop's first word is at, all four hashed
 * there. At game start only: in the flash with the cold code. */
extern "C"
#ifndef HOST_BUILD
__attribute__((section(".gba_cold_text")))
#endif
uint32_t hle_maxmod_find(const uint8_t *iwram, uint32_t *size)
{
  u32 lo = th_lo[0], hi = th_hi[0];
  th_wkey = 0;          /* the bounds' tables: not loaded */
  for (u32 r = 1; r < TH_LOOPS; r++) {
    if (th_lo[r] < lo) lo = th_lo[r];
    if (th_hi[r] > hi) hi = th_hi[r];
  }
  for (u32 o = 0; o + (hi + 4 - lo) <= 0x8000u; o += 4) {
    if (readaddress32(iwram, o) != MM_FIRST_WORD)
      continue;
    mm_base = (int)(0x03000000u + o - lo);
    th_find_layouts(iwram);
    u32 r = 0;
    while (r < TH_LOOPS && th_lay[r] >= 0)
      r++;
    if (r == TH_LOOPS) {
      *size = hi + 4 - lo;
      return 0x03000000u + o;
    }
  }
  mm_base = 0;
  th_frame = 0;         /* nothing found: nothing kept */
  return 0;
}
