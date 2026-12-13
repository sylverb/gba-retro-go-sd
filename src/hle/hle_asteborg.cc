/* hle_asteborg.cc -- Demons of Asteborg DX's sound mixing loops and its
 * division, run natively (src/hle/hle_loops_body.h).
 *
 * The game is built on Butano with the Maxmod sound library, whose mixer
 * runs from IWRAM. tools/gba_hle_loops_gen.py asteborg -> hle_asteborg.inc:
 * the three loops that mix a channel in (6, 8 or 10 samples a pass) and
 * the copy of the mix to the output, 0x030026E4-0x03002A14; one layout (the
 * code does not change).
 *
 * And its unsigned division, 0x0300193C-0x03001B18 (r0 / r1: the quotient
 * in r0, the remainder in r1): 158 calls a frame where a per-line wave
 * effect takes an angle modulo 360 (a loop over the screen's lines at
 * 0x0808E2E0), the frame drops' trigger: asteborg_div below. And its 64-bit
 * multiply, 0x03001B68 (asteborg_mul64). Its line interrupt's dispatcher
 * and handler are in the RAM window (hle_asteborg_ram.cc).
 */
extern "C" {
#include <stdint.h>
}
static uint64_t asteborg_div(uint32_t pc, int32_t cycles, uint32_t nzcv);
extern "C" {
#include "../gpsp/common.h"   /* gpSP's: another common.h is earlier in the path */
}

#define HLE_LOOPS_INC "hle_asteborg.inc"
#define HLE_LOOPS_RUN hle_asteborg_run
#define HLE_LOOPS_NEXT asteborg_div          /* the landings that are not the mixer's */
#include "hle_loops_body.h"

/* the frame + 1 the division's words were last hashed in, and whether they
 * matched; at the end of .bss as the rest */
#ifndef HOST_BUILD
static u32 ab_div_frame __attribute__((section(".gba_tail_bss")));
static u32 ab_div_ok __attribute__((section(".gba_tail_bss")));
#else
static u32 ab_div_frame, ab_div_ok;
#endif
#define AB_DIV_LO  0x0300193Cu
#define AB_DIV_END 0x03001B18u    /* its bx lr: the interpreter's */
#define AB_DIV_FNV 0x26151046u    /* its words but the bx lr's, FNV-1a (ROM 0x10CABE0) */

/* once a frame, a mismatch too: in the flash with the cold code */
#ifndef HOST_BUILD
__attribute__((noinline, section(".gba_cold_text")))
#else
__attribute__((noinline))
#endif
static u32 ab_div_check(const u8 *code)
{
  u32 h = 2166136261u;
  for (u32 a = AB_DIV_LO; a < AB_DIV_END; a += 4)
    h = (h ^ readaddress32(code, a & 0x7FFF)) * 16777619u;
  ab_div_frame = frame_counter + 1;
  ab_div_ok = h == AB_DIV_FNV;
  return ab_div_ok;
}

/* Its 64-bit multiply (r1:r0 * r3:r2 -> r1:r0), 0x03001B68: mul r3, r0, r3;
 * mla r1, r2, r1, r3; umull r0, ip, r2, r0; add r1, r1, ip; then its bx lr,
 * the interpreter's. 400 calls a frame on the world map. Its four words
 * are compared at every call; no memory access, no flags: four fetches. */
#define AB_MUL_LO 0x03001B68u
static uint64_t asteborg_mul64(s32 cyc, uint32_t nzcv)
{
  const u8 *code = memory_map_read[0x03000000u >> 15];
  const s32 F = ws_cyc_seq[3][1];
  if (!code || cyc <= 3 * F ||
      readaddress32(code, 0x1B68) != 0xE0030390u || readaddress32(code, 0x1B6C) != 0xE0213192u ||
      readaddress32(code, 0x1B70) != 0xE08C0092u || readaddress32(code, 0x1B74) != 0xE081100Cu)
    return (u32)cyc;
  const u32 r0 = reg[0], r2 = reg[2];
  const u32 r3 = r0 * reg[3];                 /* mul r3, r0, r3 */
  const u64 p = (u64)r2 * r0;                 /* umull r0, ip, r2, r0 */
  const u32 ip = (u32)(p >> 32);
  reg[1] = r2 * reg[1] + r3 + ip;             /* mla r1, r2, r1, r3; add r1, r1, ip */
  reg[0] = (u32)p; reg[3] = r3; reg[12] = ip;
  reg[REG_PC] = AB_MUL_LO + 16;
  cyc -= 4 * F;
  return (u32)cyc | ((u64)(1 | ((nzcv & 8) << 1) | ((nzcv & 4) << 1) | ((nzcv & 2) << 1) | ((nzcv & 1) << 1)) << 32);
}

/* The division, from its entry, whole: 6 instructions of tests (a zero
 * divisor, a set top bit, a dividend under the divisor: those three go
 * elsewhere and are the interpreter's), 16 that find how many of the 32
 * steps the dividend needs and jump into the chain of them (add pc, pc, r3,
 * lsl #2), then that many steps of 3 (adcs r1, r2, r1, lsl #1; sublo r1,
 * r1, r2; adcs r0, r0, r0), to its bx lr. No memory access, so every
 * instruction costs its fetch (the jump too: cpu.cc charges a data
 * processing write of the PC nothing more). Run only when the slice
 * outlasts all of it but the last instruction; otherwise, or entered
 * anywhere else (after an interrupt), the interpreter runs it. */
static uint64_t asteborg_div(uint32_t pc, int32_t cycles, uint32_t nzcv)
{
  s32 cyc = cycles;
  if (pc == 0x03001614u)                 /* the line interrupt's dispatcher: the RAM unit's */
    return hle_asteborg_ram_run(pc, cycles, nzcv);
  if (pc == AB_MUL_LO)
    return asteborg_mul64(cyc, nzcv);
  if (pc != AB_DIV_LO)
    return (u32)cyc;
  u32 r0 = reg[0], r1 = reg[1];
  if (r1 == 0 || ((r0 | r1) >> 31) || r0 < r1)
    return (u32)cyc;
  const u8 *code = memory_map_read[0x03000000u >> 15];
  if (!code || (ab_div_frame == frame_counter + 1 ? !ab_div_ok : !ab_div_check(code)))
    return (u32)cyc;
  const s32 F = ws_cyc_seq[3][1];
  const u32 ip = r0 | r1;                 /* orrs ip, r0, r1 */
  const u32 r2 = 0u - r1;                 /* rsb r2, r1, #0 */
  u32 r3 = 28;                            /* mov r3, #0x1c */
  r1 = r0 >> 4;                           /* lsr r1, r0, #4 */
  if (!((r2 + (r1 >> 12)) >> 31)) { r3 -= 16; r1 >>= 16; }   /* cmn; subpl; lsrpl */
  if (!((r2 + (r1 >> 4)) >> 31))  { r3 -= 8;  r1 >>= 8; }
  if (!((r2 + r1) >> 31))         { r3 -= 4;  r1 >>= 4; }
  const u32 steps = 32 - r3;              /* the chain is entered r3 steps in */
  const s32 count = 22 + 3 * (s32)steps;  /* instructions to the bx lr */
  if (cyc <= (count - 1) * F)
    return (u32)cyc;
  r0 <<= r3;                              /* lsl r0, r0, r3 */
  u32 c = r0 >> 31;                       /* adds r0, r0, r0 */
  r0 += r0;
  r3 += r3 << 1;                          /* add r3, r3, r3, lsl #1 */
  u32 n = 0, z = 0, v = 0;
  for (u32 k = 0; k < steps; k++) {
    u64 s = (u64)r2 + (r1 << 1) + c;      /* adcs r1, r2, r1, lsl #1 */
    r1 = (u32)s;
    c = (u32)(s >> 32);
    if (!c)                               /* sublo r1, r1, r2 */
      r1 -= r2;
    const u32 x = r0;                     /* adcs r0, r0, r0 */
    s = (u64)x + x + c;
    r0 = (u32)s;
    c = (u32)(s >> 32);
    n = r0 >> 31; z = r0 == 0; v = (x ^ r0) >> 31;
  }
  reg[0] = r0; reg[1] = r1; reg[2] = r2; reg[3] = r3; reg[12] = ip;
  reg[REG_PC] = AB_DIV_END;
  cyc -= count * F;
  return (u32)cyc | ((u64)(1 | (n << 4) | (z << 3) | (c << 2) | (v << 1)) << 32);
}
