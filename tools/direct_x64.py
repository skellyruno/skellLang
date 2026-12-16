"""Opt-in independent Linux x86-64 lowering for verified straight-line u64 IR.
The existing compiler supplies checked source/typed IR; this backend emits
ELF64 relocatables itself, with no LLVM code generation or assembler.
Unsupported signatures, effects, instructions and register pressure reject.
"""
import argparse
import collections
import json
import re
import struct
import subprocess
import tempfile
from pathlib import Path

MASK=(1<<64)-1
ABI=(7,6,2,1,8,9)  # SysV integer argument registers
REGS=(0,10,11,7,6,2,1,8,9)  # caller-saved only
NAME=r'[A-Za-z_][A-Za-z0-9_]*'
VALUE=r'(?:%[A-Za-z0-9_]+|-?[0-9]+)'


def lower(body,args):
    lines=body.strip().splitlines()
    if not lines or lines.pop(0)!='entry:' or len(lines)>128:raise ValueError('direct block budget')
    ins=[];defined=set(args)
    for line in lines:
        line=line.strip()
        m=re.fullmatch(r'(%[A-Za-z0-9_]+) = (add|sub|mul) i64 ('+VALUE+r'), ('+VALUE+r')',line)
        ret=re.fullmatch(r'ret i64 ('+VALUE+r')',line)
        if m and (not ins or ins[-1][0]!='ret'):
            dest,op,a,b=m.groups()
            if dest in defined:raise ValueError('direct SSA duplicate')
            operands=(a,b)
        elif ret and (not ins or ins[-1][0]!='ret'):
            dest=None;op='ret';operands=(ret[1],)
        else:raise ValueError('unsupported direct instruction')
        for v in operands:
            if v.startswith('%'):
                if v not in defined:raise ValueError('direct undefined value')
            elif not -(1<<63)<=int(v)<=MASK:raise ValueError('direct literal range')
        if dest:defined.add(dest)
        ins.append((op,dest,operands))
    if not ins or ins[-1][0]!='ret':raise ValueError('direct return missing')
    uses=collections.Counter(v for _,_,vs in ins for v in vs if v.startswith('%'))
    loc={v:r for v,r in zip(args,ABI) if uses[v]}
    code=bytearray()
    def rex(reg,rm):return 0x48|((reg>>3)<<2)|(rm>>3)
    def move(d,s):
        if d!=s:code.extend((rex(s,d),0x89,0xc0|((s&7)<<3)|(d&7)))
    def literal(r,v):code.extend((0x48|(r>>3),0xb8|(r&7)));code.extend(struct.pack('<Q',int(v)&MASK))
    def free(exclude=()):
        used=set(loc.values())|set(exclude)
        for r in REGS:
            if r not in used:return r
        raise ValueError('direct register pressure')
    def get(v,exclude=()):
        if v.startswith('%'):return loc[v]
        r=free(exclude);literal(r,v);return r
    for op,d,vs in ins:
        if op=='ret':move(0,get(vs[0]));code.append(0xc3);break
        a,b=vs;ra=get(a);rb=get(b,(ra,)) if b!=a else ra
        # Reuse a dead operand, or commute add/mul to reuse a dead right.
        counts=collections.Counter(vs)
        dead=lambda v:not v.startswith('%') or uses[v]==counts[v]
        if dead(a):out=ra
        elif op!='sub' and dead(b):out=rb;ra,rb=rb,ra
        else:out=free((ra,rb));move(out,ra)
        if op=='mul':code.extend((rex(out,rb),0x0f,0xaf,0xc0|((out&7)<<3)|(rb&7)))
        else:code.extend((rex(rb,out),0x01 if op=='add' else 0x29,0xc0|((rb&7)<<3)|(out&7)))
        for v in counts:
            if v.startswith('%'):
                uses[v]-=counts[v]
                if not uses[v]:del loc[v]
        if uses[d]:loc[d]=out
    if len(code)>4096:raise ValueError('direct code budget')
    return bytes(code)


def object_file(functions):
    """ELF64 ET_REL, little endian, EM_X86_64, no relocations or executable stack."""
    text=bytearray();strings=bytearray(b'\0');symbols=bytearray(24)
    for name,code in functions:
        while len(text)%16:text.append(0x90)
        nameoff=len(strings);strings.extend(('sk_direct_'+name+'\0').encode('ascii'))
        symbols.extend(struct.pack('<IBBHQQ',nameoff,0x12,0,1,len(text),len(code)));text.extend(code)
    names=b'\0.text\0.symtab\0.strtab\0.shstrtab\0.note.GNU-stack\0'
    sections=[(b'.text',1,6,16,0,0,0,text),(b'.symtab',2,0,8,24,3,1,symbols),(b'.strtab',3,0,1,0,0,0,strings),(b'.shstrtab',3,0,1,0,0,0,names),(b'.note.GNU-stack',1,0,1,0,0,0,b'')]
    out=bytearray(64);headers=[bytes(64)]
    for name,kind,flags,align,entsize,link,info,data in sections:
        out.extend(bytes((-len(out))%align));offset=len(out);out.extend(data)
        headers.append(struct.pack('<IIQQQQIIQQ',names.index(name+b'\0'),kind,flags,0,offset,len(data),link,info,align,entsize))
    out.extend(bytes((-len(out))%8));shoff=len(out);out.extend(b''.join(headers))
    ident=b'\x7fELF\x02\x01\x01'+bytes(9)
    out[:64]=struct.pack('<16sHHIQQQIHHHHHH',ident,1,62,1,0,0,shoff,0,64,0,0,64,len(headers),4)
    return bytes(out)


def compile_source(compiler,source):
    source=Path(source)
    if source.suffix!='.skell':raise ValueError('plaintext .skell required')
    with source.open('rb') as f:data=f.read(32769)
    if len(data)>32768:raise ValueError('source budget')
    with tempfile.TemporaryDirectory(prefix='skell-direct-') as folder:
        p=Path(folder);src=p/'input.skell';src.write_bytes(data);ir=p/'input.ll'
        model=json.loads(subprocess.check_output([compiler,'inspect',str(src)],timeout=30))
        subprocess.run([compiler,'compile',str(src),str(ir),'--no-opt'],check=True,timeout=30)
        with ir.open('rb') as f:raw=f.read(1048577)
        if len(raw)>1048576:raise ValueError('IR budget')
        text=raw.decode('ascii')
    functions=[]
    for recipe in model['recipes']:
        if not recipe['exported']:continue
        parts=recipe['signature'].split();name=parts[0];types=parts[1:-2]
        if not re.fullmatch(NAME,name) or parts[-2:]!=['->','u64'] or not 1<=len(types)<=6 or any(t!='u64' for t in types):raise ValueError('direct requires exported u64-only signatures')
        matches=re.findall(r'^define i64 @sk_'+re.escape(name)+r'\(([^\n]*)\) \{\n(.*?)^\}',text,re.M|re.S)
        if len(matches)!=1:raise ValueError('direct export body')
        params,body=matches[0];args=['%a'+str(i) for i in range(len(types))]
        if params!=', '.join('i64 '+a for a in args):raise ValueError('direct ABI')
        functions.append((name,lower(body,args)))
    if not functions or len(functions)>32:raise ValueError('direct export budget')
    return object_file(functions)


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--compiler',required=True,type=Path);p.add_argument('source',type=Path);p.add_argument('output',type=Path);a=p.parse_args()
    try:
        if a.output.suffix!='.o':raise ValueError('ELF object .o required')
        obj=compile_source(str(a.compiler.resolve(strict=True)),a.source)
        with a.output.open('xb') as f:f.write(obj)
    except (ValueError,OSError,subprocess.SubprocessError) as e:p.exit(1,'Direct rejected: '+str(e)+'\n')

if __name__=='__main__':main()
