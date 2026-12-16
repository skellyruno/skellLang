"""Independent worker processes, strict artifact validation, bounded replay."""
import json,subprocess,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools'))
from compute_shards import collect,SIZE


def main(compiler):
    run='local-4105';rev='0'*40
    with tempfile.TemporaryDirectory(prefix='shard-replay-') as tmp:
        p=Path(tmp);a=p/'a.json';b=p/'b.json';bad=p/'bad.json';missing=p/'missing.json'
        cmd=[sys.executable,str(ROOT/'tools/compute_shards.py'),'--compiler',compiler,'--run',run,'--revision',rev,'worker']
        workers=[subprocess.Popen(cmd+[str(i),str(f)]) for i,f in enumerate((a,b))]
        assert all(w.wait(timeout=60)==0 for w in workers)
        base=collect([a,b],run,rev);assert base['count']==2*SIZE and base['recovered']==[]
        for paths in ([a,missing],[a,a],[b,a]):
            try:collect(paths,run,rev)
            except ValueError:pass
            else:raise AssertionError('invalid shards admitted')
        data=json.loads(b.read_text());data['values'][17]=str(int(data['values'][17])^1);bad.write_text(json.dumps(data))
        for f in (missing,bad):
            try:collect([a,f],run,rev)
            except ValueError:pass
            else:raise AssertionError('invalid shard admitted')
            replay=collect([a,f],run,rev,compiler);assert replay['result_sha256']==base['result_sha256'] and replay['recovered']==[1]
        bad.write_text(b.read_text().replace('{','{"slot":1,',1))
        try:collect([a,bad],run,rev)
        except ValueError:pass
        else:raise AssertionError('duplicate field admitted')
        try:collect([a,b],run+'-stale',rev)
        except ValueError:pass
        else:raise AssertionError('stale task admitted')
        try:collect([a,b],run,rev,require_platforms=True)
        except ValueError:pass
        else:raise AssertionError('same host artifacts claimed as independent platforms')
        print('PASS local two-process shard replay, missing/corrupt recovery, duplicate/wrong/stale identity rejection, same-host distinction',json.dumps(base,sort_keys=True))
if __name__=='__main__':main(str(Path(sys.argv[1]).resolve()))
