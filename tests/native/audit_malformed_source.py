"""Deterministic bounded malformed-source audit; not an external security review."""
import json
import random
import subprocess
import sys
import tempfile
from pathlib import Path

VALID=b'skelly rune 2\nskell recipe mix with a as u64, b as u64 yields u64\nskell return a+b\nskell end\nreveal mix\nawaken\n'


def audit(compiler,report=None):
    rng=random.Random(40021);invalid=[]
    # Guaranteed illegal bytes anywhere, including comments and line edges.
    for i in range(128):
        pos=rng.randrange(len(VALID)+1);c=rng.choice([0,1,7,11,12,27,31,128,192,255]);invalid.append(VALID[:pos]+bytes([c])+VALID[pos:])
    for size in (32769,65536,131072):invalid.append(VALID+b'#'+b'x'*size)
    invalid.extend([b'',b'skelly rune 9\nawaken\n',VALID.replace(b'a+b',b'a+'),VALID.replace(b'a+b',b'unknown'),VALID.replace(b'a+b',b'root(a)'),VALID.replace(b'a+b',b'a+true'),VALID.replace(b'a+b',b'a/'),VALID.replace(b'a+b',b'mix(a,b)'),VALID.replace(b'awaken',b'awaken\nreveal mix'),VALID.replace(b'reveal mix',b'reveal nonexistent'),VALID.replace(b'skell end',b''),VALID.replace(b'skelly rune 2',b'skelly rune 1')])
    for i in range(48):
        invalid.append(VALID.replace(b'a+b',b'('+b'('*i+b'a+b'))
    mutated=[]
    for i in range(256):
        source=bytearray(VALID)
        for _ in range(1+rng.randrange(4)):
            pos=rng.randrange(len(source)+1);op=rng.randrange(3)
            if op==0:source[pos:pos]=bytes([rng.randrange(32,127)])
            elif op==1 and pos<len(source):del source[pos]
            elif pos<len(source):source[pos]=rng.randrange(32,127)
        mutated.append(bytes(source))
    counts={'guaranteed_rejected':0,'mutated_rejected':0,'mutated_accepted':0,'valid_controls':0,'exclusive_preserved':0,'encrypted_rejected':0}
    with tempfile.TemporaryDirectory(prefix='skell-malformed-') as folder:
        p=Path(folder);src=p/'input.skell';out=p/'out.ll'
        def command(action,path=src):
            args=[compiler,action,str(path)]+([str(out)] if action=='compile' else [])
            r=subprocess.run(args,capture_output=True,timeout=5)
            assert r.returncode in (0,1),(action,r.returncode,r.stderr[:120])
            if action=='compile':assert out.exists()==(r.returncode==0)
            return r.returncode
        for i,data in enumerate(invalid+mutated+[VALID]):
            src.write_bytes(data)
            checked=command('check');compiled=command('compile')
            assert checked==compiled,(i,checked,compiled)
            if i<len(invalid):
                assert compiled==1,(i,data[:120]);counts['guaranteed_rejected']+=1
            elif i<len(invalid)+len(mutated):counts['mutated_accepted' if compiled==0 else 'mutated_rejected']+=1
            else:assert compiled==0;counts['valid_controls']+=1
            if out.exists():out.unlink()
        # Exclusive output protection and no implicit decrypt, even valid text.
        src.write_bytes(VALID);out.write_bytes(b'preserve existing artifact')
        r=subprocess.run([compiler,'compile',str(src),str(out)],capture_output=True,timeout=5)
        assert r.returncode==1 and out.read_bytes()==b'preserve existing artifact';counts['exclusive_preserved']+=1;out.unlink()
        enc=p/'input.skellenc';enc.write_bytes(VALID)
        assert command('check',enc)==1 and command('compile',enc)==1;counts['encrypted_rejected']+=2
    print('PASS malformed source audit:',counts,flush=True)
    if report:Path(report).write_text(json.dumps(counts,indent=2))

if __name__=='__main__':audit(str(Path(sys.argv[1]).resolve()),sys.argv[2] if len(sys.argv)>2 else None)
