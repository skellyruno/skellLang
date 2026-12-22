"""Codex typed expressions: semantic checking precedes target lowering."""
from __future__ import annotations
import ast
import json
from .typed_ir import Expr
from .codex import TYPES,NUMBER,allowed_text_char,symbol

ARITH={ast.Add:"add",ast.Sub:"sub",ast.Mult:"mul",ast.Div:"div"}
COMPARE={ast.Eq:"eq",ast.NotEq:"ne",ast.Lt:"lt",ast.LtE:"le",ast.Gt:"gt",ast.GtE:"ge"}
LIBRARY={"abs":1,"root":1,"min":2,"max":2,"clamp":3,"floor":1,"ceil":1,"lerp":3}

def _choices(source, c):
    """Lower Rune choices to private AST calls, preserving quoted literals."""
    import io
    import tokenize
    marker = "__sk_choose"
    while marker in source:
        marker += "_"
    # At each delimiter depth a choice has a condition, yes and no arm.
    # A completed inner choice stops at its parent's next separator.
    stack = []
    depth = cursor = 0
    out = []
    try:
        for token in tokenize.generate_tokens(io.StringIO(source).readline):
            word = token.string
            if token.type not in (tokenize.NAME, tokenize.OP, tokenize.ENDMARKER):
                continue
            if word == "when":
                out.extend((source[cursor:token.start[1]], marker+"("))
                cursor = token.end[1]
                stack.append([depth, 0])
                continue
            if word in ("then", "otherwise", ",", ")", "]", ""):
                end = token.start[1] if word else len(source)
                while stack and stack[-1] == [depth, 2]:
                    out.extend((source[cursor:end], ")"))
                    cursor = end
                    stack.pop()
                if word in ("then", "otherwise"):
                    stage = 0 if word == "then" else 1
                    if not stack or stack[-1] != [depth, stage]:
                        c.fail("expected when CONDITION then VALUE otherwise VALUE")
                    stack[-1][1] += 1
                    out.extend((source[cursor:end], ","))
                    cursor = token.end[1]
                elif stack and stack[-1][0] == depth:
                    c.fail("incomplete when expression")
            if word in ("(", "["):
                depth += 1
            elif word in (")", "]"):
                depth -= 1
    except (tokenize.TokenError, IndentationError):
        c.fail("invalid when expression")
    if stack or depth:
        c.fail("incomplete when expression")
    out.append(source[cursor:])
    return "".join(out), marker

def parse(source,c,scope,calls=True):
    if len(source)>512:c.fail("expression too long; split it with skell let")
    marker=None
    try:
        try:
            tree=ast.parse(source,mode="eval").body
        except SyntaxError:
            # Existing legal programs may use when or then as identifiers.
            if "when" not in source:raise
            source,marker=_choices(source,c)
            tree=ast.parse(source,mode="eval").body
    except (SyntaxError,ValueError,RecursionError): c.fail("invalid expression")
    if sum(1 for _ in ast.walk(tree))>64:c.fail("expression too complex")
    def visit(n):
        if isinstance(n,ast.Constant):
            if type(n.value) in (int,float):
                token=ast.get_source_segment(source,n)
                if token is None or not NUMBER.fullmatch(token):c.fail("use a decimal number with up to nine digits per part")
                return Expr("const","number",value=float(token))
            if isinstance(n.value,str):
                if len(n.value)>200 or any(not allowed_text_char(x) for x in n.value):c.fail("text must contain up to 200 permitted Unicode scalar values")
                return Expr("const","text",value=n.value)
        if isinstance(n,ast.Name):
            if n.id in ("true","false"):return Expr("const","truth",value=n.id=="true")
            if scope.get(n.id) in TYPES:return Expr("local",scope[n.id],value=n.id)
        if isinstance(n,ast.Subscript) and isinstance(n.value,ast.Name):
            i=visit(n.slice)
            if i.kind!="number":c.fail("Vault index must be a number")
            return Expr("index",c.index_type(n.value.id,scope),(i,),n.value.id)
        if isinstance(n,ast.Attribute) and isinstance(n.value,ast.Name):
            r=scope.get(n.value.id)
            if r in c.records and n.attr in c.records[r]:
                return Expr("field",c.records[r][n.attr],value=n.value.id+"."+n.attr)
        if isinstance(n,ast.UnaryOp):
            a=visit(n.operand)
            if isinstance(n.op,(ast.UAdd,ast.USub)) and a.kind=="number":
                return Expr("pos" if isinstance(n.op,ast.UAdd) else "neg","number",(a,))
            if isinstance(n.op,ast.Not) and a.kind=="truth":return Expr("not","truth",(a,))
        if isinstance(n,ast.BinOp):
            a,b=visit(n.left),visit(n.right)
            if a.kind==b.kind=="number" and type(n.op) in ARITH:
                return Expr(ARITH[type(n.op)],"number",(a,b))
            if a.kind==b.kind=="text" and isinstance(n.op,ast.Add):
                return Expr("join","text",(a,b))
        if isinstance(n,ast.Compare) and len(n.ops)==1:
            a,b=visit(n.left),visit(n.comparators[0])
            if a.kind==b.kind and type(n.ops[0]) in COMPARE and (a.kind=="number" or isinstance(n.ops[0],(ast.Eq,ast.NotEq))):
                return Expr(COMPARE[type(n.ops[0])],"truth",(a,b))
        if isinstance(n,ast.BoolOp):
            args=tuple(visit(x) for x in n.values)
            if all(x.kind=="truth" for x in args):return Expr("and" if isinstance(n.op,ast.And) else "or","truth",args)
        if isinstance(n,ast.Call) and isinstance(n.func,ast.Name) and not n.keywords:
            key=n.func.id
            if key==marker:
                if len(n.args)!=3:c.fail("when needs three expressions")
                test,yes,no=map(visit,n.args)
                if test.kind!="truth" or yes.kind!=no.kind or yes.kind not in TYPES:
                    c.fail("when needs truth and matching branch types")
                return Expr("choose",yes.kind,(test,yes,no))
            if key in c.functions:
                if not calls:c.fail("function calls are not allowed in this context")
                args=tuple(visit(x) for x in n.args)
                inputs,result=c.functions[key]
                if tuple(x.kind for x in args)!=inputs:c.fail("function input count or type does not match")
                return Expr("call",result,args,key)
            # New library namespace is explicit: no collision with a user's
            # existing function named abs, min, root, etc.
        if isinstance(n,ast.Call) and isinstance(n.func,ast.Attribute) and isinstance(n.func.value,ast.Name) and n.func.value.id=="rune" and not n.keywords:
            key=n.func.attr
            if key in LIBRARY:
                args=tuple(visit(x) for x in n.args)
                if len(args)!=LIBRARY[key] or any(a.kind!="number" for a in args):c.fail("Rune library arguments must be numbers with matching arity")
                return Expr("library","number",args,key)
        c.fail("unsupported expression or unknown name; check types and earlier declarations")
    return visit(tree)

def emit(e,c,scope):
    """Only target-specific lowering happens here; types are already resolved."""
    if e.op=="const":
        if e.kind=="truth":return "true" if e.value else "false"
        if e.kind=="number":return repr(e.value)
        if c.web:return json.dumps(e.value)
        return 'std::string("'+"".join("\\x%02x"%b for b in e.value.encode("utf-8"))+'")'
    if e.op=="local":return symbol(e.value)
    if e.op=="field":return c.member(*e.value.split(".",1))
    args=[emit(a,c,scope) for a in e.args]
    if e.op=="choose":return f"({args[0]} ? {args[1]} : {args[2]})"
    if e.op=="index":return c.indexed(e.value,args[0],scope)[0]
    if e.op=="call":return symbol(e.value)+"("+", ".join(args)+")"
    prefix="rt." if c.web else "rt::"
    if e.op=="library":return prefix+"lib_"+e.value+"("+", ".join(args)+")"
    if e.op in ("div","join"):return prefix+("divide" if e.op=="div" else "join")+"("+", ".join(args)+")"
    if e.op in ("pos","neg","not"):
        return "("+{"pos":"+","neg":"-","not":"!"}[e.op]+args[0]+")"
    if e.op in ("and","or"):return "("+(" && " if e.op=="and" else " || ").join(args)+")"
    ops={"add":"+","sub":"-","mul":"*","eq":"===" if c.web else "==","ne":"!==" if c.web else "!=",
         "lt":"<","le":"<=","gt":">","ge":">="}
    s=args[0]+" "+ops[e.op]+" "+args[1]
    return prefix+"finite("+s+")" if e.kind=="number" else "("+s+")"
