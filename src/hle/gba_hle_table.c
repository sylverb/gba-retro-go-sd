/* gba_hle_table.c -- which games have a native routine, and loading it.
 *
 * One line per game. On the device each routine is an overlay (ld/gba_core.ld
 * OVERLAY: linked to run at __gba_hle_window in ITCM, stored in gba.xip);
 * gba_hle_select copies the loaded game's into the window. The host links
 * every routine in place and copies nothing. Everything here runs once, at
 * game load: the flash (GBA_COLD).
 */
#include <string.h>
#include "../gpsp/common.h"   /* gpSP's: another common.h is earlier in the path */
#include "gba_hle.h"

#ifndef HOST_BUILD
#define HLE_OVERLAY(n) extern const uint8_t __load_start_gba_hle_##n[], __gba_hle_size_##n[];
HLE_OVERLAY(vrally3)
HLE_OVERLAY(spf2)
HLE_OVERLAY(rzw)
HLE_OVERLAY(mgolf)
HLE_OVERLAY(wcp)
HLE_OVERLAY(thps2)
HLE_OVERLAY(thps3)
HLE_OVERLAY(thps3_ram)
HLE_OVERLAY(thps4)
HLE_OVERLAY(thps4_ram)
HLE_OVERLAY(asteborg)
HLE_OVERLAY(asteborg_ram)
HLE_OVERLAY(maxmod)
extern uint8_t __gba_hle_ram_window[];

/* Code copied into cached RAM: its lines out of the D-cache into memory
 * (DCCMVAC) and the I-cache's old ones dropped (ICIMVAU), a 32-byte line at
 * a time. Here, in the flash: a function in main_gba.o moved the RAM code
 * behind it. */
static GBA_COLD void hle_code_written(const uint8_t *start, uint32_t bytes)
{
    uint32_t a = (uint32_t)(uintptr_t)start & ~31u;
    const uint32_t end = (uint32_t)(uintptr_t)start + bytes;
    __asm volatile("dsb" ::: "memory");
    for (; a < end; a += 32u) {
        *(volatile uint32_t *)0xE000EF68u = a;   /* SCB->DCCMVAC */
        *(volatile uint32_t *)0xE000EF58u = a;   /* SCB->ICIMVAU */
    }
    __asm volatile("dsb\n\tisb" ::: "memory");
}
extern uint8_t __gba_hle_window[];
/* the size is an absolute linker symbol: its "address" is the value */
#define HLE_BYTES(n) __load_start_gba_hle_##n, (uint32_t)(uintptr_t)__gba_hle_size_##n
#else
#define HLE_BYTES(n) 0, 0
#endif

static const gba_hle_desc gba_hle_games[] = {
    /* V-Rally 3: its polygon rasterizer, 0x03003AB0-0x03003D04 in IWRAM */
    { { 'A', 'V', 'R', 'E' }, 0x03003AB0u, 0x258u, hle_vrally3_run, HLE_BYTES(vrally3) },
    /* Super Puzzle Fighter II: its sound mixing loops, 0x03000038-0x03000268,
     * and its line-interrupt dispatcher, 0x03002520-0x0300263C */
    { { 'A', 'Z', '8', 'E' }, 0x03000038u, 0x2608u, hle_spf2_run, HLE_BYTES(spf2) },
    /* WarioWare: Twisted!: its division, 0x03000D38, and its sound mixing
     * loops, 0x030030E0-0x0300381C */
    { { 'R', 'Z', 'W', 'E' }, 0x03000D38u, 0x2AE8u, hle_rzw_run, HLE_BYTES(rzw) },
    /* Mario Golf: Advance Tour: its sound mixing loops (interpolation and
     * output stage), 0x03000A28-0x03000EE8 */
    { { 'B', 'M', 'G', 'E' }, 0x03000A28u, 0x4C0u, hle_mgolf_run, HLE_BYTES(mgolf) },
    /* Wing Commander: Prophecy: its 3D, 0x03002230-0x03002B18 (the vertex
     * transform, the projection, the textured span drawer and the edge
     * walker's loop calling it) */
    { { 'A', 'W', '9', 'E' }, 0x03002230u, 0x8E8u, hle_wcp_run, HLE_BYTES(wcp) },
    /* Tony Hawk's Pro Skater 2: its sound mixing loops and its 3D skater's
     * hottest, 0x030018D8-0x03004300 */
    { { 'A', 'T', 'H', 'E' }, 0x030018D8u, 0x2A28u, hle_thps2_run, HLE_BYTES(thps2) },
    /* Tony Hawk's Pro Skater 3: its triangle drawer and sound mixing loops,
     * 0x03002290-0x03003B08, in ITCM; in the RAM window its back-face test,
     * vertex transform and the loop calling the triangle drawer, from
     * 0x03001EC8, and another mixer loop */
    { { 'A', 'T', '3', 'E' }, 0x03001EC8u, 0x1C40u, hle_thps3_run, HLE_BYTES(thps3), HLE_BYTES(thps3_ram) },
    /* Tony Hawk's Pro Skater 4: its triangle drawer and sound mixing loops
     * in ITCM; in the RAM window its back-face test, vertex transform and
     * the loop calling the triangle drawer; 0x03001964-0x03002DBC */
    { { 'A', 'T', '6', 'E' }, 0x03001964u, 0x1458u, hle_thps4_run, HLE_BYTES(thps4), HLE_BYTES(thps4_ram) },
    /* Demons of Asteborg DX (Butano + Maxmod): its line interrupt's
     * dispatcher, from 0x03001614, its division and 64-bit multiply, and
     * the Maxmod mixer's loops, to 0x03002A18 */
    { { 'S', 'B', 'T', 'P' }, 0x03001614u, 0x1404u, hle_asteborg_run, HLE_BYTES(asteborg), HLE_BYTES(asteborg_ram) },
};

/* A routine found by its code: the Maxmod mixer's loops, wherever the game
 * has them (hle_maxmod.cc). Not when a game's own routine holds the hook --
 * but Demons of Asteborg DX's, which is also armed for the other games
 * with Butano's default code (SBTP): those have the mixer elsewhere and
 * get this one; where it is at that game's place its own stays. */
GBA_COLD int gba_hle_scan(const uint8_t *iwram)
{
    typedef unsigned long long (*hook_fn)(u32, s32, u32);
    uint32_t size = 0, pc;
    if (game_hle_fn && game_hle_fn != (hook_fn)hle_asteborg_run)
        return 0;
    pc = hle_maxmod_find(iwram, &size);
    if (!pc)
        return 0;
    if (game_hle_fn && pc == 0x030026E4u)
        return 1;
#ifndef HOST_BUILD
    memcpy(__gba_hle_window, __load_start_gba_hle_maxmod, (uint32_t)(uintptr_t)__gba_hle_size_maxmod);
    __asm volatile("dsb\n\tisb" ::: "memory");
#endif
    {
        static const char msg[] = "gba: native Maxmod mixer, found at 0x%08x\n";
        printf(msg, (unsigned)pc);
    }
    game_hle_fn = (hook_fn)hle_maxmod_run;
    game_hle_pc = pc;
    game_hle_size = size;
    return 1;
}

GBA_COLD void gba_hle_select(const char *game_code)
{
    game_hle_pc = 0;
    game_hle_size = 0;      /* (pc - game_hle_pc) < 0: never */
    game_hle_fn = 0;
    for (unsigned i = 0; i < sizeof gba_hle_games / sizeof gba_hle_games[0]; i++) {
        const gba_hle_desc *d = &gba_hle_games[i];
        if (memcmp(game_code, d->code, 4) != 0)
            continue;
#ifndef HOST_BUILD
        /* the overlay's bytes to the ITCM window it was linked for */
        memcpy(__gba_hle_window, d->load_start, d->load_size);
        __asm volatile("dsb\n\tisb" ::: "memory");
        /* an array, not a literal: a literal joins the shared string pool at
         * the front of the flash data and moves everything behind it */
        static const char msg[] = "gba: native routine for %.4s, %u bytes in ITCM\n";
        printf(msg, game_code, (unsigned)d->load_size);
        if (d->ram_size) {      /* its second part to the RAM window: cached memory */
            memcpy(__gba_hle_ram_window, d->ram_start, d->ram_size);
            hle_code_written(__gba_hle_ram_window, d->ram_size);
            static const char msg2[] = "gba: native routine for %.4s, %u bytes in RAM\n";
            printf(msg2, game_code, (unsigned)d->ram_size);
        }
#endif
        game_hle_fn = (unsigned long long (*)(u32, s32, u32))d->run;
        game_hle_pc = d->pc;
        game_hle_size = d->size;
        return;
    }
}
