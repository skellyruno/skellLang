"""Independent held-out proof-method search policy audit, no runtime claims."""
import json
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
from benchmarks.recursive_discovery import METHODS,ORDERS,DiscoveryPolicy,profile,replay,discover
# Distinct maps, with related families intentionally represented in every
# split. This tests new map instances, not arbitrary out-of-domain transfer.
TRAIN=[('x+1',),('x+2',),('x+1','y+x*x'),('x+3','y+2*x','z+y*y'),('x','y+x*x*x'),('x+2','y+x*x*x*x'),('x+y','y+3'),('x','y+2*x*x'),('3*x',),('2*x+2',),('y','x+y'),('y','x'),('2*x','y+x*x'),('x*x',),('x*y','y*y'),('2*x+2*y','3*y'),('x+2147483648*x',),('y','z','x+y+z')]
VALID=[('x+5','y+x*x*x'),('x+4','y+x'),('x+2','y+2*x','z+y'),('5*x+1',),('x','y+4*x'),('3*x','y+x*x'),('y','x-y'),('x*x+1',),('x+6',)]
TEST=[('x+7','y+x*x*x*x*x'),('x+1','y+x','z+y*y'),('x+8','y+2*x'),('7*x+3',),('4*x+4',),('y','2*x+y'),('4*x','y+3*x*x'),('x','y+8*x*x'),('x+y','y+x'),('x*x+x',),('x*y','y+1'),('x+12',)]
def main(output=None):
    assert not set(TRAIN)&set(VALID) and not set(TRAIN)&set(TEST) and not set(VALID)&set(TEST)
    train=[profile(x) for x in TRAIN];valid=[profile(x) for x in VALID];test=[profile(x) for x in TEST]
    policy=DiscoveryPolicy(train,valid)
    print('Training',len(train),'validation',len(valid),'test',len(test),'split feature',policy.feature,'branches',policy.branches,'fixed',policy.fixed)
    print('Validation substitution counts learned',policy.learned_validation,'training-fixed',policy.fixed_validation,'best fixed',policy.oracle_fixed_validation,'enabled',policy.enabled)
    costs={str(o):sum(replay(r,o)[0] for r in test) for o in ORDERS}
    selected=experimental=accepted=0
    for expr,row in zip(TEST,test):
        result,ledger=discover(expr,policy)
        route=policy.route(row['features']);cost,ok=replay(row,route)
        assert bool(result)==ok and sum(x['substitutions'] for x in ledger)==cost
        assert ok==any(a[0] for a in row['attempts'].values())
        selected+=cost;experimental+=replay(row,policy.experimental(row['features']))[0];accepted+=ok
    print('Held-out costs',costs,'selected',selected,'experimental',experimental,'accepted',accepted,'/',len(test))
    if output:
        with open(output,'x',encoding='utf-8') as f:json.dump({'format':'skell-discovery-v1','training':list(zip(TRAIN,train)),'validation':list(zip(VALID,valid)),'test':list(zip(TEST,test)),'enabled':policy.enabled,'feature':policy.feature,'fixed':policy.fixed,'branches':policy.branches,'test_costs':costs,'selected':selected,'experimental':experimental},f,indent=2)
    print('PASS: frozen validation policy, failure accounting, fresh proof replay and complete fallback')
if __name__=='__main__':main(sys.argv[1] if len(sys.argv)>1 else None)
