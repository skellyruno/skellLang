"""Fresh-process learning, proof replay, scope invalidation and safe fallback."""
import json
from unittest.mock import patch
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT))
from benchmarks.discovery_memory import DiscoveryMemory,namespace,METHODS,MAX_RECORDS


def main(compiler):
    cases=[('3*x+2147483648*y*y','y+1'),('5*x+y','-y'),('3*x+536870912*y','y+1'),('2*x','y+x*x'),('x+1','y+x*x'),('7*x+3',)]
    with tempfile.TemporaryDirectory(prefix='skell-memory-test-') as folder:
        p=Path(folder);memory=p/'memory.json';cli=ROOT/'tools/discover_recurrence.py'
        def invoke(expr,name,expected=0,extra=()):
            out=p/(name+'.skell')
            r=subprocess.run([sys.executable,str(cli),'--compiler',str(compiler),'--output',str(out),'--memory',str(memory),'--right','--table',*extra,'--',*expr],capture_output=True,text=True,timeout=30)
            assert r.returncode==expected,(r.returncode,r.stdout,r.stderr)
            assert out.exists()==(expected==0)
            return (json.loads(r.stdout),out.read_bytes()) if expected==0 else r.stderr
        first=second=0
        for i,e in enumerate(cases):
            a,sa=invoke(e,f'first{i}');b,sb=invoke(e,f'second{i}')
            assert sa==sb and a['certificate']==b['certificate'] and a['method']==b['method']
            assert len(b['ledger'])==1 and b['ledger'][0]['accepted']
            first+=sum(r['substitutions'] for r in a['ledger']);second+=sum(r['substitutions'] for r in b['ledger'])
            print('fresh/recalled',i,a['method'],len(a['ledger']),len(b['ledger']),flush=True)
        assert second<first
        print('PASS: fresh-process symbolic substitutions',first,'->',second)
        # Wrong hints cannot authorize a proof; all candidates remain in route.
        scope=namespace(compiler);expr=cases[0]
        with DiscoveryMemory(memory,scope) as m:
            key=m.key(expr,True,True)
            m.remember(key,[{'method':'newton','accepted':True}])
            assert set(m.route(key,METHODS))==set(METHODS)
        r,_=invoke(expr,'poisoned');assert r['ledger'][0]['method']=='newton' and not r['ledger'][0]['accepted'] and r['method']=='adic'
        # An unsupported map is never admitted by a hint.
        with DiscoveryMemory(memory,scope) as m:m.remember(m.key(('x*x',),True,True),[{'method':'adic','accepted':True}])
        bad=json.loads(invoke(('x*x',),'unsupported',1))['rejected'];assert len(bad)==len(METHODS) and not any(x['accepted'] for x in bad)
        with DiscoveryMemory(memory,'0'*64) as m:assert not m.records
        # Same source but different emitter mode cannot use a previous route.
        with DiscoveryMemory(memory,scope) as m:assert m.route(m.key(expr,False,True),METHODS)==METHODS
        # Lock prevents simultaneous modification; malformed files preserved.
        before=memory.read_bytes()
        with DiscoveryMemory(memory,scope):invoke(expr,'locked',1)
        assert memory.read_bytes()==before
        memory.write_text('{broken');invoke(expr,'malformed',1);assert memory.read_text()=='{broken'
        assert not memory.with_name(memory.name+'.lock').exists()
        memory.unlink()
        with DiscoveryMemory(memory,scope) as m:
            for i in range(MAX_RECORDS+2):m.remember(m.key((str(i),),False,False),[{'method':'unit','accepted':True}])
            assert len(m.records)==MAX_RECORDS and m.route(m.key(('0',),False,False),METHODS)==METHODS
        with DiscoveryMemory(memory,scope) as m:
            assert len(m.records)==MAX_RECORDS
            key=m.records[-1]['key'];before=memory.read_bytes()
            with patch('benchmarks.discovery_memory.os.replace',side_effect=AssertionError('redundant write')):
                m.remember(key,[{'method':'unit','accepted':True}])
            assert memory.read_bytes()==before
    print('PASS: wrong hint, unsupported map, scope/mode isolation, concurrent lock, corruption preservation and bounded eviction')
if __name__=='__main__':main(Path(sys.argv[1]).resolve())
