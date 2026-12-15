"""Bounded exact polynomial-orbit synthesis over Z/(2**32).
Discover a terminating finite-difference tower by symbolic substitution.
Emit Rune 2 evaluation of the Newton series; no floating-point reassociation.
All arithmetic on recurrence values is modulo 2**32, not real arithmetic.
"""
import ast
import math
import re

MASK=(1<<32)-1
MAX_ORDER=6
MAX_DEGREE=8
MAX_TERMS=64

class Orbit:
    def __init__(self, expressions):
        self.names=('x','y','z')[:len(expressions)]
        if not 1<=len(expressions)<=3:raise ValueError('state dimension')
        self.zero=(0,)*len(expressions)
        self.basis=[{tuple(int(i==j) for i in range(len(expressions))):1} for j in range(len(expressions))]
        self.maps=[self.parse(e) for e in expressions]
        self.towers=[]
        for b in self.basis:
            tower=[b]
            for _ in range(MAX_ORDER+1):
                diff=self.add(self.substitute(tower[-1]),tower[-1],-1)
                if not diff:break
                tower.append(diff)
            else:raise ValueError('difference closure not established')
            self.towers.append(tower)
    def add(self,a,b,sign=1):
        r=dict(a)
        for k,v in b.items():
            r[k]=(r.get(k,0)+sign*v)&MASK
            if not r[k]:del r[k]
        if len(r)>MAX_TERMS:raise ValueError('term budget')
        return r
    def mul(self,a,b):
        r={}
        for i,v in a.items():
            for j,w in b.items():
                k=tuple(x+y for x,y in zip(i,j))
                if sum(k)>MAX_DEGREE:raise ValueError('degree budget')
                r[k]=(r.get(k,0)+v*w)&MASK
                if not r[k]:del r[k]
        if len(r)>MAX_TERMS:raise ValueError('term budget')
        return r
    def parse(self,source):
        if len(source)>512:raise ValueError('source budget')
        tree=ast.parse(source,mode='eval')
        if sum(1 for _ in ast.walk(tree))>64:raise ValueError('AST budget')
        def walk(n):
            if isinstance(n,ast.Constant) and type(n.value) is int:
                text=ast.get_source_segment(source,n)
                if not text or not re.fullmatch(r'[0-9]{1,10}',text) or n.value>MASK:raise ValueError('word literal')
                return {self.zero:n.value} if n.value else {}
            if isinstance(n,ast.Name) and n.id in self.names:return self.basis[self.names.index(n.id)]
            if isinstance(n,ast.UnaryOp) and isinstance(n.op,ast.USub):return self.add({},walk(n.operand),-1)
            if isinstance(n,ast.BinOp) and isinstance(n.op,(ast.Add,ast.Sub,ast.Mult)):
                a,b=walk(n.left),walk(n.right)
                if isinstance(n.op,ast.Mult):return self.mul(a,b)
                return self.add(a,b,-1 if isinstance(n.op,ast.Sub) else 1)
            raise ValueError('unsupported recurrence')
        return walk(tree.body)
    def substitute(self,p):
        out={}
        for powers,c in p.items():
            term={self.zero:c}
            for i,k in enumerate(powers):
                for _ in range(k):term=self.mul(term,self.maps[i])
            out=self.add(out,term)
        return out
    def evaluate(self,p,state):
        return sum(c*math.prod(pow(x,k,1<<32) for x,k in zip(state,powers)) for powers,c in p.items())&MASK
    def jump(self,count,state):
        if type(count) is not int or not 0<=count<=MASK or len(state)!=len(self.names) or any(type(x) is not int or not 0<=x<=MASK for x in state):raise ValueError('word domain')
        return tuple(sum(math.comb(count,k)*self.evaluate(p,state) for k,p in enumerate(t))&MASK for t in self.towers)
    def step(self,state):return tuple(self.evaluate(p,state) for p in self.maps)
    def emit(self,typed=True):
        kind='u64' if typed else 'number'
        args=', '.join(n+' as '+kind for n in self.names)
        public_args=', '.join(n+' as number' for n in self.names)
        call=','.join(self.names)
        funcs=[];exports=[]
        order=max(len(t)-1 for t in self.towers)
        # k! = 2^shift * odd. Multiply in Z/2^64, then divide the
        # power of two and multiply odd inverse in Z/2^32. Since
        # shift<=4, the 64-bit wrap discards no needed low bits.
        def word(n):
            return str(n) if n<1000000000 else f'add32(mul32({n>>16},65536),{n&65535})'
        def literal(n):return f'pack64(0,{word(n)})' if typed else word(n)
        def add(a,b):return f'({a}+{b})' if typed else f'add32({a},{b})'
        def mul(a,b):return f'({a}*{b})' if typed else f'mul32({a},{b})'
        for k in range(2,order+1):
            factorial=math.factorial(k);power=factorial&-factorial
            inverse=pow(factorial//power,-1,1<<32)
            lines=[f'skell recipe choose{k} with n as {kind} yields {kind}',f'skell if n < {literal(k)}', f'    skell exit {literal(0)}','skell endif','skell let a = n' if typed else 'skell let a = pack64(0,n)']
            for j in range(1,k):lines.append(f'skell let t{j} = a-pack64(0,{j})')
            product='a'+''.join(f'*t{j}' for j in range(1,k))
            lines.append(f'skell return (({product})/pack64(0,{power}))*{literal(inverse)}' if typed else f'skell return mul32(lo32(({product})/pack64(0,{power})),{word(inverse)})')
            funcs.append('\n'.join(lines+['skell end']))
        def poly_expr(p):
            terms=[]
            for powers,c in sorted(p.items()):
                factors=[literal(c)] if c!=1 or not sum(powers) else []
                for n,k in zip(self.names,powers):factors.extend([n]*k)
                term=factors[0]
                for factor in factors[1:]:term=mul(term,factor)
                terms.append(term)
            total=literal(0)
            for term in terms:total=add(total,term)
            return total
        for i,tower in enumerate(self.towers):
            terms=[]
            for k,p in enumerate(tower):
                if not p:continue
                # split each polynomial into short chunks, avoiding frontend budgets.
                parts=list(p.items());chunks=[]
                for j in range(0,len(parts),3):
                    name=f'delta{i}_{k}_{j//3}'
                    funcs.append(f'skell recipe {name} with {args} yields {kind}\nskell return {poly_expr(dict(parts[j:j+3]))}\nskell end')
                    chunks.append(f'{name}({call})')
                expr=chunks[0]
                for chunk in chunks[1:]:expr=add(expr,chunk)
                terms.append((k,expr))
            name='jump'+str(i)
            lines=[f'skell recipe {name} with count as number, {public_args} yields number','skell let n = pack64(0,count)' if typed else 'skell let n as u32 = count']
            for v in self.names:lines.append(f'skell let check{v} = pack64(0,{v})' if typed else f'skell let check{v} as u32 = {v}')
            lines.append('skell var out = '+literal(0))
            for k,expr in terms:
                coeff='n' if k==1 else f'choose{k}(n)'
                if typed:expr=expr.replace('('+call+')','('+','.join('check'+v for v in self.names)+')')
                value=expr if k==0 else mul(coeff,expr)
                lines.append('skell set out = '+add('out',value))
            funcs.append('\n'.join(lines+['skell return lo32(out)' if typed else 'skell return out','skell end']));exports.append(name)
        if len(funcs)>32:raise ValueError('emitted recipe budget')
        source='skelly rune 2\n# Exact modular orbit generated by symbolic finite differences.\n'+'\n'.join(funcs)+'\n'+'\n'.join('reveal '+n for n in exports)+'\nawaken\n'
        if len(source)>32768:raise ValueError('emitted source budget')
        return source
