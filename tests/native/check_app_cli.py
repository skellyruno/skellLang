import pathlib, random, re, subprocess, sys, tempfile
exe=pathlib.Path(sys.argv[1]).resolve();rng=random.Random(4801);mask=(1<<32)-1

def decode(code):
    x=y=0;pc=0;steps=0
    def read():
        nonlocal pc
        n=int.from_bytes(code[pc:pc+4],'little');pc+=4;return n
    while pc<len(code):
        steps+=1;assert steps<=520
        op=code[pc];pc+=1
        if op==0xb8:x=read()
        elif op==0xba:y=read()
        elif op==0x05:x=(x+read())&mask
        elif op==0x35:x^=read()
        elif op==0x69:assert code[pc]==0xc0;pc+=1;x=(x*read())&mask
        elif op in (1,0x31):assert code[pc]==0xd0;pc+=1;x=(x+y)&mask if op==1 else x^y
        elif op==0x85:
            assert code[pc:pc+3]==bytes((0xc0,0x0f,0x84));pc+=3;delta=read()
            if x==0:pc+=delta
        elif op==0xcd:
            assert code[pc:]==bytes((0x80,0x0f,0x0b));return x
        else:raise AssertionError(op)
    raise AssertionError('no exit')

with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d)/'app.flow'
    for i in range(256):
        a,b=rng.getrandbits(32),rng.getrandbits(32);y=rng.getrandbits(32);x=y if i%2 else rng.getrandbits(32)
        p.write_text(f'xor_y\njz 5\nadd {a}\nmul {b}\nxor_y\nadd_y\n',encoding='ascii')
        out=subprocess.check_output([str(exe),str(p),str(x),str(y)],text=True)
        code=bytes(map(int,re.search(r'\{([0-9,]+)\}',out)[1].split(',')))
        expected=int(re.search(r'expected=([0-9]+)u',out)[1]);want=y if x==y else (((((x^y)+a)*b)&mask)^y)+y
        assert expected==decode(code)==(want&mask)
    for bad in ('jz 0','add -1','add 1\n\n','x'*16385):
        p.write_text(bad,encoding='ascii');assert subprocess.run([str(exe),str(p),'0','0'],capture_output=True).returncode!=0
    p.write_text('add 1',encoding='ascii');assert subprocess.run([str(exe),str(p),str(1<<32),'0'],capture_output=True).returncode!=0
print('PASS 256 application emissions, independent instruction decoding and arithmetic oracle; malformed inputs rejected')
