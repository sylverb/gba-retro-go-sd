/* hle_loops_body.h -- a game's native IWRAM loops (game HLE), the routine
 * around the generated code: included by src/hle/hle_<game>.cc with
 * HLE_LOOPS_INC (its tools/gba_hle_loops_gen.py output), HLE_LOOPS_RUN
 * (its entry's name) and, when the game has a second unit (its RAM part),
 * HLE_LOOPS_NEXT: that unit's entry, given the landings this one does not
 * own.
 *
 * The contract is gba_hle.h's: the interpreter's exact memory accesses,
 * cycle charges and stopping points, so the machine state is the same as
 * the interpreter's. The interpreter calls it when a jump lands in the
 * game's range (gba_hle_table.c); an entry of none of the loops present is
 * declined at once, before anything else (the range holds other code: the
 * routines' entries and returns, ...). Once a frame it finds where each
 * loop's words are (a hash per place, the words the game rewrites left out;
 * a failure too is kept for the frame); at each entry those few words pick
 * the layout. The code runs in the first layout's addresses, an offset from
 * them to the loop's real ones. HLE_LOOPS_BASE (hle_maxmod.cc): a variable
 * added to every place, for code found by a scan, wherever a game has it.
 *
 * A checkpoint at each entry and every 16th instruction runs what follows
 * only when the cycles left exceed the most it can cost (the fetches, taken
 * branches, each access at the wait states of the regions its address can
 * be in, from the registers there: th_c8 / th_c32): no stop
 * (cycles <= 0 after an instruction) can fall in it. Otherwise it returns
 * there and the interpreter goes on; so does a loop's exit. On the device
 * the including unit is an overlay copied to ITCM only for its game
 * (gba_hle_select).
 */
extern "C" {
#include "../gpsp/common.h"   /* gpSP's: another common.h is earlier in the path */
}
#include "gba_hle.h"

extern "C" unsigned int gba_idle_sidefx;

/* the unit's variables: at the end of .bss, or where the unit says */
#ifndef HLE_LOOPS_BSS
#define HLE_LOOPS_BSS ".gba_tail_bss"
#endif

/* The loads (fast_read_memory of cpu.cc: BIOS, unaligned, unmapped through
 * read_memory8/16/32) with their charge, out of line, one call each: the
 * value in the low word, the cycles left in the high (r0:r1), so a call
 * site is a call and two moves (the inline charge took most of the
 * routines' ITCM). */
#define TH_LOAD(name, idx, amask, fast, slow)                                 \
  static __attribute__((noinline)) u64 name(u32 a, s32 cyc)                   \
  {                                                                           \
    u8 *map;                                                                  \
    u32 v;                                                                    \
    if (a < 0x10000000)                                                       \
      cyc -= ws_cyc_nseq[a >> 24][idx];                                       \
    if ((a >> 24) == 0 || (a & (0xF0000000 | (amask))) ||                     \
        !(map = memory_map_read[a >> 15]))                                    \
      v = (u32)(slow);                                                        \
    else                                                                      \
      v = (u32)(fast);                                                        \
    return v | ((u64)(u32)cyc << 32);                                         \
  }
TH_LOAD(th_ldb, 0, 0, readaddress8(map, a & 0x7FFF), (u8)read_memory8(a))
TH_LOAD(th_ldsb, 0, 0, (s32)(s8)readaddress8(map, a & 0x7FFF), (s32)(s8)read_memory8(a))
TH_LOAD(th_ldh, 0, 1, readaddress16(map, a & 0x7FFF), (u16)read_memory16(a))
TH_LOAD(th_ldsh, 0, 1, (s32)(s16)readaddress16(map, a & 0x7FFF), (s32)(s16)read_memory16_signed(a))
TH_LOAD(th_ldw, 1, 3, readaddress32(map, a & 0x7FFF), read_memory32(a))
#undef TH_LOAD

/* The checkpoints' bounds, kept while the wait states are the same
 * (th_wkey: WAITCNT, and the ROM's first entry, 0 before the tables are
 * loaded): per region a byte/halfword access's nonsequential wait states
 * and a word's slower of both kinds; [16] the slowest region's. At the end
 * of .bss: a .data word would move the RAM code after it. */
#ifndef HOST_BUILD
static u32 th_wkey __attribute__((section(HLE_LOOPS_BSS)));
static u8 th_t8[17] __attribute__((section(HLE_LOOPS_BSS)));
static u8 th_t32[17] __attribute__((section(HLE_LOOPS_BSS)));
#else
static u32 th_wkey;
static u8 th_t8[17], th_t32[17];
#endif

/* when the wait states changed: in the flash with the cold code */
#ifndef HOST_BUILD
__attribute__((noinline, section(".gba_cold_text")))
#else
__attribute__((noinline))
#endif
static void th_ws_refresh(u32 key)
{
  th_t8[16] = th_t32[16] = 0;
  for (u32 r = 0; r < 16; r++) {
    u8 w = ws_cyc_nseq[r][1];
    if (ws_cyc_seq[r][1] > w) w = ws_cyc_seq[r][1];
    th_t8[r] = ws_cyc_nseq[r][0];
    th_t32[r] = w;
    if (th_t8[r] > th_t8[16]) th_t8[16] = th_t8[r];
    if (w > th_t32[16]) th_t32[16] = w;
  }
  th_wkey = key;
}

/* a checkpoint's bound for the accesses whose address lies in [a, b] (a
 * range under 16 MB: at most two regions, its ends'); addresses past the
 * regions cost nothing */
static __attribute__((noinline)) s32 th_c8(u32 a, u32 b)
{
  const s32 x = a < 0x10000000u ? th_t8[a >> 24] : 0;
  const s32 y = b < 0x10000000u ? th_t8[b >> 24] : 0;
  return x > y ? x : y;
}

static __attribute__((noinline)) s32 th_c32(u32 a, u32 b)
{
  const s32 x = a < 0x10000000u ? th_t32[a >> 24] : 0;
  const s32 y = b < 0x10000000u ? th_t32[b >> 24] : 0;
  return x > y ? x : y;
}

/* The stores into work RAM (cpu_store8/16/32 there: the caller has tested
 * the address) with their charge and side effect, out of line as the loads:
 * the cycles left come back. */
#define TH_STORE(name, type, idx)                                             \
  static __attribute__((noinline)) s32 name(u32 a, u32 v, s32 cyc)            \
  {                                                                           \
    *(type *)(memory_map_read[a >> 15] + (a & 0x7FFF)) = (type)v;             \
    gba_idle_sidefx++;                                                        \
    return cyc - ws_cyc_nseq[a >> 24][idx];                                   \
  }
TH_STORE(th_stb, u8, 0)
TH_STORE(th_sth, u16, 0)
TH_STORE(th_stw, u32, 1)
#undef TH_STORE

/* The block transfers the interpreter's fast path does (cpu.cc
 * blk_fast_ptr): n words in one 32 KB page, a load from any mapped region
 * (the ROM too), a store into work RAM; the charge n sequential 32-bit
 * accesses, a store n side effects. Low word 1 (done) with the cycles left
 * in the high, or 0: not done, the interpreter does it. */
static __attribute__((noinline)) u64 th_ldm(u32 a, u32 n, u32 *w, s32 cyc)
{
  u8 *p;
  if (a >= 0x10000000u || (a & 0x7FFF) > 0x8000u - 4 * n || !(p = memory_map_read[a >> 15]))
    return 0;
  p += a & 0x7FFF;
  for (u32 k = 0; k < n; k++)
    w[k] = readaddress32(p, 4 * k);
  return 1 | ((u64)(u32)(cyc - (s32)(n * ws_cyc_seq[a >> 24][1])) << 32);
}

static __attribute__((noinline)) u64 th_stm(u32 a, u32 n, const u32 *w, s32 cyc)
{
  if (((a >> 24) - 2) > 1 || (a & 0x7FFF) > 0x8000u - 4 * n)
    return 0;
  u8 *p = memory_map_read[a >> 15] + (a & 0x7FFF);
  for (u32 k = 0; k < n; k++)
    address32(p, 4 * k) = w[k];
  gba_idle_sidefx += n;
  return 1 | ((u64)(u32)(cyc - (s32)(n * ws_cyc_seq[a >> 24][1])) << 32);
}

/* which place each loop's words are at (-1: none), found in frame
 * th_frame - 1;
 * at the end of .bss: a .data word would move the RAM code after it */
#ifndef HOST_BUILD
static u32 th_frame __attribute__((section(HLE_LOOPS_BSS)));
static s8 th_lay[8] __attribute__((section(HLE_LOOPS_BSS)));
#else
static u32 th_frame;
static s8 th_lay[8];
#endif

/* the generated tables read a few words an entry: in the flash
 * (ld .rodata_gba), not the overlay's ITCM */
#ifndef HOST_BUILD
#define TH_FLASH __attribute__((section(".gba_hle_flash_rodata")))
#else
#define TH_FLASH
#endif
#include HLE_LOOPS_INC
static_assert(TH_LOOPS <= sizeof th_lay, "th_lay holds a place per loop");
#ifdef HLE_LOOPS_BASE
#define TH_BASE ((s32)(HLE_LOOPS_BASE))
#else
#define TH_BASE 0
#endif

/* once a frame (the caller tests the frame), failures too: which place
 * (address offset) each loop's words are at, the words the game rewrites
 * left out (they are read at each entry). In the flash with the cold code,
 * so the RAM code keeps its place. */
#ifndef HOST_BUILD
__attribute__((noinline, section(".gba_cold_text")))
#else
__attribute__((noinline))
#endif
static void th_find_layouts(const u8 *code)
{
  for (u32 r = 0; r < TH_LOOPS; r++) {
    th_lay[r] = -1;
    for (u32 k = 0; k < th_noffs[r]; k++) {
      const s32 o = th_offs[r][k] + TH_BASE;
      u32 h = 2166136261u;
      for (u32 a = th_lo[r]; a <= th_hi[r]; a += 4) {
        u32 x = readaddress32(code, (a + o) & 0x7FFF);
        for (u32 j = 0; j < th_nvar[r]; j++)
          if (a == th_vaddr[r][j])
            x = 0;
#ifdef TH_PATCHED
        if (a == TH_PATCHED)
          x &= 0x00FFFFFFu;     // the condition byte the game rewrites
#endif
        h = (h ^ x) * 16777619u;
      }
      if (h == th_mfnv[r][k]) {
        th_lay[r] = (s8)k;
        break;
      }
    }
  }
  th_frame = frame_counter + 1;
}

/* GCC: built -Os (Makefile): it runs from ITCM. */
extern "C" uint64_t HLE_LOOPS_RUN(uint32_t pc, int32_t cycles, uint32_t nzcv)
{
  s32 cyc = cycles;   /* gpSP's s32 (int; int32_t is long on the device) */
  switch (pc - (u32)TH_BASE) {   /* the range holds other code: declined at once */
  TH_ENTRIES
    break;
  default:
#ifdef HLE_LOOPS_NEXT   /* ...or another unit's (the game's RAM part) */
    return HLE_LOOPS_NEXT(pc, cycles, nzcv);
#else
    return (u32)cyc;
#endif
  }
  const u8 *code = memory_map_read[0x03000000u >> 15];
  if (!code)
    return (u32)cyc;
  /* the loop the entry is in, in the layout it is in now: the code runs
   * in the first layout's addresses (cpc), th_o from them to the real ones */
  s32 th_o = 0;
  u32 th_v = 0, cpc = 0, th_r = 0;
  if (th_frame != frame_counter + 1)
    th_find_layouts(code);
  for (; th_r < TH_LOOPS; th_r++) {
    const s32 k = th_lay[th_r];
    if (k < 0)
      continue;
    th_o = th_offs[th_r][k] + TH_BASE;
    cpc = pc - (u32)th_o;
    if (cpc - th_lo[th_r] <= th_hi[th_r] - th_lo[th_r])
      break;
  }
  if (th_r == TH_LOOPS)
    return (u32)cyc;
  /* the layout: the rewritten words as they are now (few, at each entry) */
  for (th_v = 0; th_v < TH_LAYOUTS; th_v++) {
    if (th_lk[th_r][th_v] != th_lay[th_r])
      continue;
    u32 j = 0;
    while (j < th_nvar[th_r] &&
           readaddress32(code, (th_vaddr[th_r][j] + (u32)th_o) & 0x7FFF) == th_vval[th_r][th_v][j])
      j++;
    if (j == th_nvar[th_r])
      break;
  }
  if (th_v == TH_LAYOUTS)
    return (u32)cyc;

#ifdef TH_PATCHED
  /* the branch the game rewrites at each call: blt or bgt now, else declined */
  const u32 th_cond = code[(TH_PATCHED + (u32)th_o + 3) & 0x7FFF];
  if (th_r == TH_PATCHED_LOOP && th_cond != 0xCA && th_cond != 0xBA)
    return (u32)cyc;
  const bool th_cull_lt = th_cond == 0xBA;
#endif

  u32 r0 = reg[0], r1 = reg[1], r2 = reg[2], r3 = reg[3], r4 = reg[4];
  u32 r5 = reg[5], r6 = reg[6], r7 = reg[7], r8 = reg[8], r9 = reg[9];
  u32 r10 = reg[10], r11 = reg[11], r12 = reg[12], r13 = reg[13], r14 = reg[14];
  u32 n = (nzcv >> 3) & 1, z = (nzcv >> 2) & 1, c = (nzcv >> 1) & 1, v = nzcv & 1;
  const s32 F = ws_cyc_seq[3][1];      /* each instruction's fetch (IWRAM) */
  const s32 BT = ws_cyc_nseq[3][1];    /* a taken branch (to IWRAM) */
  const s32 cyc0 = cyc;                /* every instruction charges: ran <=> cyc < cyc0 */
  u32 npc;
  /* the bounds' tables follow the wait states; an access whose address
   * range is not known takes the slowest region's */
  {
    const u32 key = 0x80000000u | ((u32)ws_cyc_nseq[8][0] << 16) | read_ioreg(REG_WAITCNT);
    if (th_wkey != key)
      th_ws_refresh(key);
  }
  const s32 th_b8 = th_t8[16], th_w32 = th_t32[16];

#define WC_LD(fn, a) ({ u64 _r = fn((a), cyc); cyc = (s32)(u32)(_r >> 32); (u32)_r; })
#define LDB(a)   WC_LD(th_ldb, a)
#define LDSB(a)  WC_LD(th_ldsb, a)
#define LDW(a)   WC_LD(th_ldw, a)
#define LDH(a)   WC_LD(th_ldh, a)
#define LDSH(a)  WC_LD(th_ldsh, a)
#define STB(a, val) { cyc = th_stb((a), (val), cyc); }
#define STH(a, val) { cyc = th_sth((a), (val), cyc); }
#define STW(a, val) { cyc = th_stw((a), (val), cyc); }
/* work RAM: the stores cpu_store8/16/32 do there themselves */
#define ST_OK(a) ((((a) >> 24) - 2) <= 1)
#define BLK_LDM(a, n, w) ({ u64 _r = th_ldm((a), (n), (w), cyc); if ((u32)_r) cyc = (s32)(u32)(_r >> 32); (u32)_r; })
#define BLK_STM(a, n, w) ({ u64 _r = th_stm((a), (n), (w), cyc); if ((u32)_r) cyc = (s32)(u32)(_r >> 32); (u32)_r; })
/* a BL's return address, where the code really is */
#define LINK(x)        ((x) + (u32)th_o)
#define EXIT_DONE(nx)  { npc = (nx) + (u32)th_o; goto done; }
#define EXIT(nx)       { npc = (nx) + (u32)th_o; goto done; }
#define WC_CODE
#include HLE_LOOPS_INC
#undef WC_CODE
#undef WC_LD
#undef LDB
#undef LDSB
#undef LDW
#undef LDH
#undef LDSH
#undef STW
#undef BLK_LDM
#undef BLK_STM
#undef ST_OK
#undef STB
#undef STH
#undef LINK
#undef EXIT_DONE
#undef EXIT

done:
  if (cyc == cyc0)                     /* stopped before its first instruction */
    return (u32)cyc;
  reg[0] = r0; reg[1] = r1; reg[2] = r2; reg[3] = r3; reg[4] = r4;
  reg[5] = r5; reg[6] = r6; reg[7] = r7; reg[8] = r8; reg[9] = r9;
  reg[10] = r10; reg[11] = r11; reg[12] = r12; reg[13] = r13; reg[14] = r14;
  reg[REG_PC] = npc;
  return (u32)cyc | ((u64)(1 | (n << 4) | (z << 3) | (c << 2) | (v << 1)) << 32);
}
