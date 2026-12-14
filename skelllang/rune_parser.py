"""Rune 2: bounded typed expression parser; no Python AST or eval."""
import re
from .rune_ir import Expr, BUILTINS
from .codex import NUMBER

TOKEN=re.compile(r"[ \t]+|[0-9]+(?:\.[0-9]+)?|\.[0-9]+|[A-Za-z][A-Za-z0-9_]*|==|!=|<=|>=|[()+*/<>,\-]")
PRECEDENCE={"or":10,"and":20,"==":30,"!=":30,"<":30,">":30,"<=":30,">=":30,
            "+":40,"-":40,"*":50,"/":50}
OPERATORS={"+":"add","-":"sub","*":"mul","/":"div","==":"eq","!=":"ne",
           "<":"lt",">":"gt","<=":"le",">=":"ge","and":"and","or":"or"}

try:
    from ._native_lexer import tokenize as _native_tokenize
    from ._native_lexer import parse_arithmetic as _native_parse
except ImportError:
    _native_tokenize=None
    _native_parse=None


def tokenize_reference(source,fail):
    tokens=[]
    pos=0
    while pos<len(source):
        m=TOKEN.match(source,pos)
        if m is None: fail("invalid Rune 2 expression token")
        token=m.group()
        if not token.isspace(): tokens.append(token)
        pos=m.end()
        if len(tokens)>128: fail("Rune 2 token budget exceeded")
    return tokens


def tokenize(source,fail):
    if _native_tokenize is None:
        return tokenize_reference(source,fail)
    # Unpaired surrogates are rejected by the reference scanner, not by
    # an encoding exception leaking from the native adapter.
    try:
        return _native_tokenize(source)
    except UnicodeEncodeError:
        return tokenize_reference(source,fail)
    except ValueError as exc:
        fail(str(exc))


def _native_expression(source,scope,functions):
    if _native_parse is None:return None
    try: raw=_native_parse(source)
    except UnicodeEncodeError:return None
    if raw is None:return None
    nodes=[]
    ops=("add","sub","mul","div","neg")
    for op,token,indices in raw:
        args=tuple(nodes[i] for i in indices)
        if op==0:node=Expr("const","number",value=float(token))
        elif op==1:
            if scope.get(token)!="number":return None
            node=Expr("local","number",value=token)
        elif 2<=op<=6:
            node=Expr(ops[op-2],"number",args)
        elif op==7:
            kinds=tuple(a.kind for a in args)
            if token in BUILTINS and kinds==BUILTINS[token]:
                node=Expr(token,"number",args)
            elif token in functions and functions[token].result=="number" and kinds==tuple(t for _,t in functions[token].inputs):
                node=Expr("call","number",args,token)
            else:return None
        else:return None
        nodes.append(node)
    return nodes[-1]


def parse_expression(source,scope,functions,fail):
    result=_native_expression(source,scope,functions)
    if result is not None:return result
    return parse_expression_reference(source,scope,functions,fail)


def parse_expression_reference(source,scope,functions,fail):
    tokens=tokenize(source,fail)
    tokens.append("")
    index=0
    nodes=0
    def peek(): return tokens[index]
    def take():
        nonlocal index
        token=peek()
        if not token: fail("incomplete Rune 2 expression")
        index+=1
        return token
    def expect(token):
        if take()!=token: fail("expected "+token)
    def node(op,kind,args=(),value=None):
        nonlocal nodes
        nodes+=1
        if nodes>64: fail("Rune 2 expression exceeds node budget")
        return Expr(op,kind,tuple(args),value)
    def expr(min_prec=0,depth=0):
        if depth>24: fail("Rune 2 expression nesting limit exceeded")
        token=take()
        if token=="(":
            lhs=expr(0,depth+1)
            expect(")")
        elif token=="when":
            condition=expr(0,depth+1)
            expect("then")
            yes=expr(0,depth+1)
            expect("otherwise")
            no=expr(0,depth+1)
            if condition.kind!="truth" or yes.kind!=no.kind: fail("when needs truth and matching branch types")
            lhs=node("choose",yes.kind,(condition,yes,no))
        elif token in ("not","+","-"):
            a=expr(25 if token=="not" else 60,depth+1)
            if token=="not" and a.kind=="truth": lhs=node("not","truth",(a,))
            elif token in ("+","-") and a.kind=="number": lhs=a if token=="+" else node("neg","number",(a,))
            else: fail("unary operator type mismatch")
        elif token in ("true","false"):
            lhs=node("const","truth",value=token=="true")
        elif NUMBER.fullmatch(token):
            lhs=node("const","number",value=float(token))
        elif peek()=="(":
            take()
            args=[]
            if peek()!=")":
                while True:
                    args.append(expr(0,depth+1))
                    if peek()!=",": break
                    take()
            expect(")")
            kinds=tuple(a.kind for a in args)
            if token in BUILTINS and kinds==BUILTINS[token]:
                lhs=node(token,"number",args)
            elif token in functions and kinds==tuple(t for _,t in functions[token].inputs):
                lhs=node("call",functions[token].result,args,token)
            else: fail("unknown function or argument type mismatch")
        elif token in scope:
            lhs=node("local",scope[token],value=token)
        else: fail("unknown Rune 2 value")
        compared=False
        while peek() in PRECEDENCE and PRECEDENCE[peek()]>=min_prec:
            op=take()
            p=PRECEDENCE[op]
            if p==30 and compared: fail("comparison chains require explicit and")
            rhs=expr(p+1,depth+1)
            if p==30:
                compared=True
                if lhs.kind!=rhs.kind or (lhs.kind=="truth" and op not in ("==","!=")): fail("comparison type mismatch")
                kind="truth"
            elif p<30:
                if lhs.kind!=rhs.kind or lhs.kind!="truth": fail("boolean operator needs truth")
                kind="truth"
            else:
                if lhs.kind!=rhs.kind or lhs.kind!="number": fail("arithmetic needs number")
                kind="number"
            lhs=node(OPERATORS[op],kind,(lhs,rhs))
        return lhs
    result=expr()
    if peek(): fail("unexpected Rune 2 expression token")
    return result
