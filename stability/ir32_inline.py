"""Generate experimental AOT-only inline helpers from the unchanged runtime."""
from pathlib import Path
import re

ALU=('gb_add8','gb_adc8','gb_sub8','gb_sbc8','gb_and8','gb_or8','gb_xor8','gb_cp8','gb_inc8','gb_dec8','gb_add16','gb_add_sp','gb_ld_hl_sp_n')

def make_header(runtime,output):
    source=Path(runtime).read_text()
    lines=['#pragma once','#include "gbrt.h"','#ifdef SML_INLINE_ALU']
    for name in ALU:
        m=re.search(r'^(?:void|uint8_t) '+name+r'\([^)]*\)\s*\{[^}]*\}',source,re.M)
        if not m:raise ValueError('Cannot extract flat ALU helper '+name)
        lines.append('static inline __attribute__((always_inline)) '+m[0].replace(name+'(','sml_inline_'+name+'(',1))
        lines.append('#define '+name+' sml_inline_'+name)
    lines+=['#endif','#ifdef SML_INLINE_MEMORY',r"""
/* Only HRAM and fixed WRAM have no I/O, mapper, debug or timing side effects.
 * HRAM stays accessible during OAM DMA; fixed WRAM does not.
 * All other accesses use the unchanged external implementation. */
static inline __attribute__((always_inline)) uint8_t sml_inline_read8(GBContext *ctx,uint16_t addr){
    if(addr>=0xff80 && addr<0xffff)return ctx->hram[addr-0xff80];
    if(addr>=0xc000 && addr<0xd000 && !ctx->dma.active)return ctx->wram[addr-0xc000];
    return gb_read8(ctx,addr);
}
static inline __attribute__((always_inline)) void sml_inline_write8(GBContext *ctx,uint16_t addr,uint8_t value){
    if(addr>=0xff80 && addr<0xffff){ctx->hram[addr-0xff80]=value;return;}
    if(addr>=0xc000 && addr<0xd000 && !ctx->dma.active){ctx->wram[addr-0xc000]=value;return;}
    gb_write8(ctx,addr,value);
}
#define gb_read8 sml_inline_read8
#define gb_write8 sml_inline_write8
""",'#endif']
    Path(output).write_text('\n'.join(lines)+'\n')
