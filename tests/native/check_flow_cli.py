import pathlib, random, subprocess, sys, tempfile
exe = pathlib.Path(sys.argv[1]).resolve()
rng = random.Random(4701)
mask = (1 << 64)-1
with tempfile.TemporaryDirectory() as td:
    p = pathlib.Path(td)/'sample.flow'
    def run(mode, x, y):
        return subprocess.run([str(exe),mode,str(p),str(x),str(y)],capture_output=True,text=True,timeout=5)
    count=0
    for _ in range(64):
        a,b = rng.getrandbits(64),rng.getrandbits(64)
        p.write_text(f'xor_y\njz 5\nadd {a}\nmul {b}\nxor_y\nadd_y\n',encoding='ascii')
        for same in (False, True):
            y=rng.getrandbits(64);x=y if same else rng.getrandbits(64)
            want=y if x==y else (((((x^y)+a)*b)&mask)^y)+y
            for mode in ('verify','interpret'):
                result=run(mode,x,y)
                assert result.returncode==0 and int(result.stdout)==(want&mask),result
                count+=1
    for bad in ('jz 0','add -1','add 1\n\n','x'*16385,'xor 18446744073709551616'):
        p.write_text(bad,encoding='ascii');assert run('run',0,0).returncode!=0
    p.write_text('add 1');assert run('run',-1,0).returncode!=0
    assert run('run',1<<64,0).returncode!=0
    assert run('unknown',0,0).returncode!=0
print(f'PASS {count} end-to-end executable process checks; malformed source and input rejected')
