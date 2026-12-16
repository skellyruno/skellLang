"""Exhaustive ordering oracle, full seven-method portfolio and replay."""
import itertools,json,random,sys,time
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
from benchmarks.discovery_order import best_order
from benchmarks.recursive_discovery import LIVING_METHODS,DiscoveryPolicy,profile,replay,discover
from test_discovery import TRAIN,VALID,TEST


def main(output=None):
    rng=random.Random(39019)
    for k in range(1,8):
        methods=LIVING_METHODS[:k]
        for trial in range(8):
            rows=[{'attempts':{m:(rng.random()<.35,rng.randrange(20)) for m in methods}} for _ in range(12)]
            def cost(order):return sum(replay(r,order)[0] for r in rows)
            oracle=min(itertools.permutations(methods),key=cost)
            assert best_order(rows,methods)==(oracle,cost(oracle))
    print('PASS 56 exact ordering competitions against exhaustive permutations')
    extra=[
        [('3*x+y','-y'),('7*x+2*y','-y'),('3*x+536870912*y','y+1'),('2*x+3*y','-y'),('3*x+2147483648*y*y','y+1')],
        [('5*x+y','-y'),('9*x+2*y','-y'),('3*x+1073741824*y','y+1'),('5*x+2147483648*y*y','y+1')],
        [('11*x+3*y','-y'),('13*x+5*y','-y'),('7*x+268435456*y*y','y+1'),('9*x+2147483648*y*y','y+1'),('3*x+2*y','-y')]]
    sets=[list(base)+new for base,new in zip((TRAIN,VALID,TEST),extra)]
    assert len(set().union(*map(set,sets)))==sum(map(len,sets))
    train,valid,test=[[profile(e,LIVING_METHODS) for e in group] for group in sets]
    policy=DiscoveryPolicy(train,valid,LIVING_METHODS)
    selected=accepted=0
    for expr,row in zip(sets[2],test):
        result,ledger=discover(expr,policy)
        cost,ok=replay(row,policy.route(row['features']))
        assert ok==bool(result)==any(v[0] for v in row['attempts'].values())
        assert sum(x['substitutions'] for x in ledger)==cost
        selected+=cost;accepted+=ok
    append=sum(replay(r,LIVING_METHODS)[0] for r in test)
    _,oracle=best_order(test,LIVING_METHODS)
    print('Development/validation/test',*(len(s) for s in sets))
    print('Validation learned/best fixed',policy.learned_validation,policy.oracle_fixed_validation,'enabled',policy.enabled)
    print('Held-out appended/selected/oracle fixed',append,selected,oracle,'accepted',accepted,'/',len(test))
    # Identical data and objective, compare exact optimizer wall time.
    timings=[]
    for trial in range(5):
        start=time.perf_counter();o,c=best_order(train,LIVING_METHODS);dp=time.perf_counter()-start
        start=time.perf_counter();brute=min(itertools.permutations(LIVING_METHODS),key=lambda a:sum(replay(r,a)[0] for r in train));exhaustive=time.perf_counter()-start
        assert o==brute and c==sum(replay(r,brute)[0] for r in train)
        timings.append([dp,exhaustive])
    print('DP/exhaustive seconds',timings)
    if output:
        with Path(output).open('x',encoding='utf-8') as f:json.dump({'format':'skell-discovery-v4','training':list(zip(sets[0],train)),'validation':list(zip(sets[1],valid)),'test':list(zip(sets[2],test)),'enabled':policy.enabled,'append':append,'selected':selected,'oracle':oracle,'timings':timings},f,indent=2)

if __name__=='__main__':main(sys.argv[1] if len(sys.argv)>1 else None)
