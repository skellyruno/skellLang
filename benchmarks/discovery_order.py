"""Exact subset dynamic programming for a first-success proof portfolio.

For a prefix set S, the remaining work depends only on whether any method
in S succeeded on a row, not on the order used to reach S. The cost of
appending m is the sum of m's work on rows not solved by S. This gives
an exact minimum over all permutations in O(rows * methods * 2^methods)
work, with deterministic tie breaking in the supplied method order.
"""
from functools import lru_cache


def best_order(rows, methods):
    methods=tuple(methods)
    k=len(methods)
    if not 1<=k<=7 or len(set(methods))!=k or not 1<=len(rows)<=256:
        raise ValueError('portfolio dimensions')
    records=[]
    for row in rows:
        mask=0;cost=[]
        for i,m in enumerate(methods):
            ok,work=row['attempts'][m]
            if type(ok) is not bool or type(work) is not int or not 0<=work<=128:
                raise ValueError('portfolio evidence')
            if ok:mask|=1<<i
            cost.append(work)
        records.append((mask,cost))
    full=(1<<k)-1

    @lru_cache(None)
    def solve(prefix):
        if prefix==full:return 0,()
        remaining=[cost for success,cost in records if not success&prefix]
        best=None
        for i,m in enumerate(methods):
            if prefix&(1<<i):continue
            later,tail=solve(prefix|(1<<i))
            score=sum(row[i] for row in remaining)+later
            if best is None or score<best[0]:best=(score,(m,)+tail)
        return best
    cost,order=solve(0)
    return order,cost
