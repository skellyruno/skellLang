"""Explicit, checked discovery CLI. Learning affects ordering, never proof admission."""
import argparse,json,subprocess,sys,tempfile
from contextlib import nullcontext
from pathlib import Path
if __package__ in (None,''):
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
try:
    from benchmarks.recursive_discovery import METHODS,ALL_METHODS,GENESIS_METHODS,LIVING_METHODS,DiscoveryPolicy,attempt,features
except ModuleNotFoundError:
    from recursive_discovery import METHODS,ALL_METHODS,GENESIS_METHODS,LIVING_METHODS,DiscoveryPolicy,attempt,features

from benchmarks.discovery_memory import DiscoveryMemory,namespace

def load_policy(path):
    # Historical counts are untrusted scheduling hints. Bounded data only;
    # never evaluate text or bypass the independent certificate checker.
    with path.open('rb') as f:data=f.read(1048577)
    if len(data)>1048576:raise ValueError('evidence size')
    p=json.loads(data)
    if not isinstance(p,dict) or p.get('format') not in ('skell-discovery-v1','skell-discovery-v2','skell-discovery-v3','skell-discovery-v4'):raise ValueError('evidence format')
    methods={'skell-discovery-v1':METHODS,'skell-discovery-v2':ALL_METHODS,'skell-discovery-v3':GENESIS_METHODS,'skell-discovery-v4':LIVING_METHODS}[p['format']]
    sets=[];seen=set()
    for key in ('training','validation'):
        records=p[key]
        if not isinstance(records,list) or not 3<=len(records)<=256:raise ValueError('evidence rows')
        rows=[]
        for expr,row in records:
            if not isinstance(expr,list) or not 1<=len(expr)<=3 or any(not isinstance(x,str) or len(x)>512 for x in expr):raise ValueError('evidence expression')
            if tuple(expr) in seen:raise ValueError('evidence overlap')
            seen.add(tuple(expr))
            if row['features']!=list(features(expr)) or set(row['attempts'])!=set(methods):raise ValueError('evidence features')
            for ok,cost in row['attempts'].values():
                if type(ok) is not bool or type(cost) is not int or not 0<=cost<=128:raise ValueError('evidence counts')
            rows.append(row)
        sets.append(rows)
    return DiscoveryPolicy(*sets,methods=methods)

def main(argv=None):
    parser=argparse.ArgumentParser(description='Discover and certify exact modular recurrence algorithms')
    parser.add_argument('--compiler',required=True,type=Path)
    parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--method',choices=('auto',)+LIVING_METHODS,default='auto')
    parser.add_argument('--right',action='store_true',help='right-to-left powering for linear recurrence backend')
    parser.add_argument('--table',action='store_true',help='precomputed factors for periodic backend')
    parser.add_argument('--evidence',type=Path,help='optional local training/validation search ledger')
    parser.add_argument('--memory',type=Path,help='opt-in local proof-order memory (single writer)')
    parser.add_argument('expressions',nargs='+')
    args=parser.parse_args(argv)
    try:
        if args.output.suffix!='.skell' or args.output.exists() or args.output.is_symlink():raise ValueError('new .skell output required')
        if (args.evidence or args.memory) and args.method!='auto':raise ValueError('evidence and memory require auto method')
        if args.memory and args.memory.resolve() in (args.output.resolve(),args.compiler.resolve(),args.evidence.resolve() if args.evidence else None):raise ValueError('memory path conflicts with input or output')
        compiler=str(args.compiler.resolve(strict=True))
        policy=load_policy(args.evidence) if args.evidence else None
        order=(args.method,) if args.method!='auto' else policy.route(features(args.expressions)) if policy else GENESIS_METHODS
        if args.method=='auto':order=tuple(order)+tuple(m for m in LIVING_METHODS if m not in order)
        with DiscoveryMemory(args.memory,namespace(compiler)) if args.memory else nullcontext() as memory:
            if memory:
                key=memory.key(args.expressions,args.right,args.table)
                order=memory.route(key,order)
            ledger=[]
            for method in order:
                result=attempt(args.expressions,method,args.right,args.table)
                item={k:v for k,v in result.items() if k not in ('source','certificate')};ledger.append(item)
                if not result['accepted']:continue
                with tempfile.TemporaryDirectory(prefix='skell-recurrence-') as folder:
                    candidate=Path(folder)/'candidate.skell';candidate.write_text(result['source'],encoding='utf-8')
                    check=subprocess.run([compiler,'check',str(candidate)],capture_output=True,timeout=30)
                    if check.returncode:
                        item['accepted']=False;item['reason']='compiler rejected emitted source';continue
                if memory:memory.remember(key,ledger)
                with args.output.open('x',encoding='utf-8') as f:f.write(result['source'])
                print(json.dumps({'method':method,'certificate':result['certificate'],'ledger':ledger},sort_keys=True))
                return 0
            if memory:memory.remember(key,ledger)
            print(json.dumps({'rejected':ledger}),file=sys.stderr);return 1
    except (ValueError,SyntaxError,TypeError,KeyError,OSError,subprocess.SubprocessError) as exc:
        print('Discovery rejected:',exc,file=sys.stderr);return 1
if __name__=='__main__':raise SystemExit(main())
