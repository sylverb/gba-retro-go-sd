#!/usr/bin/env python3
"""gba_hle_size_report.py -- where a game HLE unit's ITCM bytes go.

  tools/gba_hle_size_report.py build/hle_thps3.o src/hle/hle_thps3.inc

Reads the device object's run function (arm-none-eabi-objdump -d -l: the
object needs line info) and adds each instruction's bytes to the source
line it belongs to; the generated lines (.inc) are grouped by the kind of
statement, the rest by file. For deciding what to shrink in the generator.
"""
import collections, re, subprocess, sys

obj, inc = sys.argv[1], sys.argv[2]
src = open(inc).read().split('\n')
sec = subprocess.run("arm-none-eabi-objdump -h %s | grep -o '\\.text\\.hle_[a-z0-9_]*_run'" % obj,
                     shell=True, capture_output=True, text=True).stdout.split()[0]
out = subprocess.run(['arm-none-eabi-objdump', '-d', '-l', '-j', sec, obj], capture_output=True, text=True).stdout
by = collections.Counter(); cur = ('?', 0); total = 0
for l in out.split('\n'):
    m = re.match(r'^(\S+):(\d+)(?: \(discriminator \d+\))?$', l)
    if m:
        cur = (m[1].split('/')[-1], int(m[2])); continue
    m = re.match(r'^\s*[0-9a-f]+:\s+((?:[0-9a-f]{4} )+)\s', l)
    if m:
        n = 2 * len(m[1].split()); by[cur] += n; total += n


def kind(t):
    t = t.strip()
    if t.startswith('if (cyc <='): return 'checkpoint bound'
    if t.startswith('cyc -='): return 'checkpoint: fetch precharge'
    if t.startswith('case ') and 'goto' in t: return 'entry switch'
    if t.startswith('switch (th_v)') or (t.startswith('case ') and 'break;' in t): return 'layout-variant word'
    if 'BLK_OK' in t or 'BLK_LD_OK' in t: return 'block transfer (LDM/STM)'
    if 'STW(' in t or 'STH(' in t or 'STB(' in t: return 'store'
    if 'LDW(' in t or 'LDB(' in t or 'LDSB(' in t or 'LDH(' in t or 'LDSH(' in t: return 'load'
    if 'goto W_' in t or 'EXIT' in t: return 'branch / exit'
    if '_m = ' in t: return 'long multiply'
    if 'n = ' in t or 'z = ' in t or 'c = ' in t: return 'data processing, sets flags'
    return 'data processing'


kinds = collections.Counter(); cnt = collections.Counter(); files = collections.Counter()
for (f, ln), n in by.items():
    if f.endswith('.inc') and 0 < ln <= len(src):
        k = kind(src[ln - 1]); kinds[k] += n; cnt[k] += 1
    else:
        files[f] += n
print('%s: %d bytes in %s' % (obj, total, sec))
print('generated code by statement kind:')
for k, n in kinds.most_common():
    print('  %-30s %5d bytes  %4d statements  %5.1f bytes each  %4.1f%%' % (k, n, cnt[k], n / cnt[k], n / total * 100))
print('other sources:')
for f, n in files.most_common():
    print('  %-30s %5d bytes  %4.1f%%' % (f, n, n / total * 100))
