"""Audit the four-method portfolio on disjoint map instances."""
import itertools,json,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
from benchmarks.recursive_discovery import ALL_METHODS,DiscoveryPolicy,profile,replay,discover
from test_discovery import TRAIN,VALID,TEST
from qualify_adic import family
# Separate coefficients and degrees across splits; this is related-family
# transfer, not independent mathematical domains.
extra=[[(2,30,2),(3,29,4),(5,31,3),(7,30,2)],[(3,31,2),(5,29,4),(2,31,3)],[(7,31,5),(5,30,4),(2,31,5),(3,30,2)]]
sets=[list(old)+[family(*v)[0] for v in new] for old,new in zip((TRAIN,VALID,TEST),extra)]
assert len(set().union(*map(set,sets)))==sum(map(len,sets))
rows=[[profile(e,ALL_METHODS) for e in group] for group in sets]
train,valid,test=rows
policy=DiscoveryPolicy(train,valid,ALL_METHODS)
orders=tuple(itertools.permutations(ALL_METHODS))
fixed=min(sum(replay(r,o)[0] for r in test) for o in orders)
legacy=sum(replay(r,ALL_METHODS)[0] for r in test)
learned=admitted=0
for expr,row in zip(sets[2],test):
    result,ledger=discover(expr,policy)
    cost,ok=replay(row,policy.route(row['features']))
    assert ok==bool(result)==any(v[0] for v in row['attempts'].values())
    assert sum(a['substitutions'] for a in ledger)==cost
    learned+=cost;admitted+=ok
print('Development/validation/test',*(len(s) for s in sets))
print('Validation learned',policy.learned_validation,'best fixed',policy.oracle_fixed_validation,'enabled',policy.enabled)
print('Held-out legacy+fallback',legacy,'best fixed',fixed,'selected',learned,'admitted',admitted,'/',len(test))
if len(sys.argv)>1:
    with open(sys.argv[1],'x',encoding='utf-8') as f:json.dump({'format':'skell-discovery-v2',**{k:list(zip(e,r)) for k,e,r in zip(('training','validation','test'),sets,rows)},'enabled':policy.enabled,'fixed':policy.fixed,'branches':policy.branches,'feature':policy.feature,'legacy_cost':legacy,'best_fixed':fixed,'selected':learned},f,indent=2)
