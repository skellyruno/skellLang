"""Exact synthesis of cyclic 64-cell XOR automata (GF(2), not cryptography).
T=sum R^s; T^(2^i)=sum R^(s*2^i mod 64), cancelling duplicate terms.
The independent certificate checker uses bit-column composition, not shifts of offsets.
"""
MASK=(1<<64)-1


def normalize(offsets):
    if not 1<=len(offsets)<=8 or any(type(s) is not int or not 0<=s<64 for s in offsets):raise ValueError('rotation grammar')
    result=set()
    for s in offsets:result.symmetric_difference_update((s,))
    return tuple(sorted(result))


def columns(offsets):
    # Define one-step image directly from cell indices. Duplicate offsets
    # toggle, rather than union, contributions.
    out=[]
    for j in range(64):
        col=0
        for s in offsets:col^=1<<((j+s)%64)
        out.append(col)
    return tuple(out)


def apply(matrix,state):
    out=0
    while state:
        bit=state&-state;out^=matrix[bit.bit_length()-1];state^=bit
    return out


def verify(offsets,certificate):
    normalize(offsets)
    if len(certificate)!=7:return False
    m=columns(offsets)
    for term in certificate:
        if tuple(sorted(set(term)))!=tuple(term) or any(type(s) is not int or not 0<=s<64 for s in term):return False
        if columns(term)!=m:return False
        m=tuple(apply(m,x) for x in m)
    return tuple(certificate[-1]) in ((),(0,))


def discover(offsets):
    s=normalize(offsets);cert=[s]
    for _ in range(6):
        s=normalize(tuple(2*i%64 for i in s)) if s else ();cert.append(s)
    if not verify(offsets,cert):raise AssertionError('independent GF2 proof')
    return cert


def emit(offsets):
    cert=discover(offsets)
    def lit(n):return f'pack64(0,{n})'
    def expression(term):
        terms=['state' if k==0 else f'rotl64(state,{lit(k)})' for k in term]
        if not terms:return lit(0)
        while len(terms)>1:terms=[f'xor64({terms[0]},{terms[1]})']+terms[2:]
        return terms[0]
    lines=['skelly rune 2','skell recipe jump with count as u64, initial as u64 yields u64','skell var state = initial']
    if not cert[-1]:lines+=['skell if count >= '+lit(64),'    skell exit '+lit(0),'skell endif']
    for k,term in enumerate(cert[:6]):
        if term==(0,):continue
        lines += [f'skell if and64(count,{lit(1<<k)}) > {lit(0)}','    skell set state = '+expression(term),'skell endif']
    lines += ['skell return state','skell end','reveal jump','awaken']
    return '\n'.join(lines)+'\n'
