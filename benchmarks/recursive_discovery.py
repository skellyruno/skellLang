"""Bounded learned proof-method scheduling. All admitted plans need certificates.
Cost is symbolic substitution count, not machine execution time. The learner
only changes search order; it cannot change proof rules or runtime semantics.
"""
import itertools
import math
try:
    from .discovery_order import best_order
    from .finite_difference import Orbit,MASK
    from .linear_orbit import LinearOrbit,parsed
    from .orbit_certificate import verify
    from .adic_orbit import AdicOrbit
    from .periodic_orbit import PeriodicOrbit
except ImportError:
    from discovery_order import best_order
    from finite_difference import Orbit,MASK
    from linear_orbit import LinearOrbit,parsed
    from orbit_certificate import verify
    from adic_orbit import AdicOrbit
    from periodic_orbit import PeriodicOrbit

METHODS=('newton','unit','closure')
ORDERS=tuple(itertools.permutations(METHODS))
ALL_METHODS=METHODS+('adic',)
GENESIS_METHODS=ALL_METHODS+('periodic',)
LIVING_METHODS=GENESIS_METHODS+('weighted','geometric')

class MeteredNewton(Orbit):
    def __init__(self,expr,meter):
        self.meter=meter;super().__init__(expr)
    def substitute(self,p):
        self.meter[0]+=1;return super().substitute(p)

def attempt(expr,method,right=False,table=False):
    meter=[0]
    try:
        if method=='newton':
            o=MeteredNewton(expr,meter)
            cert=[[((-1)**(len(t)-i+1)*math.comb(len(t),i))&MASK for i in range(len(t))] for t in o.towers]
            source=o.emit(True)
        elif method in ('unit','closure'):
            o=LinearOrbit(expr,method,meter);cert=o.certificate();source=o.emit(right)
        elif method=='adic':
            o=AdicOrbit(expr,meter);cert=o.certificate();source=o.emit(right)
        elif method in ('periodic','weighted','geometric'):
            o=PeriodicOrbit(expr,meter,weighted=method=='weighted',geometric=method=='geometric');cert=o.certificate();source=o.emit(table)
            return {'method':method,'substitutions':meter[0],'accepted':True,'certificate':cert,'source':source}
        else:raise ValueError('unknown proof method')
        if not verify(expr,cert):raise AssertionError('independent proof rejected')
        return {'method':method,'substitutions':meter[0],'accepted':True,'certificate':cert,'source':source}
    except (ValueError,SyntaxError) as e:
        return {'method':method,'substitutions':meter[0],'accepted':False,'reason':str(e)}

def features(expr):
    p=parsed(expr);maps=p.maps
    # Acyclic dependence after removing each coordinate's own variable.
    edges=[set(j for k in m for j,e in enumerate(k) if e and j!=i) for i,m in enumerate(maps)]
    remaining=set(range(len(maps)))
    while remaining:
        free={i for i in remaining if not edges[i]&remaining}
        if not free:break
        remaining-=free
    return (not remaining,all(m.get(tuple(int(i==j) for j in range(len(maps))),0)==1 for i,m in enumerate(maps)),
            all(sum(k)<=1 for m in maps for k in m),any(p.zero in m for m in maps),
            any(c&1==0 for m in maps for c in m.values()),len(maps)>1)

def profile(expr,methods=METHODS):
    f=features(expr);records=[attempt(expr,m) for m in methods]
    return {'features':f,'attempts':{r['method']:(r['accepted'],r['substitutions']) for r in records}}

def replay(row,order):
    cost=0;accepted=False
    for method in order:
        ok,work=row['attempts'][method];cost+=work
        if ok:accepted=True;break
    return cost,accepted

class DiscoveryPolicy:
    """Select fixed order or one Boolean feature split on development data.
    Freeze the policy using disjoint validation; require lower substitution
    cost than the best fixed order, without losing accepted maps.
    """
    def __init__(self,training,validation,methods=METHODS):
        if not 6<=len(training)<=256 or not 3<=len(validation)<=256:raise ValueError('policy sample budget')
        if tuple(methods) not in (METHODS,ALL_METHODS,GENESIS_METHODS,LIVING_METHODS):raise ValueError('policy method set')
        def total(rows,route):return sum(replay(r,route(r['features']))[0] for r in rows)
        self.fixed,_=best_order(training,methods)
        self.feature=None;self.branches=(self.fixed,self.fixed)
        best=total(training,lambda _:self.fixed)
        for i in range(6):
            groups=[[r for r in training if bool(r['features'][i])==b] for b in (False,True)]
            if min(map(len,groups))<3:continue
            routes=tuple(best_order(g,methods)[0] for g in groups)
            score=total(training,lambda f:routes[int(f[i])])
            if score<best:best=score;self.feature=i;self.branches=routes
        self.training_cost=best
        self.fixed_validation=total(validation,lambda _:self.fixed)
        self.learned_validation=total(validation,self.experimental)
        # All schedules exhaust the same methods on failure; compare cost
        # with every fixed route on validation, not just training winner.
        _,self.oracle_fixed_validation=best_order(validation,methods)
        self.enabled=self.feature is not None and self.learned_validation<.95*self.oracle_fixed_validation
    def experimental(self,f):return self.fixed if self.feature is None else self.branches[int(f[self.feature])]
    def route(self,f):return self.experimental(f) if self.enabled else self.fixed

def discover(expr,policy=None,right=False):
    order=METHODS if policy is None else policy.route(features(expr))
    ledger=[]
    for method in order:
        result=attempt(expr,method,right)
        ledger.append({k:v for k,v in result.items() if k not in ('source','certificate')})
        if result['accepted']:return result,ledger
    return None,ledger
