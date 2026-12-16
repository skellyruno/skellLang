"""Opt-in bounded, local proof-order memory. Never cache proof admission.
Only an exact problem/version digest and method outcomes are persisted.
Digests of simple expressions are not a confidentiality guarantee.
"""
import hashlib
import json
import os
import tempfile
import sys
from pathlib import Path

METHODS=('newton','unit','closure','adic','periodic','weighted','geometric')
FORMAT='skell-discovery-memory-v1'
MAX_RECORDS=128
MAX_BYTES=65536


def digest(value):
    return hashlib.sha256(json.dumps(value,separators=(',',':'),sort_keys=True).encode()).hexdigest()


def namespace(compiler):
    h=hashlib.sha256()
    root=Path(__file__).resolve().parent
    for name in ('finite_difference.py','linear_orbit.py','adic_orbit.py','periodic_orbit.py','orbit_certificate.py','recursive_discovery.py','discovery_order.py','discovery_memory.py'):
        h.update(name.encode()+b'\0'+hashlib.sha256((root/name).read_bytes()).digest())
    h.update(hashlib.sha256((root.parent/'tools/discover_recurrence.py').read_bytes()).digest())
    h.update(str(sys.version_info[:3]).encode())
    with Path(compiler).open('rb') as f:
        for block in iter(lambda:f.read(65536),b''):h.update(block)
    return h.hexdigest()


def valid_digest(value):
    return isinstance(value,str) and len(value)==64 and all(c in '0123456789abcdef' for c in value)


class DiscoveryMemory:
    def __init__(self,path,scope):
        self.path=Path(path);self.scope=scope
        self.lock=self.path.with_name(self.path.name+'.lock')
        self.records=[]
        if not valid_digest(scope):raise ValueError('memory scope')

    def __enter__(self):
        # Exclusive writer, fail closed if another session owns the lock.
        with self.lock.open('x'):pass
        try:
            if self.path.is_symlink():raise ValueError('memory symlink')
            if self.path.exists():
                if not self.path.is_file():raise ValueError('memory must be a regular file')
                with self.path.open('rb') as f:raw=f.read(MAX_BYTES+1)
                if len(raw)>MAX_BYTES:raise ValueError('memory size')
                data=json.loads(raw)
                if not isinstance(data,dict) or set(data)!= {'format','scope','records'} or data['format']!=FORMAT or not valid_digest(data['scope']):raise ValueError('memory format')
                records=data['records'];seen=set()
                if not isinstance(records,list) or len(records)>MAX_RECORDS:raise ValueError('memory records')
                for r in records:
                    if not isinstance(r,dict) or set(r)!= {'key','winner','failed'} or not valid_digest(r['key']) or r['key'] in seen:raise ValueError('memory key')
                    seen.add(r['key'])
                    failed=r['failed'];winner=r['winner']
                    if (winner is not None and winner not in METHODS) or not isinstance(failed,list) or len(failed)>len(METHODS) or any(m not in METHODS for m in failed) or len(set(failed))!=len(failed) or winner in failed:raise ValueError('memory method')
                # Changed compiler or proof engine: no stale hints reused.
                if data['scope']==self.scope:self.records=records
            return self
        except BaseException:
            self.lock.unlink();raise

    def __exit__(self,*_):
        self.lock.unlink()

    def key(self,expressions,right,table):
        return digest([list(expressions),bool(right),bool(table)])

    def route(self,key,order):
        order=tuple(order)
        r=next((r for r in self.records if r['key']==key),None)
        if not r or r['winner'] not in order:return order
        winner=r['winner']
        # Try the learned success first; untried methods next, then known
        # failures. Never remove an alternative, even for corrupted hints.
        return (winner,)+tuple(m for m in order if m!=winner and m not in r['failed'])+tuple(m for m in order if m in r['failed'])

    def remember(self,key,ledger):
        winner=next((r['method'] for r in ledger if r['accepted']),None)
        failed=[r['method'] for r in ledger if not r['accepted']]
        previous=next((r for r in self.records if r['key']==key),None)
        # Preserve negative experience from previous sessions; update on
        # fresh evidence. A newly successful method ceases to be a failure.
        if previous:failed=list(dict.fromkeys(previous['failed']+failed))
        failed=[m for m in failed if m!=winner]
        record={'key':key,'winner':winner,'failed':failed}
        if self.records and self.records[-1]==record:return
        self.records=[r for r in self.records if r['key']!=key]
        self.records.append(record)
        self.records=self.records[-MAX_RECORDS:]
        raw=json.dumps({'format':FORMAT,'scope':self.scope,'records':self.records},separators=(',',':')).encode()
        if len(raw)>MAX_BYTES:raise ValueError('memory size')
        fd,tmp=tempfile.mkstemp(prefix='skell-memory-',dir=self.path.parent)
        try:
            with os.fdopen(fd,'wb') as f:f.write(raw);f.flush();os.fsync(f.fileno())
            os.replace(tmp,self.path)
        finally:
            if os.path.exists(tmp):os.unlink(tmp)
