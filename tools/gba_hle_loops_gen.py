#!/usr/bin/env python3
"""gba_hle_loops_gen.py -- generate a game's native IWRAM loops (game HLE).

  tools/gba_hle_loops_gen.py thps2 <Tony Hawk's Pro Skater 2 (USA, Europe).gba> > src/hle/hle_thps2.inc
  tools/gba_hle_loops_gen.py thps3 <Tony Hawk's Pro Skater 3 (USA, Europe).gba> > src/hle/hle_thps3.inc
  tools/gba_hle_loops_gen.py thps3_ram <the same> > src/hle/hle_thps3_ram.inc

For games that run their hot loops from ARM code copied to IWRAM, possibly
in several layouts (GAMES below): the loops' words are decoded
(tools/gba_hle_armgen.py) into C once, in the first layout's addresses (the
"canonical" ones). A layout is an address offset per loop, its words from a
ROM copy plus the words the game patches in; the words that differ between
layouts are decoded each way and chosen at run time (th_v). Each frame the
routine (src/hle/hle_loops_body.h) finds which layout each loop's words are
in (hash), and an entry is matched against the loops present.

The interpreter's exact charges: a checkpoint at each loop's start, every
branch target and every Kth instruction (16, or the game's) runs what follows only when the
cycles left exceed the most it can cost (seg_bound: each access at the
wait states of the regions its address can be in; no stop, cycles <= 0 after
an instruction, can fall in it), else it returns there and the interpreter goes on; so does a loop's
exit. The routines' entries and returns outside the loops stay the
interpreter's.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gba_hle_armgen as ag                         # noqa: E402
from gba_hle_armgen import *   # noqa: E402,F401,F403

# Per game: the layouts' names; the loops: (lo, hi) in the first layout's
# addresses, and per layout (address offset, ROM offset of lo's word[,
# {canonical address: word the game patches in}]) or None (not there); a
# branch whose condition byte the game rewrites at each call (or None).
GAMES = {
    # Tony Hawk's Pro Skater 2 (ATHE): in play the mixer's loops at
    # 0x03002CC8-0x03002FE4, the skater's back-face test at 0x030018D8, its
    # triangle drawer at 0x030041C0 (lines 64 bytes apart); in the menus the
    # same mixer loops 4 or 8 bytes higher, the same back-face test, and a
    # triangle drawer 0x130 bytes lower whose lines are 128 bytes apart (its
    # two `add sl, sl, #imm`: 0x80, not 0x40). 39% of its instructions in
    # play (2026-12-05).
    'thps2': dict(
        layouts=('play', 'menu'),
        loops=[
            (0x03002CC8, 0x03002CF4, [(0, 0x37068), (4, 0x37068)]),      # mixer: 16-bit mix -> 8-bit output, clipped
            (0x03002E4C, 0x03002E70, [(0, 0x371BC), (8, 0x371BC)]),      # mixer: a channel stored, forward
            (0x03002F38, 0x03002F64, [(0, 0x372A8), (8, 0x372A8)]),      # mixer: a channel added, forward
            (0x03002FB4, 0x03002FE4, [(0, 0x37324), (8, 0x37324)]),      # ... backward
            (0x030018D8, 0x030019A0, [(0, 0x7FF4A8), (0, 0x7FF4A8)]),    # the skater's back-face test
            # a triangle's two halves: from its last setup branch's target
            # through the upper half's lines, the lower half's setup and its lines
            (0x030041C0, 0x030042FC, [(0, 0x598), (-0x130, 0xDD0)]),
        ],
        # (the mixer's fourth loop, a channel stored backward, ran in neither)
        # The back-face test's branch (bgt) the game rewrites at each call: its
        # condition byte 0xCA (bgt) or 0xBA (blt), chosen by a flag (0x030018CC:
        # strb r8, [pc, #0x5b]). Read at every entry (th_cull_lt); the hashes
        # leave that byte out.
        patched=(0x0300192C, 0xCA, 0xBA),
        vram_stm=False,     # its block stores go to work RAM
    ),
    # Tony Hawk's Pro Skater 3 (AT3E): its triangle drawer at 0x03002290 (a
    # textured span a line; in the menus the game patches in 128-byte lines), its mixer's loops at 0x0300339C-0x03003AF4 (in the menus
    # only the output stage and the stored loop, this one 188 bytes higher;
    # the menus' other mixer loops are assembled elsewhere). The triangle
    # drawer was 40-50% of its instructions in play and the menus
    # (2026-12-05).
    'thps3': dict(
        # the mixer's loops step forward or backward through a sample: the
        # game rewrites the step (add/sub r2, r2, r8) and the loop's branch
        # (blt/bgt) before each use
        layouts=('play', 'menu', 'play, backward', 'menu, backward'),
        loops=[
            # the triangle drawer, whole but its return: sort, setup, the
            # upper half's lines, the lower half's setup and lines
            (0x03002290, 0x03002580, [(0, 0x7FCFC4),
                                      (0, 0x7FCFC4, {0x030022E0: 0xE08AA38C,    # add sl, sl, ip, lsl #7
                                                     0x0300246C: 0xE28AA080,    # add sl, sl, #0x80
                                                     0x03002578: 0xE28AA080}),
                                      None, None]),
            (0x0300339C, 0x030033C0, [(0, 0x49378), (0, 0x49378), None, None]),   # mixer: 16-bit mix -> 8-bit output, clipped
            # mixer: a channel stored
            (0x03003A14, 0x03003A48, [(0, 0x49590), (188, 0x49590),
                                      (0, 0x49590, {0x03003A28: 0xE0422008, 0x03003A38: 0xCAFFFFF5}),
                                      (188, 0x49590, {0x03003A28: 0xE0422008, 0x03003A38: 0xCAFFFFF5})]),
            # mixer: a channel added
            (0x03003A4C, 0x03003A84, [(0, 0x495C8), (188, 0x495C8),
                                      (0, 0x495C8, {0x03003A68: 0xE0422008, 0x03003A78: 0xCAFFFFF3}),
                                      (188, 0x495C8, {0x03003A68: 0xE0422008, 0x03003A78: 0xCAFFFFF3})]),
            # (its loop adding two samples a word, 0x03003AA8, ~2%: no room)
        ],
        patched=None,
        vram_stm=False,     # its block stores go to the stack
        # the triangle's sort and setup: long, straight, few accesses; fewer
        # checkpoints fit it in the window
        k_spans=[(0x03002290, 0x030023A0, 80)],
    ),
    # Tony Hawk's Pro Skater 3, the loops that did not fit its ITCM routine:
    # they run from RAM (a second overlay, behind .bss; hle_thps3.cc hands it
    # the entries it does not own). The skater's back-face test (its branch
    # rewritten at each call, as Tony Hawk's Pro Skater 2's), the vertex
    # transform (in the menus another scale: 8 words) and the loop calling the
    # triangle drawer; the mixer's loop adding two samples a word.
    'thps3_ram': dict(
        layouts=('play', 'menu'),
        loops=[
            (0x03001EC8, 0x03001F4C, [(0, 0x7FCBFC), (0, 0x7FCBFC)]),    # the back-face test
            (0x03001F80, 0x03002184, [(0, 0x7FCCB4),                     # the vertex transform
                                      (0, 0x7FCCB4, {0x03001FB0: 0xE0897BC7, 0x03001FD8: 0xE08A7BC7,
                                                     0x03002058: 0xE08A7BC7, 0x0300207C: 0xE0897BC7,
                                                     0x030020AC: 0xE0897BC7, 0x030020D4: 0xE08A7BC7,
                                                     0x03002150: 0xE08A7BC7, 0x03002178: 0xE0897BC7})]),
            (0x030021AC, 0x0300220C, [(0, 0x7FCEE0), (0, 0x7FCEE0)]),    # each face to the triangle drawer (BL)
            (0x03003AA8, 0x03003AF4, [(0, 0x49624), None]),              # mixer: a channel added, two samples a word
        ],
        patched=(0x03001F18, 0xCA, 0xBA),
        vram_stm=False,
    ),
    # Tony Hawk's Pro Skater 4 (AT6E): the same engine again. Its triangle
    # drawer at 0x03001D28 (one line loop for both halves; in the menus
    # 128-byte lines, two words patched in) and its mixer's loops (four
    # samples a pass; in the menus 192 bytes higher, the main one with other
    # shifts), in ITCM; 62% of its instructions in play with thps4_ram's
    # (2026-12-07).
    'thps4': dict(
        layouts=('play', 'menu'),
        loops=[
            # the triangle drawer, whole but its returns
            (0x03001D28, 0x03001F94, [(0, 0x7EEE24),
                                      (0, 0x7EEE24, {0x03001D78: 0xE08AA38C,    # add sl, sl, ip, lsl #7
                                                     0x03001F00: 0xE28AA080})]),  # add sl, sl, #0x80
            # mixer: a channel's four samples into the mix
            (0x03002C9C, 0x03002CF8, [(0, 0x48814),
                                      (192, 0x48814, {0x03002CE8: 0xE089912B,    # add sb, sb, fp, lsr #2
                                                      0x03002CEC: 0xE08AA128})]),  # add sl, sl, r8, lsr #2
            (0x03002B94, 0x03002C88, [(0, 0x48530), (192, 0x48530)]),   # mixer: the mix to the output
        ],
        patched=None,
        vram_stm=False,
        k_spans=[(0x03001D28, 0x03001E70, 80)],   # the triangle's sort and setup: straight
    ),
    # ...and in the RAM window: the skater's back-face test (its branch
    # rewritten at each call), the vertex transform (another scale in the
    # menus: 8 words) and the loop calling the triangle drawer.
    'thps4_ram': dict(
        layouts=('play', 'menu'),
        loops=[
            (0x03001964, 0x030019E8, [(0, 0x7EEA60), (0, 0x7EEA60)]),    # the back-face test
            (0x03001A1C, 0x03001C20, [(0, 0x7EEB18),                     # the vertex transform
                                      (0, 0x7EEB18, {0x03001A4C: 0xE0897BC7, 0x03001A74: 0xE08A7BC7,
                                                     0x03001AF4: 0xE08A7BC7, 0x03001B18: 0xE0897BC7,
                                                     0x03001B48: 0xE0897BC7, 0x03001B70: 0xE08A7BC7,
                                                     0x03001BEC: 0xE08A7BC7, 0x03001C14: 0xE0897BC7})]),
            (0x03001C4C, 0x03001CAC, [(0, 0x7EED48), (0, 0x7EED48)]),    # each face to the triangle drawer (BL)
        ],
        patched=(0x030019B4, 0xCA, 0xBA),
        vram_stm=False,
    ),
    # Demons of Asteborg DX (SBTP; Butano + Maxmod): the Maxmod mixer's loops
    # in IWRAM, one layout (the code does not change): three that mix a
    # channel in (8, 6 or 10 samples a pass, two per multiply) and the copy
    # of the mix to the output. ~30% of its instructions in play
    # (2026-12-07).
    'asteborg': dict(
        layouts=('play',),
        loops=[
            (0x03002890, 0x03002908, [(0, 0x10CBB34)]),    # mixer: 6 samples a pass
            (0x030026E4, 0x03002770, [(0, 0x10CB988)]),    # the mix to the output
            (0x03002924, 0x03002A14, [(0, 0x10CBBC8)]),    # mixer: 10 samples a pass
            (0x030027E0, 0x0300287C, [(0, 0x10CBA84)]),    # mixer: 8 samples a pass
        ],
        patched=None,
        vram_stm=False,
    ),
}

game = GAMES[sys.argv[1]]
LAYOUTS = game['layouts']
LOOPS = game['loops']
if os.environ.get('HLE_LOOPS_ONLY'):    # debugging: these loops only
    LOOPS = [LOOPS[int(i)] for i in os.environ['HLE_LOOPS_ONLY'].split(',')]
PATCHED, PATCH_GT, PATCH_LT = game['patched'] or (None, None, None)
K = 16                    # a checkpoint at least every K instructions...
KSPAN = game.get('k_spans', [])   # ...but (lo, hi, k) in these straight-line stretches
ag.VRAM_STM = game.get('vram_stm', True)   # block stores into VRAM natively too
ag.BL_OUT = True         # a BL out of the loops: done here, its target interpreted
ag.BLK_OOL = True        # block transfers through the body's helpers
ag.BLK_LD_ANY = True     # e.g. THPS2's back-face test reads its faces from the ROM

rom = open(sys.argv[2], 'rb').read()


def rw(ro, lo, a):
    o = ro + (a - lo)
    return struct.unpack('<I', rom[o:o + 4])[0]


# the words, per layout, in canonical addresses
words = [{} for _ in LAYOUTS]
for lo, hi, lay in LOOPS:
    for l, v in enumerate(lay):
        if v:
            for a in range(lo, hi + 4, 4):
                words[l][a] = rw(v[1], lo, a)
            for a, x in (v[2] if len(v) > 2 else {}).items():
                assert lo <= a <= hi
                words[l][a] = x
W0 = words[0]
in_range = lambda a: any(r[0] <= a <= r[1] for r in LOOPS)
lab = lambda a: 'W_%04x' % (a & 0xFFFF)

for lo, hi, lay in LOOPS:
    moved = any(v and v[0] for v in lay)
    for a in range(lo, hi + 4, 4):
        op = W0[a]
        # a loop that moves is position-independent: no PC-relative
        # transfer, no BL (r14 = an address)
        if moved:
            assert not ((op >> 26) & 3 == 1 and (op >> 16) & 0xF == 15), hex(a)
        # a BL only out of the loops (armgen BL_OUT)
        assert not ((op >> 25) & 7 == 5 and op & (1 << 24) and in_range(b_target(a, op))), hex(a)
        for l in range(1, len(LAYOUTS)):
            if a in words[l] and words[l][a] != op and a != PATCHED:
                # data processing alike in cost, or a branch's condition only
                x = words[l][a]
                assert cost(x) == cost(op) and ((op >> 25) & 7 not in (4, 5) or
                                                ((op >> 25) & 7 == 5 and not (x ^ op) & 0x0FFFFFFF)), hex(a)

targets = set(r[0] for r in LOOPS)
for a, op in W0.items():
    if (op >> 25) & 7 == 5:
        t = b_target(a, op)
        if in_range(t):
            targets.add(t)
        if op & (1 << 24) and in_range(a + 4):
            targets.add(a + 4)    # where the callee's return comes back


REGN = ['r%d' % i for i in range(15)]


def seg_bound(seg, targets):
    """the most the instructions seg can cost: their fetches and taken
    branches, and each access at the wait states of the region(s) its
    address can be in. A register is followed from its value at the
    checkpoint (its name there and an offset range) through mov, add/sub of
    an immediate and writebacks; a conditional update, or one a forward
    branch may skip, widens the range; any other write makes it unknown. An
    access through a followed base and an offset range under 16 MB lies in
    at most two regions: those of its range's ends (th_c8 / th_c32); any
    other, the slowest region's (th_b8 / th_w32)."""
    trk = {i: (i, 0, 0) for i in range(15)}       # reg -> (origin, lo, hi) | None
    skip_until = None                               # a forward branch's target
    terms = {}                                      # (kind, origin|addr) -> [lo, hi, count]
    unk = {'8': 0, '32': 0}
    nbr = 0

    def access(kind, base, olo, ohi, n=1):
        if base == 'pc':
            key = (kind, 'abs')
            t = terms.setdefault((kind, olo), [olo, olo, 0])
            t[2] += n
            return
        b = trk.get(base)
        if b is None or olo is None or (b[2] + ohi) - (b[1] + olo) >= 1 << 24:
            unk[kind] += n
            return
        t = terms.setdefault((kind, b[0]), [b[1] + olo, b[2] + ohi, 0])
        t[0] = min(t[0], b[1] + olo); t[1] = max(t[1], b[2] + ohi); t[2] += n

    def setd(r, val, maybe):
        if r == 15:
            return
        if val is None or trk.get(r) is None:
            trk[r] = None if (val is None or not maybe) else trk[r] and None
            if val is not None and not maybe:
                trk[r] = val
            return
        if maybe:
            old = trk[r]
            if old[0] != val[0]:
                trk[r] = None
            else:
                trk[r] = (old[0], min(old[1], val[1]), max(old[2], val[2]))
        else:
            trk[r] = val

    for a in seg:
        if skip_until is not None and a >= skip_until:
            skip_until = None
        alts = sorted({words[l][a] for l in range(len(LAYOUTS)) if a in words[l]}) if a != PATCHED else [W0[a]]
        op = W0[a]
        cond_maybe = (op >> 28) != 0xE or skip_until is not None or len(alts) > 1
        top = (op >> 25) & 7
        if top == 5:                                   # B / BL
            nbr += 1
            t = b_target(a, op)
            if t > a and t in seg:
                skip_until = t if skip_until is None else max(skip_until, t)
            continue
        if (op & 0x0FFFFFF0) == 0x012FFF10:            # BX
            nbr += 1
            continue
        if top == 4:                                   # LDM/STM
            pbit, ubit, wbit, lbit = (op >> 24) & 1, (op >> 23) & 1, (op >> 21) & 1, (op >> 20) & 1
            rn, lst = (op >> 16) & 0xF, op & 0xFFFF
            n = bin(lst).count('1')
            olo, ohi = ((4 if pbit else 0), 4 * n - (0 if pbit else 4)) if ubit else (-4 * n + (0 if pbit else 4), (-4 if pbit else 0))
            access('32', rn, olo, ohi, n)
            if wbit and trk.get(rn) is not None:
                d = 4 * n if ubit else -4 * n
                o = trk[rn]
                setd(rn, (o[0], o[1] + d, o[2] + d), cond_maybe)
            if lbit:
                for i in range(15):
                    if lst >> i & 1:
                        trk[i] = None
            continue
        if top in (2, 3) or ((op & 0x0E000090) == 0x00000090 and (op >> 5) & 3 and top == 0):
            half = top == 0
            pbit, ubit, wbit, lbit = (op >> 24) & 1, (op >> 23) & 1, (op >> 21) & 1, (op >> 20) & 1
            rn, rd = (op >> 16) & 0xF, (op >> 12) & 0xF
            if half:
                kind = '8'
                imm = ((op >> 4) & 0xF0) | (op & 0xF) if (op >> 22) & 1 else None
                rng = (imm, imm) if imm is not None else (None, None)
            else:
                kind = '8' if (op >> 22) & 1 else '32'
                if not (op >> 25) & 1:
                    imm = op & 0xFFF
                    rng = (imm, imm)
                else:
                    imm = None
                    typ, amt = (op >> 5) & 3, (op >> 7) & 0x1F
                    rng = (0, (1 << (32 - amt)) - 1) if (typ == 1 and amt >= 9) else (None, None)
            lo_, hi_ = rng
            if lo_ is not None and not ubit:
                lo_, hi_ = -hi_, -lo_
            if rn == 15:
                assert pbit and imm is not None
                access(kind, 'pc', a + 8 + (imm if ubit else -imm), None)
            elif pbit:
                access(kind, rn, lo_, hi_)
            else:
                access(kind, rn, 0, 0)
            # writeback, then the loaded register
            if (wbit or not pbit) and rn != 15:
                if lo_ is not None and trk.get(rn) is not None:
                    o = trk[rn]
                    setd(rn, (o[0], o[1] + lo_, o[2] + hi_), cond_maybe)
                else:
                    trk[rn] = None
            if lbit:
                trk[rd] = None
            continue
        if top in (0, 1):
            if (op & 0x0F0000F0) == 0x00000090 or (op & 0x0F8000F0) == 0x00800090:   # MUL/MLA, long multiplies
                trk[(op >> 16) & 0xF] = None
                if (op >> 23) & 1:
                    trk[(op >> 12) & 0xF] = None
                continue
            opc = (op >> 21) & 0xF
            rn, rd = (op >> 16) & 0xF, (op >> 12) & 0xF
            if opc in (8, 9, 10, 11):                  # TST/TEQ/CMP/CMN: no register
                continue
            val = None
            if len(alts) == 1 and (op >> 25) & 1 and opc in (2, 4):     # SUB/ADD rd, rn, #imm
                imm, rot = op & 0xFF, ((op >> 8) & 0xF) * 2
                v = ((imm >> rot) | (imm << (32 - rot))) & 0xFFFFFFFF if rot else imm
                if v < 1 << 24 and trk.get(rn) is not None:
                    o = trk[rn]
                    d = v if opc == 4 else -v
                    val = (o[0], o[1] + d, o[2] + d)
            elif len(alts) == 1 and opc == 13 and not (op >> 25) & 1 and not (op & 0xFF0):   # MOV rd, rm
                val = trk.get(op & 0xF)
            if val is None:
                trk[rd] = None
            else:
                setd(rd, val, cond_maybe)
            continue
        raise SystemExit('seg_bound: unknown op %08x at %08x' % (op, a))
    parts = ['%d * F' % len(seg), '%d * BT' % nbr]
    for (kind, org), (lo, hi, n) in sorted(terms.items(), key=str):
        if isinstance(org, int) and org >= 0x100:      # an absolute address: a PC literal,
            # in IWRAM with the code (F, BT: its sequential / nonsequential
            # 32-bit wait states; their sum bounds either, and a byte's)
            assert lo >> 24 == 3
            parts.append('%d * (F + BT)' % n)
        else:
            parts.append('%d * th_c%s(%s %s %du, %s %s %du)' % (
                n, kind, REGN[org], '+' if lo >= 0 else '-', abs(lo), REGN[org], '+' if hi >= 0 else '-', abs(hi)))
    if unk['8']:
        parts.append('%d * th_b8' % unk['8'])
    if unk['32']:
        parts.append('%d * th_w32' % unk['32'])
    return '(' + ' + '.join(parts) + ')'


def masked(a, x):
    return x & 0x00FFFFFF if a == PATCHED else x


out = []
w = out.append
w('/* Generated by tools/gba_hle_loops_gen.py %s: do not edit. */' % sys.argv[1])
w('#ifndef WC_CODE')
w('#define TH_LOOPS %d' % len(LOOPS))
w('#define TH_LAYOUTS %d' % len(LAYOUTS))
if PATCHED:
    w('#define TH_PATCHED 0x%08Xu   /* its condition byte: the game\'s, at each call */' % PATCHED)
# Per loop: the words that differ between its layouts (the ones the game
# rewrites: read at every entry, they pick the layout), its places (address
# offsets: once a frame, the rest of its words there hashed with those left
# out) and per layout its place and those words' values.
VAR, OFFS, MFNV, LK, VVAL = [], [], [], [], []
for lo, hi, lay in LOOPS:
    present = [l for l, v in enumerate(lay) if v]
    va = sorted(a for a in range(lo, hi + 4, 4) if a != PATCHED and
                len({words[l][a] for l in present}) > 1)
    offs = []
    for l in present:
        if lay[l][0] not in offs:
            offs.append(lay[l][0])
    mf = []
    for o in offs:
        hs = {fnv([0 if a in va else masked(a, words[l][a]) for a in range(lo, hi + 4, 4)])
              for l in present if lay[l][0] == o}
        assert len(hs) == 1     # a place's layouts differ only in those words
        mf.append(hs.pop())
    VAR.append(va); OFFS.append(offs); MFNV.append(mf)
    LK.append([offs.index(v[0]) if v else -1 for v in lay])
    VVAL.append([[words[l][a] for a in va] if lay[l] else [0] * len(va) for l in range(len(LAYOUTS))])
NOFF = max(len(o) for o in OFFS)
NVAR = max(1, max(len(v) for v in VAR))
pad = lambda xs, n, z: list(xs) + [z] * (n - len(xs))
w('/* per loop: canonical [lo, hi]; its places (address offsets) and there its')
w(' * words\' FNV-1a with the rewritten ones left out; those words\' canonical')
w(' * addresses; per layout its place (-1: not in it) and those words */')
w('#define TH_NOFF %d' % NOFF)
w('#define TH_NVAR %d' % NVAR)
w('static const u32 th_lo[TH_LOOPS] TH_FLASH = { %s };' % ', '.join('0x%08Xu' % r[0] for r in LOOPS))
w('static const u32 th_hi[TH_LOOPS] TH_FLASH = { %s };' % ', '.join('0x%08Xu' % r[1] for r in LOOPS))
w('static const u8 th_noffs[TH_LOOPS] TH_FLASH = { %s };' % ', '.join('%d' % len(o) for o in OFFS))
w('static const s16 th_offs[TH_LOOPS][TH_NOFF] TH_FLASH = { %s };' % ', '.join(
    '{ %s }' % ', '.join('%d' % x for x in pad(o, NOFF, 0)) for o in OFFS))
w('static const u32 th_mfnv[TH_LOOPS][TH_NOFF] TH_FLASH = { %s };' % ', '.join(
    '{ %s }' % ', '.join('0x%08Xu' % x for x in pad(m, NOFF, 0)) for m in MFNV))
w('static const u8 th_nvar[TH_LOOPS] TH_FLASH = { %s };' % ', '.join('%d' % len(v) for v in VAR))
w('static const u32 th_vaddr[TH_LOOPS][TH_NVAR] TH_FLASH = { %s };' % ', '.join(
    '{ %s }' % ', '.join('0x%08Xu' % x for x in pad(v, NVAR, 0)) for v in VAR))
w('static const s8 th_lk[TH_LOOPS][TH_LAYOUTS] TH_FLASH = { %s };' % ', '.join(
    '{ %s }' % ', '.join('%d' % x for x in k) for k in LK))
w('static const u32 th_vval[TH_LOOPS][TH_LAYOUTS][TH_NVAR] TH_FLASH = { %s };' % ', '.join(
    '{ %s }' % ', '.join('{ %s }' % ', '.join('0x%08Xu' % x for x in pad(vv, NVAR, 0)) for vv in r)
    for r in VVAL))
# every entry of every layout, absolute: the landings that are not are
# declined before anything else (the range holds other code)
absolute = set()
for lo, hi, lay in LOOPS:
    for v in lay:
        if v:
            absolute |= {t + v[0] for t in targets if lo <= t <= hi}
w('#define TH_ENTRIES %s' % ' '.join('case 0x%08Xu:' % t for t in sorted(absolute)))
if PATCHED:
    w('#define TH_PATCHED_LOOP %d   /* the loop holding it */' %
      next(i for i, r in enumerate(LOOPS) if r[0] <= PATCHED <= r[1]))
w('#else')
w('  switch (cpc) {')
for t in sorted(targets):
    w('  case 0x%08Xu: goto %s;' % (t, lab(t)))
w('  default: return (u32)cyc;')
w('  }')
for lo, hi, lay in LOOPS:
    addrs = list(range(lo, hi + 4, 4))
    cps = set()
    run = 0
    for a in addrs:
        k = next((x[2] for x in KSPAN if x[0] <= a <= x[1]), K)
        if a in targets or run >= k:
            cps.add(a)
            run = 0
        run += 1
    live = live_flags(W0, addrs, cps)
    cl = sorted(cps)
    for a in addrs:
        if a in cps:
            nxt = next((c for c in cl if c > a), hi + 4)
            seg = [x for x in addrs if a <= x < nxt]
            if a in targets:
                w('%s:' % lab(a))
            wst = seg_bound(seg, targets)
            w('  if (cyc <= %s) EXIT(0x%08Xu);' % (wst, a))
            w('  cyc -= %d * F;' % len(seg))
            seg_end = nxt
        rem = sum(1 for x in addrs if a <= x < seg_end)
        dec = lambda op: decode(a, op, in_range, lab, live=live[a], rem=rem)
        if a == PATCHED:
            w('  if (th_cull_lt) { %s } else { %s }' % (dec((W0[a] & 0x00FFFFFF) | PATCH_LT << 24),
                                                       dec((W0[a] & 0x00FFFFFF) | PATCH_GT << 24)))
            continue
        alts = sorted({words[l][a] for l in range(len(LAYOUTS)) if a in words[l]})
        if len(alts) == 1:
            w('  %s' % dec(W0[a]))
            continue
        # the layouts' words differ here: each its own
        w('  switch (th_v) {')
        for l in range(len(LAYOUTS)):
            if a in words[l]:
                w('  case %d: %s break;' % (l, dec(words[l][a])))
        w('  }')
    w('  EXIT(0x%08Xu);' % (hi + 4))
w('#endif')
print('\n'.join(out))
