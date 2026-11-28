#!/usr/bin/env python3
"""Ahead-of-time translation of all immutable ROM entry offsets plus measured RAM sites. No ROM opcode fetch at runtime.
RAM code is guarded against the exact compiled instruction bytes. Uncovered sites
fall back in the safe build or fail explicitly in the strict build. This is NOT
an exhaustive reachability proof. Source semantics derived from MIT interpreter.c.
"""
from pathlib import Path
import re, sys, collections, hashlib
ROOT=Path(__file__).resolve().parents[1]
R=ROOT/'recomp/supermarioland-recomp-main/gbrecomp/runtime/src/interpreter.c'
RAM_KEY_BASE = 0x800000  # beyond every supported cartridge ROM offset

def dispatch_type(count):
    return 'uint16_t' if count < 65536 else 'uint32_t'

def load_ops():
    s=R.read_text(); a=s.index('        switch (opcode) {'); b=s.index('            default:',a); body=s[a:b]
    pattern=r'^            (?:case 0x[0-9A-Fa-f]{2}:\s*)+'
    # Don't consume whitespace/newlines across case bodies.
    pattern=r'^            (?:case 0x[0-9A-Fa-f]{2}:[ \t]*)+'
    matches=list(re.finditer(pattern,body,re.M)); ops={}; pending=[]
    for i,m in enumerate(matches):
        pending.extend(int(x,16) for x in re.findall(r'0x([0-9A-Fa-f]{2})',m.group()))
        code=body[m.end():matches[i+1].start() if i+1<len(matches) else len(body)].strip()
        if not code: continue
        for op in pending:ops[op]=code
        pending=[]
    assert len(ops)==256,(len(ops),set(range(256))-ops.keys())
    start=s.index('static const uint8_t OPCODE_CYCLES'); end=s.index('void gb_interpret',start)
    helpers=s[start:end]; helpers=helpers[:helpers.index('#ifdef GB_AOT_PROFILE')] if '#ifdef GB_AOT_PROFILE' in helpers else helpers
    # Macros READ8/READ16 are not used in generated bodies.
    return ops,helpers

def main():
    if len(sys.argv)<2:sys.exit('usage: generate.py output.c [local_trace.txt ...]')
    ops,helpers=load_ops(); mapping=collections.defaultdict(set); skipped=0; rejected=0
    game=Path(sys.argv[1]).stem
    if game not in ('dx','mono','sml2'):sys.exit('output must be dx.c, mono.c or sml2.c')
    g=ROOT/'recomp/supermarioland-recomp-main'/({'mono':'generated','dx':'generated_dx','sml2':'generated_sml2'}[game])/'rom_rom.c'
    rom=bytes(int(x,16) for x in re.findall(r'0x([0-9a-fA-F]{2})\b',g.read_text()))
    if len(rom)>RAM_KEY_BASE: raise ValueError('ROM exceeds AOT address space')
    digest=hashlib.sha256(rom).hexdigest()
    for filename in sys.argv[2:]:
        for line in Path(filename).read_text().splitlines():
            if not line.startswith('AOT '):continue
            bank,pc,op,b,c,halt=map(lambda v:int(v,16),line.split()[1:])
            if halt:skipped+=1;continue
            code=ops[op]; n=3 if 'READ16(ctx)' in code else 2 if 'READ8(ctx)' in code or op==0x10 else 1
            # STOP padding isn't used by the original implementation, still guard it in RAM.
            bytes_=tuple([op,b,c][:n]); key=bank*0x4000+(pc&0x3fff) if pc<0x8000 else RAM_KEY_BASE+pc
            if pc<0x8000 and ((pc&0x3fff)+n>0x4000 or tuple(rom[key:key+n])!=bytes_):
                rejected+=1;continue  # transient bus reads or cross-bank fetches are not immutable code
            if pc>=0x8000 and not (0xa000<=pc<0xe000 or 0xff80<=pc<=0xfffe):
                rejected+=1;continue
            mapping[key].add(bytes_)
    # ROM is immutable: compile every possible instruction start, not only
    # addresses observed in traces. A byte in data is never executed unless the
    # game's actual control flow reaches it. Bank-crossing operands remain guarded.
    profiled=len(mapping)
    for k,op in enumerate(rom):
        code=ops[op]
        n=3 if 'READ16(ctx)' in code else 2 if 'READ8(ctx)' in code or op==0x10 else 1
        if (k&0x3fff)+n<=0x4000:
            mapping[k].add(tuple(rom[k:k+n]))
    for k,v in mapping.items():
        if k<RAM_KEY_BASE and len(v)!=1:raise ValueError(f'conflicting ROM instructions {k:x}: {v}')
    groups=collections.defaultdict(list)
    for k,v in mapping.items():
        if k<RAM_KEY_BASE:groups[next(iter(v))].append(k)
    # Intern identical translated instruction bodies. This keeps address dispatch
    # compact even when every offset of the ROM is covered. No runtime ROM opcode
    # decode: the table is indexed by immutable physical ROM address.
    ordered=sorted(groups.items())
    lookup=[0]*len(rom)
    for i,(data,keys) in enumerate(ordered,1):
        for k in keys:lookup[k]=i
    table=[f'static const {dispatch_type(len(ordered))} rom_dispatch[] = {{']
    for i in range(0,len(lookup),24):table.append(','.join(map(str,lookup[i:i+24]))+',')
    table.append('};')
    def emit_instr(data):
        op=data[0];b=data[1] if len(data)>1 else 0;c=data[2] if len(data)>2 else 0
        code=ops[op].replace('READ16(ctx)',f'(ctx->pc += 2, 0x{b+c*256:04x}u)').replace('READ8(ctx)',f'(ctx->pc++, 0x{b:02x}u)')
        return f'{{ const uint8_t opcode=0x{op:02x}; uint8_t cycles=OPCODE_CYCLES[0x{op:02x}], extra_cycles=0; ctx->pc++; do {{ {code} }} while(0); gb_tick(ctx, cycles+extra_cycles); }}'
    out=['/* Generated AOT: exhaustive within-bank ROM offsets + guarded RAM sites. */',f'/* ROM SHA256: {digest} */','#include "gbrt.h"','#include "gbrt_debug.h"','#include <stdlib.h>',f'#define RAM_KEY_BASE 0x{RAM_KEY_BASE:x}u',helpers,*table,
         '#ifdef GB_AOT_STRICT','extern void gb_aot_missing(GBContext*,uint16_t);','#else','static void gb_aot_missing(GBContext* ctx,uint16_t addr){gb_interpret(ctx,addr);}','#endif',
         '#ifdef GB_AOT_COUNT','unsigned long long gb_aot_hits,gb_aot_misses;','#define HIT() (++gb_aot_hits)','#define MISS() (++gb_aot_misses)','#else','#define HIT() ((void)0)','#define MISS() ((void)0)','#endif',
         'void gb_aot_execute(GBContext* ctx,uint16_t addr){','ctx->pc=addr; gbrt_log_trace(ctx,addr<0x4000?0:ctx->rom_bank,addr);','while(!ctx->stopped){','uint16_t pc=ctx->pc;','if(ctx->halt_bug)goto missing;','/* Bus restrictions and bank mapping must not be bypassed by AOT. */','if(pc<0x8000 && ctx->dma.active)goto missing;','if(pc<0x4000 && ctx->mbc_type>=1 && ctx->mbc_type<=3 && ctx->mbc_mode==1 && ctx->rom_bank_upper)goto missing;','if(pc>=0xe000 && pc<0xfe00){pc-=0x2000;ctx->pc=pc;}','/* Preserve the DMG legacy DMA shortcut, not used by DX. */','#ifndef SML2','if(ctx->model==GB_MODEL_DMG && pc>=0xff80 && pc<=0xfffe && gb_read8(ctx,pc)==0xe0 && gb_read8(ctx,pc+1)==0x46){HIT();gb_write8(ctx,0xff46,ctx->a);gb_ret(ctx);return;}','#endif','uint32_t key=pc<0x4000?pc:pc<0x8000?(uint32_t)ctx->rom_bank*0x4000+(pc&0x3fff):RAM_KEY_BASE+pc;','if(pc<0x8000){if(key>=sizeof(rom_dispatch)/sizeof(rom_dispatch[0]))goto missing;key=rom_dispatch[key];if(!key)goto missing;}','switch(key){']
    for i,(data,keys) in enumerate(ordered,1):
        out.append(f'case {i}: HIT();'+emit_instr(data)+'break;')
    for key,variants in sorted(mapping.items()):
        if key<RAM_KEY_BASE:continue
        out.append(f'case 0x{key:x}:')
        for data in sorted(variants):
            guard=' && '.join(f'gb_read8(ctx,pc+{i})==0x{v:02x}' for i,v in enumerate(data))
            out.append(f'if({guard}){{HIT();{emit_instr(data)}break;}}')
        out.append('goto missing;')
    out.extend(['default: goto missing;','}','}','return;','missing: MISS(); gb_aot_missing(ctx,ctx->pc);','}'])
    Path(sys.argv[1]).write_text('\n'.join(out)+'\n');print(f'{profiled} profiled sites; {len(mapping)} static addresses; {len(ordered)} unique ROM instruction bodies; {sum(len(v) for v in mapping.values())} variants; {skipped} HALT-bug observations skipped; {rejected} invalid/cross-bank observations excluded')
if __name__=='__main__':main()
