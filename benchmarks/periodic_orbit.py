"""Discover exact periodic residuals and emit scalar-power shortcuts.

For h=(T-aI)x, prove T^p h=h and (a-1)h=0 symbolically, p<=8.
Then T^n x=a^n*x+floor(n/p)*sum(h_j)+sum(h_j for j<n%p).
No numerical fitting. Existing proof methods remain available.
"""
try:
    from .linear_orbit import parsed
    from .finite_difference import MASK
    from .orbit_certificate import verify_periodic,verify_weighted_periodic,verify_geometric
except ImportError:
    from linear_orbit import parsed
    from finite_difference import MASK
    from orbit_certificate import verify_periodic,verify_weighted_periodic,verify_geometric


class PeriodicOrbit:
    def __init__(self, expressions, meter=None, weighted=False, geometric=False):
        self.geometric=geometric
        self.weighted=weighted or geometric
        self.p=parsed(expressions)
        self.expressions=tuple(expressions)
        self.plans=[]
        self.substitutions=0
        for i,basis in enumerate(self.p.basis):
            key=next(iter(basis));a=self.p.maps[i].get(key,0)
            h=self.p.add(self.p.maps[i],{key:a},-1)
            if not self.weighted and any(v*(a-1)&MASK for v in h.values()):raise ValueError('residual not fixed by scalar')
            seq=[h]
            for k in range(1,9):
                self.substitutions+=1
                if meter is not None:meter[0]+=1
                nxt=self.p.substitute(seq[-1])
                if k in (1,2,4,8) and nxt==h and (geometric or not weighted or all(not (v*(pow(a,k,1<<32)-1)&MASK) for v in h.values())):break
                seq.append(nxt)
            else:raise ValueError('no bounded residual period')
            self.plans.append((a,seq))
        if not (verify_geometric if geometric else verify_weighted_periodic if weighted else verify_periodic)(self.expressions,self.certificate()):raise AssertionError('independent periodic proof rejected')

    def certificate(self):return [[a,len(seq)] for a,seq in self.plans]

    def emit(self,table=False):
        funcs=[];exports=[];helpers={}
        def lit(v):
            v&=MASK
            return f'pack64(0,{v})' if v<1000000000 else f'pack64(0,add32(mul32({v>>16},65536),{v&65535}))'
        def wide(v):
            # Retain high bits needed after exact division by a power of two.
            if v<=MASK:return lit(v)
            return f'pack64(lo32({lit(v>>32)}),lo32({lit(v)}))'
        def poly(p):
            terms=[]
            for powers,c in sorted(p.items()):
                factors=[lit(c)] if c!=1 or not sum(powers) else []
                for name,k in zip(self.p.names,powers):factors+=['v'+name]*k
                terms.append('*'.join(factors))
            return '+'.join(terms) or lit(0)
        def power(a):
            if a==1:return lit(1)
            if a==0:return f'when n == {lit(0)} then {lit(1)} otherwise {lit(0)}'
            if a==MASK and not self.geometric:return f'when and64(n,{lit(1)}) == {lit(0)} then {lit(1)} otherwise {lit(MASK)}'
            if a not in helpers:
                tag=len(helpers);helpers[a]=tag;name=f'pow{tag}'
                if table:
                    # Constant squaring factors; omit trivial powers. Groups
                    # of four use select expressions, no dynamic allocation.
                    factors=[pow(a,1<<i,1<<(64 if self.geometric else 32)) for i in range(32)]
                    groups=[]
                    for j in range(0,32,4):
                        terms=[f'(when and64(n,{lit(1<<i)}) > {lit(0)} then {wide(factors[i])} otherwise {lit(1)})' for i in range(j,j+4) if factors[i]!=1]
                        if not terms:continue
                        g=f'group{tag}_{j//4}';groups.append((g,j))
                        # Split choices into immutable locals to respect node cap.
                        body=[f'skell let f{i} = {v}' for i,v in enumerate(terms)]
                        funcs.append('\n'.join([f'skell recipe {g} with n as u64 yields u64']+body+['skell return '+'*'.join(f'f{i}' for i in range(len(terms))),'skell end']))
                    body=[f'skell var r = {lit(1)}']
                    for g,j in groups:
                        # Skip groups above highest set bit.
                        body += [f'skell if n >= {lit(1<<j)}',f'    skell set r = r*{g}(n)','skell endif']
                    funcs.append('\n'.join([f'skell recipe {name} with n as u64 yields u64']+body+['skell return r','skell end']))
                else:
                    funcs.append(f'''skell recipe {name} with count as u64 yields u64
skell var n = count
skell var a = {lit(a)}
skell var r = {lit(1)}
skell repeat 32 limit 32
    skell if n == {lit(0)}
        skell exit r
    skell endif
    skell if and64(n,{lit(1)}) > {lit(0)}
        skell set r = r*a
    skell endif
    skell set n = shr64(n,pack64(0,1))
    skell set a = a*a
skell endrepeat
skell return r
skell end''')
            return f'pow{helpers[a]}(n)'
        args=', '.join('v'+v+' as u64' for v in self.p.names)
        call=','.join('v'+v for v in self.p.names)
        for i,(a,seq) in enumerate(self.plans):
            p=len(seq);name=f'jump{i}';exports.append('reveal '+name)
            params='count as number, '+', '.join(v+' as number' for v in self.p.names)
            lines=[f'skell recipe {name} with {params} yields number','skell let n = pack64(0,count)']+[f'skell let v{v} = pack64(0,{v})' for v in self.p.names]
            divide=self.geometric and any(v*(pow(a,p,1<<32)-1)&MASK for v in seq[0].values())
            if divide:
                lines.append(f'skell let scale = {power(a)}')
            factor='scale' if divide else f'({power(a)})'
            lines.append(f'skell var out = {factor}*v{self.p.names[i]}')
            if self.weighted and any(v*(a-1)&MASK for v in seq[0].values()):
                # n=q*p+r. Block B=sum a^(p-1-j)h_j, and
                # prefix C_r=sum a^(r-1-j)h_j. Each full block
                # contributes a^r B because a^p h_j=h_j.
                def weighted_sum(count):
                    total={}
                    for j,h in enumerate(seq[:count]):
                        factor=pow(a,count-1-j,1<<32)
                        total=self.p.add(total,{k:v*factor&MASK for k,v in h.items()})
                    return total
                block=weighted_sum(p)
                if block:
                    g=f'block{i}'
                    funcs.append(f'skell recipe {g} with {args} yields u64\nskell return {poly(block)}\nskell end')
                    if not divide:lines.append(f'skell let full = (n/{lit(p)})*{g}({call})')
                if p>1:lines.append(f'skell let rem = and64(n,{lit(p-1)})')
                for r in range(p):
                    prefix=weighted_sum(r)
                    terms=[]
                    if block and divide:
                        # a^r sum_{k<q} a^(pk) = (a^n-a^r)/(a^p-1).
                        # Remove 2^s exactly, then invert the odd part mod 2^32.
                        d=a**p-1
                        s=(d & -d).bit_length()-1
                        inv=pow(d>>s,-1,1<<32)
                        residue=wide(pow(a,r,1<<64))
                        terms.append(f'shr64(scale-{residue},{lit(s)})*{lit(inv)}*block{i}({call})')
                    elif block:terms.append(f'{lit(pow(a,r,1<<32))}*full')
                    if prefix:
                        g=f'weighted{i}_{r}'
                        funcs.append(f'skell recipe {g} with {args} yields u64\nskell return {poly(prefix)}\nskell end')
                        terms.append(f'{g}({call})')
                    if terms:
                        update='skell set out = out+('+ '+'.join(terms)+')'
                        lines += [update] if p==1 else [f'skell if rem == {lit(r)}','    '+update,'skell endif']
                funcs.append('\n'.join(lines+['skell return lo32(out)','skell end']))
                continue
            total={}
            for h in seq:total=self.p.add(total,h)
            if total:
                g=f'sum{i}';funcs.append(f'skell recipe {g} with {args} yields u64\nskell return {poly(total)}\nskell end')
                lines.append(f'skell set out = out+(n/{lit(p)})*{g}({call})')
            prefix={}
            if p>1:lines.append(f'skell let rem = and64(n,{lit(p-1)})')
            for j,h in enumerate(seq[:-1],1):
                prefix=self.p.add(prefix,h)
                if prefix:
                    g=f'prefix{i}_{j}';funcs.append(f'skell recipe {g} with {args} yields u64\nskell return {poly(prefix)}\nskell end')
                    lines += [f'skell if rem == {lit(j)}',f'    skell set out = out+{g}({call})','skell endif']
            funcs.append('\n'.join(lines+['skell return lo32(out)','skell end']))
        if len(funcs)>32:raise ValueError('recipe budget')
        source='skelly rune 2\n# Certified periodic residual orbit.\n'+'\n'.join(funcs+exports)+'\nawaken\n'
        if len(source)>32768:raise ValueError('source budget')
        return source
