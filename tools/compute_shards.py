"""Artifact-based bounded computation across trusted independent runners.
Fixed public task; no remote code, arbitrary commands, or network credentials.
Missing/invalid shards are recomputed locally only when recovery is requested.
"""
import argparse,hashlib,json,platform,re,subprocess,sys,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from benchmarks.bit_orbit import emit

SIZE=512
MASK=(1<<64)-1
SOURCE=emit((0,1,63))
SOURCE_HASH=hashlib.sha256(SOURCE.encode()).hexdigest()
NODE=r'''const fs=require('node:fs');const e=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(process.argv[1]))).exports;const a=JSON.parse(fs.readFileSync(process.argv[2]));console.log(JSON.stringify(a.map(([n,x])=>BigInt.asUintN(64,e.jump(BigInt(n),BigInt(x))).toString())));'''


def identity(run,revision):
    if not re.fullmatch(r'[A-Za-z0-9-]{1,64}',run) or not re.fullmatch(r'[a-f0-9]{40}',revision):raise ValueError('job identity')


def inputs(slot):
    if type(slot) is not int or slot not in (0,1):raise ValueError('shard slot')
    return [[str((i*6364136223846793005+1442695040888963407)&MASK),str((i*11400714819323198485+0x9e3779b97f4a7c15)&MASK)] for i in range(slot*SIZE,(slot+1)*SIZE)]


def oracle(n,x):
    # Independently construct row images and square matrices over GF(2).
    # The input counts are full-width, not truncated by the generated proof.
    return row_power(n,x)


def rows():
    base=[(1<<j)^(1<<((j+1)%64))^(1<<((j-1)%64)) for j in range(64)];out=[base]
    for _ in range(63):
        base=[combine(base,r) for r in base];out.append(base)
    return out


def combine(m,r):
    z=0
    while r:
        bit=r&-r;z^=m[bit.bit_length()-1];r^=bit
    return z


POWERS=rows()


def row_power(n,x):
    for k,m in enumerate(POWERS):
        if n>>k&1:x=sum(((r&x).bit_count()&1)<<i for i,r in enumerate(m))
    return x


def work(compiler,slot,run,revision):
    identity(run,revision);a=inputs(slot)
    with tempfile.TemporaryDirectory(prefix='skell-shard-') as folder:
        p=Path(folder);src=p/'job.skell';wasm=p/'job.wasm';data=p/'input.json'
        src.write_bytes(SOURCE.encode());data.write_text(json.dumps(a),encoding='utf-8')
        subprocess.run([compiler,'compile',str(src),str(wasm)],check=True,timeout=30)
        result=json.loads(subprocess.check_output(['node','-e',NODE,str(wasm),str(data)],timeout=30))
        digest=hashlib.sha256(wasm.read_bytes()).hexdigest()
    artifact={'format':'skell-shard-v1','run':run,'revision':revision,'slot':slot,'platform':platform.system(),'source':SOURCE_HASH,'wasm':digest,'values':result}
    validate(artifact,slot,run,revision)
    return artifact


def validate(data,slot,run,revision):
    if type(data) is not dict or set(data)!={'format','run','revision','slot','platform','source','wasm','values'}:raise ValueError('shard schema')
    if data['format']!='skell-shard-v1' or data['run']!=run or data['revision']!=revision or type(data['slot']) is not int or data['slot']!=slot or data['source']!=SOURCE_HASH:raise ValueError('shard identity')
    if data['platform'] not in ('Linux','Windows','Darwin') or type(data['wasm']) is not str or not re.fullmatch(r'[a-f0-9]{64}',data['wasm']):raise ValueError('shard metadata')
    values=data['values']
    if type(values) is not list or len(values)!=SIZE:raise ValueError('shard size')
    for (n,x),v in zip(inputs(slot),values):
        if type(v) is not str or not re.fullmatch(r'0|[1-9][0-9]{0,19}',v) or int(v)!=oracle(int(n),int(x)):raise ValueError('shard numerical parity')
    return values


def read(path):
    with Path(path).open('rb') as f:raw=f.read(65537)
    if len(raw)>65536:raise ValueError('shard byte budget')
    def pairs(items):
        result={}
        for key,value in items:
            if key in result:raise ValueError('duplicate shard field')
            result[key]=value
        return result
    return json.loads(raw,object_pairs_hook=pairs)


def collect(paths,run,revision,compiler=None,require_platforms=False):
    identity(run,revision)
    if len(paths)!=2:raise ValueError('two shard slots required')
    values=[];recovered=[];platforms=[];hashes=[]
    for slot,path in enumerate(paths):
        try:data=read(path);v=validate(data,slot,run,revision)
        except (OSError,ValueError,TypeError,RecursionError):
            if compiler is None:raise ValueError('missing or invalid shard') from None
            data=work(compiler,slot,run,revision);v=data['values'];recovered.append(slot)
        values.extend(v);platforms.append(data['platform']);hashes.append(data['wasm'])
    if require_platforms and (recovered or set(platforms)!={'Linux','Windows'}):raise ValueError('independent platform artifacts required')
    if len(set(hashes))!=1:raise ValueError('inconsistent compiled artifacts')
    return {'count':len(values),'result_sha256':hashlib.sha256(json.dumps(values,separators=(',',':')).encode()).hexdigest(),'platforms':platforms,'recovered':recovered,'wasm_sha256':hashes[0]}


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--compiler',required=True,type=Path);p.add_argument('--run',required=True);p.add_argument('--revision',required=True);sub=p.add_subparsers(dest='mode',required=True);w=sub.add_parser('worker');w.add_argument('slot',type=int);w.add_argument('output',type=Path);c=sub.add_parser('collect');c.add_argument('shards',nargs=2,type=Path);c.add_argument('--require-platforms',action='store_true');c.add_argument('--recover',action='store_true');a=p.parse_args();compiler=str(a.compiler.resolve(strict=True))
    if a.mode=='worker':
        data=work(compiler,a.slot,a.run,a.revision)
        with a.output.open('x',encoding='utf-8') as f:json.dump(data,f,separators=(',',':'))
        print('PASS worker',a.slot,platform.system(),SIZE,'exact results')
    else:
        report=collect(a.shards,a.run,a.revision,compiler if a.recover else None,a.require_platforms)
        print(json.dumps(report,sort_keys=True))
if __name__=='__main__':main()
