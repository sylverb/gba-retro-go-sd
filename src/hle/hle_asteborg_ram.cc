/* hle_asteborg_ram.cc -- Demons of Asteborg DX's line interrupt, run
 * natively from the RAM window (ld __gba_hle_ram_window): once an
 * interrupt, not a sample, and the ITCM unit (hle_asteborg.cc) has no room
 * for it. hle_asteborg_run hands it the dispatcher's entry.
 */
extern "C" {
#include "../gpsp/common.h"   /* gpSP's: another common.h is earlier in the path */
}
#include "gba_hle.h"

extern "C" unsigned int gba_idle_sidefx;

/* ---------------------------------------------------------------------
 * The line interrupt.
 *
 * The game (Butano's H-Blank effects) takes an HBlank interrupt on nearly
 * every line, 226 a frame: the BIOS entry, its ARM dispatcher in IWRAM
 * (0x03001614: which interrupt; 0x030016C0: acknowledge IF, IME = 0 (swp),
 * system mode with interrupts on, call the handler, back to IRQ mode, IME
 * and SPSR restored) and the handler (0x030013E8: for the lines 0-159, up
 * to six 16-bit and four 32-bit values a line copied from per-line tables
 * to video registers, through two computed jumps). 55-90 instructions an
 * interrupt, a third of what play still interpreted.
 *
 * When the dispatcher is entered (the BIOS's jump) and every check below
 * holds, the whole chain to the dispatcher's last bx lr (the interpreter's:
 * it returns to the BIOS) runs here at once, as the interpreter would run
 * it: the same loads and stores (the I/O ones through read_memory /
 * write_memory), stack writes, mode switches (set_cpu_mode), registers,
 * flags and cycles. IME is 0 from the swp to the chain's last store, made
 * in IRQ mode with interrupts off: no interrupt can be raised inside.
 * Anything else -- another interrupt, a handler or a table that is not the
 * expected one, a destination that is not a video register, too few cycles
 * left in the slice for the whole chain -- declines: the interpreter runs
 * it.
 * --------------------------------------------------------------------- */
#define AB_IRQ_LO   0x03001614u
#define AB_IRQ_END  0x03001740u    /* the dispatcher's bx lr */
#define AB_HANDLER  0x030013E8u
#define AB_IRQ_FNV  0x0F74194Eu    /* 0x030013E8-B0, 0x03001614-3C, 0x030016C0-0x03001744, FNV-1a */
#ifndef HOST_BUILD
static u32 ab_irq_frame __attribute__((section(".gba_tail_bss")));
static u32 ab_irq_ok __attribute__((section(".gba_tail_bss")));
#else
static u32 ab_irq_frame, ab_irq_ok;
#endif

#ifndef HOST_BUILD
__attribute__((noinline, section(".gba_cold_text")))
#else
__attribute__((noinline))
#endif
static u32 ab_irq_check(const u8 *code)
{
  static const u32 r[3][2] = { { AB_HANDLER, 0x030014B4u }, { AB_IRQ_LO, 0x03001640u },
                               { 0x030016C0u, 0x03001748u } };
  u32 h = 2166136261u;
  for (u32 k = 0; k < 3; k++)
    for (u32 a = r[k][0]; a < r[k][1]; a += 4)
      h = (h ^ readaddress32(code, a & 0x7FFF)) * 16777619u;
  ab_irq_frame = frame_counter + 1;
  ab_irq_ok = h == AB_IRQ_FNV;
  return ab_irq_ok;
}

static inline bool ab_wram(u32 a) { return ((a >> 24) - 2) <= 1 && memory_map_read[a >> 15]; }
static inline u32 ab_ld32(u32 a) { return readaddress32(memory_map_read[a >> 15], a & 0x7FFF); }
/* a word store into work RAM, as cpu_store32 there */
static inline void ab_st32(u32 a, u32 v)
{
  *(u32 *)(memory_map_read[a >> 15] + (a & 0x7FFF)) = v;
  gba_idle_sidefx++;
}
/* the stores into I/O, as cpu_store16/32 outside work RAM */
static inline void ab_io16(u32 a, u32 v) { gba_idle_sidefx++; write_memory16(a, (u16)v); }
static inline void ab_io32(u32 a, u32 v) { gba_idle_sidefx++; write_memory32(a, v); }
/* a table's value: fast_read_memory's (aligned and mapped, else the slow read) */
static inline u32 ab_rd16(u32 a)
{
  u8 *map;
  if ((a >> 24) == 0 || (a & 0xF0000001) || !(map = memory_map_read[a >> 15]))
    return (u16)read_memory16(a);
  return readaddress16(map, a & 0x7FFF);
}
static inline u32 ab_rd32(u32 a)
{
  u8 *map;
  if ((a >> 24) == 0 || (a & 0xF0000003) || !(map = memory_map_read[a >> 15]))
    return read_memory32(a);
  return readaddress32(map, a & 0x7FFF);
}
static inline s32 ab_n16(u32 a) { return a < 0x10000000u ? ws_cyc_nseq[a >> 24][0] : 0; }
static inline s32 ab_n32(u32 a) { return a < 0x10000000u ? ws_cyc_nseq[a >> 24][1] : 0; }

static __attribute__((noinline)) uint64_t asteborg_irq(s32 cyc, uint32_t nzcv)
{
  const u8 *code = memory_map_read[0x03000000u >> 15];
  if (!code || reg[CPU_MODE] != MODE_IRQ || !(reg[REG_CPSR] & 0x80))
    return (u32)cyc;
  if (ab_irq_frame == frame_counter + 1 ? !ab_irq_ok : !ab_irq_check(code))
    return (u32)cyc;
  /* the idle skip (or the cheat hook) parked inside the chain: it would act
   * at an instruction run here */
  if (idle_loop_target_pc - AB_HANDLER < 0x360u)
    return (u32)cyc;

  /* the chain's decisions, read first (no side effects) */
  const u32 ieif = read_memory32(0x04000200u);        /* ldr r1, [r0, #0x200]: IE | IF << 16 */
  const u32 act = ieif & (ieif >> 16);
  if (!(act & 2))
    return (u32)cyc;                                  /* not HBlank's */
  if (ab_ld32(0x030060A4u) != AB_HANDLER)             /* ldr r3, [r3]: HBlank's handler */
    return (u32)cyc;
  const u32 sp_irq = reg[REG_SP], lr_irq = reg[REG_LR];
  const u32 sp_sys = REG_MODE(MODE_SYSTEM)[5];
  if (!ab_wram(sp_irq - 12) || !ab_wram(sp_irq - 4) || ((sp_irq - 12) >> 15) != ((sp_irq - 4) >> 15) ||
      (sp_irq & 3) || !ab_wram(sp_sys - 4) || (sp_sys & 3))
    return (u32)cyc;
  /* the handler: the line, and what it copies on it */
  const u32 vcount = read_memory16(0x04000006u) & 0xFFFFu;
  u32 line = (vcount > 0xE2u ? 0xFFFFFFFFu : vcount) + 1;   /* mvnhi r0, #0; add r0, r0, #1 */
  const bool work = line < 0xA0u;
  const u32 P = ab_ld32(0x030014B4u);                 /* its tables' block */
  u32 c16 = 0, c32 = 0;
  u32 e16[6][2], e32[4][2];
  if (work) {
    if (!ab_wram(P) || (P & 3) || (P & 0x7FFF) > 0x8000u - 0x58u)
      return (u32)cyc;
    c16 = ab_ld32(P);
    c32 = ab_ld32(P + 0x34);
    if (c16 > 6 || c32 > 4)
      return (u32)cyc;
    /* the entries, in the order the chains run them (the last first); a
     * destination: a video register, aligned */
    for (u32 k = 0; k < c16; k++) {
      e16[k][0] = ab_ld32(P + 4 + 8 * (c16 - 1 - k));
      e16[k][1] = ab_ld32(P + 8 + 8 * (c16 - 1 - k));
      if (e16[k][1] - 0x04000008u >= 0x58u || (e16[k][1] & 1))
        return (u32)cyc;
    }
    for (u32 k = 0; k < c32; k++) {
      e32[k][0] = ab_ld32(P + 0x38 + 8 * (c32 - 1 - k));
      e32[k][1] = ab_ld32(P + 0x3C + 8 * (c32 - 1 - k));
      if (e32[k][1] - 0x04000008u >= 0x58u || (e32[k][1] & 3))
        return (u32)cyc;
    }
  }

  /* the whole chain's cycles, as the interpreter charges them */
  const s32 F = ws_cyc_seq[3][1];                     /* each instruction's fetch (IWRAM) */
  const s32 BT = ws_cyc_nseq[3][1];                   /* a taken branch (to IWRAM) */
  const s32 I16 = ws_cyc_nseq[4][0], I32 = ws_cyc_nseq[4][1];
  const s32 W16 = ws_cyc_nseq[3][0], W32 = ws_cyc_nseq[3][1];
  const s32 SI = ws_cyc_seq[sp_irq >> 24][1], PS = ws_cyc_seq[3][1];
  s32 cost = 7 * F + I32 + W32 + BT;                  /* the entry: to the bne */
  cost += 22 * F + I16 + 2 * W16 + W32 + 2 * I32 + 3 * SI + ab_n32(sp_sys - 4) + BT;   /* to the bx r3 */
  cost += 7 * F + I16 + BT;                           /* the handler's line test (bxhs lr / the last bx lr) */
  if (work) {
    cost += (7 + 3 * c16 + 6 + 3 * c32) * F + 3 * W32;   /* the literal, the two counts */
    for (u32 k = 0; k < c16; k++)
      cost += 2 * PS + ab_n16(e16[k][0] + 2 * line) + I16;
    for (u32 k = 0; k < c32; k++)
      cost += 2 * PS + ab_n32(e32[k][0] + 4 * line) + I32;
    cost += F;                                        /* the last bx lr (the test's was bxhs, not taken) */
  }
  cost += 10 * F + ab_n32(sp_sys - 4) + 2 * I32 + 3 * SI;   /* back in the dispatcher, to its bx lr */
  if (cyc - cost <= 0)
    return (u32)cyc;                                  /* it would stop inside */

  u32 n = (nzcv >> 3) & 1, z = (nzcv >> 2) & 1, c = (nzcv >> 1) & 1, v = nzcv & 1;
  const u32 MSR_MASK = 0xF00000EFu;                   /* cpsr_masks/spsr_masks, fields f+c, privileged */

  /* the dispatcher, IRQ mode */
  ab_io16(0x04000202u, 2);                            /* strh r2, [r1]: IF acknowledged */
  { u16 *w = (u16 *)(memory_map_read[0x03FFFFF8u >> 15] + (0x03FFFFF8u & 0x7FFF));
    *w = (u16)(*w | 2);                               /* ldrh/orr/strh [r0, #-8]: the BIOS's flags */
    gba_idle_sidefx++; }
  const u32 ime = read_memory32(0x04000208u);         /* swp r1, r1, [r2]: IME = 0 */
  ab_io32(0x04000208u, 0);
  { const u32 saved = REG_SPSR(MODE_IRQ);             /* mrs r2, spsr; push {r1, r2, lr} */
    ab_st32(sp_irq - 12, ime); ab_st32(sp_irq - 8, saved); ab_st32(sp_irq - 4, lr_irq);
    reg[REG_SP] = sp_irq - 12; }
  n = 0; z = 0; c = 1; v = 0;                         /* cmp r3, #0 (the handler's address) */
  u32 cpsr = (reg[REG_CPSR] & 0x0FFFFFFFu) | n << 31 | z << 30 | c << 29 | v << 28;
  u32 r2 = (cpsr & ~0x80u) | 0x1F;                    /* system mode, interrupts on (IME is 0) */
  reg[REG_CPSR] = (r2 & MSR_MASK) | (cpsr & ~MSR_MASK);
  set_cpu_mode(MODE_SYSTEM);
  ab_st32(sp_sys - 4, reg[REG_LR]);                   /* str lr, [sp, #-4]! */
  reg[REG_SP] = sp_sys - 4;

  /* the handler */
  u32 r0, r1, r3;
  { const u32 d = line - 0xA0u;                       /* cmp r0, #0xa0 */
    n = d >> 31; z = d == 0; c = line >= 0xA0u; v = ((line ^ 0xA0u) & (line ^ d)) >> 31; }
  if (!work) {
    r0 = line;
    r1 = 0;                                           /* the swp's */
    r3 = AB_HANDLER;
  } else {
    r0 = line << 1;
    r3 = P + 4;                                       /* past the count, the entries read back down to it */
    r1 = 0x03001468u;
    r2 = c16 * 3;
    for (u32 k = 0; k < c16; k++) {
      r1 = ab_rd16(e16[k][0] + r0);                   /* ldmdb r3!, {r1, r2}; ldrh r1, [r1, r0] */
      r2 = e16[k][1];
      ab_io16(r2, r1);                                /* strh r1, [r2] */
    }
    r3 = P + 0x38;                                    /* add r3, r3, #0x30; ldr r2, [r3], #4; ... */
    r1 = 0x030014B0u;
    r2 = c32 * 3;
    for (u32 k = 0; k < c32; k++) {
      r1 = ab_rd32(e32[k][0] + (r0 << 1));            /* ldr r1, [r1, r0, lsl #1] */
      r2 = e32[k][1];
      ab_io32(r2, r1);                                /* str r1, [r2] */
    }
  }
  (void)r0; (void)r1; (void)r3;

  /* back in the dispatcher, system mode */
  reg[REG_LR] = ab_ld32(sp_sys - 4);                  /* pop {lr} */
  reg[REG_SP] = sp_sys;
  ab_io32(0x04000208u, 0x04000000u);                  /* str r0, [r0, #0x208]: IME bit 0 stays 0 */
  cpsr = (reg[REG_CPSR] & 0x0FFFFFFFu) | n << 31 | z << 30 | c << 29 | v << 28;
  r2 = (cpsr & ~0x1Fu) | 0x92;                        /* IRQ mode, interrupts off */
  reg[REG_CPSR] = (r2 & MSR_MASK) | (cpsr & ~MSR_MASK);
  set_cpu_mode(MODE_IRQ);
  r1 = ab_ld32(sp_irq - 12);                          /* pop {r1, r2, lr} */
  r2 = ab_ld32(sp_irq - 8);
  reg[REG_LR] = ab_ld32(sp_irq - 4);
  reg[REG_SP] = sp_irq;
  REG_SPSR(MODE_IRQ) = (r2 & MSR_MASK) | (REG_SPSR(MODE_IRQ) & ~MSR_MASK);   /* msr spsr_fc, r2 */
  ab_io32(0x04000208u, r1);                           /* str r1, [r0, #0x208]: IME back (I set: no IRQ) */
  reg[0] = 0x04000000u; reg[1] = r1; reg[2] = r2;
  reg[3] = work ? P + 0x38 : AB_HANDLER;
  reg[REG_PC] = AB_IRQ_END;
  cyc -= cost;
  return (u32)cyc | ((u64)(1 | (n << 4) | (z << 3) | (c << 2) | (v << 1)) << 32);
}

extern "C" uint64_t hle_asteborg_ram_run(uint32_t pc, int32_t cycles, uint32_t nzcv)
{
  if (pc != AB_IRQ_LO)
    return (u32)cycles;
  return asteborg_irq(cycles, nzcv);
}
