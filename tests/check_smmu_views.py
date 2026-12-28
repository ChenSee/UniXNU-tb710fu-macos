#!/usr/bin/env python3
"""Run the ArmSmmu4K kit's live-update test on the sources build-tb710fu-a750.py compiles.

usage: check_smmu_views.py KIT_CHECKOUT
The kit's own test models the registers and tables. One expectation differs: unmapping a whole 2 MiB block is now one
TLBIVA (+0x600) instead of an ASID invalidation. Every other expectation (splits, partial 64 KiB runs, faults) stays.
"""
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
import tb710fu_smmu_views as views

# The descriptor bits the kit's external fixture supplies, written out from the LPAE format.
FIXTURE = '''
#include <stdint.h>
uint64_t source_permission_pte(unsigned p,unsigned wb)
{
    uint64_t v=(1u<<11)|(1u<<10)|((uint64_t)(wb?3:2)<<8);   /* nG, AF, inner or outer shareable */
    if(!(p&4))v|=UINT64_C(3)<<53;                            /* not executable */
    if(!(p&8))v|=1u<<6;                                      /* unprivileged */
    if(!(p&2))v|=1u<<7;                                      /* read only */
    if(wb)v|=1u<<2;                                          /* attribute 1: write-back */
    return v;
}
'''
TEST = {
    '    if(at==f.cb+0x620) {CHECK((value>>48)==context.asid);++f.page_tlbi_calls;f.synced=0;}':
        '    if(at==f.cb+0x620 || at==f.cb+0x600) {CHECK((value>>48)==context.asid);'
        'CHECK(at==f.cb+0x620 || !(value&511));++f.page_tlbi_calls;f.synced=0;}',
    'CHECK(result.l2_blocks_unmapped==1 && f.tlbi_calls==1 && !f.page_tlbi_calls);':
        'CHECK(result.l2_blocks_unmapped==1 && !f.tlbi_calls && f.page_tlbi_calls==1);',
}


def view(source, replacements, prefix=''):
    text = source.read_text(encoding='utf-8')
    for old, new in replacements.items():
        if text.count(old) != 1:
            raise SystemExit(f'{source.name}: expected one match, found {text.count(old)} for:\n{old}')
        text = text.replace(old, new)
    return prefix + text


kit = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as tmp:
    out = Path(tmp)
    (out / 'ArmSmmu4KProgram.c').write_text(view(kit / 'ArmSmmu4KProgram.c', views.PROGRAM, views.PROGRAM_PREFIX))
    (out / 'ArmSmmu4KLive.c').write_text(view(kit / 'ArmSmmu4KLive.c', views.LIVE, views.LIVE_PREFIX))
    (out / 'test_live.c').write_text(view(kit / 'test_live.c', TEST))
    (out / 'fixture.c').write_text(FIXTURE)
    binary = out / 'test'
    subprocess.run(['cc', '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                    '-Wno-error=misleading-indentation',   # the kit's own one-line style
                    '-fsanitize=address,undefined', '-I', str(kit),
                    *map(str, sorted(out.glob('*.c'))), str(kit / 'ArmSmmu4K.c'), str(kit / 'ArmSmmu4KContext.c'),
                    str(kit / 'ArmSmmu4KStreams.c'), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
