"""Local process-isolated execution of trusted compiled Skell kernels.
No network listener or remote code loading. Parent chooses a fixed native
library and export; bounded data-only messages carry numerical rows.
Pure deterministic kernels only: a failed chunk may execute again.
"""
from concurrent.futures import ThreadPoolExecutor
import ctypes
import math
import multiprocessing as mp
import os
from pathlib import Path
import re
import struct
import threading

MAX_ROWS=65536
CHUNK=128
MAX_MESSAGE=8192


def _worker(conn,path,symbol,arity,kind):
    try:
        dll=ctypes.CDLL(path);fn=getattr(dll,symbol)
        typ=ctypes.c_uint64 if kind=='Q' else ctypes.c_double
        fn.argtypes=[typ]*arity;fn.restype=typ
        conn.send_bytes(b'READY')
        while True:
            data=conn.recv_bytes(MAX_MESSAGE)
            if data==b'':return
            if len(data)<8:raise ValueError('truncated request')
            job,n=struct.unpack_from('<II',data)
            if not 1<=n<=CHUNK or len(data)!=8+8*n*arity:raise ValueError('request shape')
            rows=struct.iter_unpack('<'+kind*arity,data[8:])
            values=[fn(*row) for row in rows]
            conn.send_bytes(struct.pack('<II'+kind*n,job,n,*values))
    except (EOFError,OSError,ValueError,AttributeError):
        return
    finally:conn.close()


class Worker:
    def __init__(self,config,timeout):
        self.config=config;self.timeout=timeout;self.ctx=mp.get_context('spawn')
        self.process=None;self.conn=None;self.restarts=0
        self.start()

    def start(self):
        parent,child=self.ctx.Pipe(duplex=True)
        self.conn=parent
        self.process=self.ctx.Process(target=_worker,args=(child,*self.config),daemon=True)
        try:
            self.process.start();child.close()
            if not parent.poll(max(5.,self.timeout)) or parent.recv_bytes(16)!=b'READY':raise RuntimeError('worker startup')
        except BaseException:
            child.close();self.stop();raise

    def stop(self):
        p=self.process;c=self.conn
        self.process=self.conn=None
        if c is not None:c.close()
        if p is not None and p.pid is not None:
            if p.is_alive():p.terminate()
            p.join(.5)
            if p.is_alive():p.kill();p.join(1.)
            if p.is_alive():raise RuntimeError('worker did not stop')
            p.close()

    def request(self,job,rows):
        arity,kind=self.config[2:];n=len(rows)
        data=struct.pack('<II'+kind*(n*arity),job,n,*(v for row in rows for v in row))
        for attempt in range(2):
            try:
                if self.process is None:self.start()
                if not self.process.is_alive():raise EOFError('worker exited')
                self.conn.send_bytes(data)
                if not self.conn.poll(self.timeout):raise TimeoutError('worker deadline')
                result=self.conn.recv_bytes(MAX_MESSAGE)
                if len(result)!=8+n*8 or struct.unpack_from('<II',result)!=(job,n):raise ValueError('response shape')
                values=struct.unpack_from('<'+kind*n,result,8)
                if kind=='d' and any(not math.isfinite(v) for v in values):raise ValueError('nonfinite output')
                return values
            except (EOFError,OSError,ValueError,TimeoutError):
                self.stop()
                if attempt:raise RuntimeError('native chunk failed after bounded retry') from None
                self.restarts+=1;self.start()
        raise RuntimeError('unreachable')


class ComputePool:
    """Bounded persistent workers; result order is stable; no partial return.
    Trusted library must remain immutable and pure throughout pool lifetime.
    This is process recovery, not an OS sandbox or network security boundary.
    """
    def __init__(self,library,symbol,arity,kind='d',workers=2,timeout=5.):
        if type(arity) is not int or not 1<=arity<=6 or kind not in ('d','Q') or type(workers) is not int or not 1<=workers<=8 or not .1<=timeout<=60 or not re.fullmatch(r'sk_[A-Za-z0-9_]{1,80}',symbol):raise ValueError('pool configuration')
        path=Path(library).resolve(strict=True)
        if not path.is_file():raise ValueError('trusted library required')
        self.config=(str(path),symbol,arity,kind);self.workers=[];self.lock=threading.Lock();self.closed=False
        try:
            for _ in range(workers):self.workers.append(Worker(self.config,timeout))
        except BaseException:
            self.close();raise

    def close(self):
        with self.lock:
            if self.closed:return
            self.closed=True
            for w in self.workers:w.stop()

    def __enter__(self):return self
    def __exit__(self,*_):self.close()

    def run(self,rows):
        with self.lock:
            if self.closed:raise RuntimeError('closed compute pool')
            arity,kind=self.config[2:];checked=[]
            for row in rows:
                if len(checked)==MAX_ROWS or type(row) not in (tuple,list) or len(row)!=arity:raise ValueError('input shape or budget')
                if kind=='Q':
                    if any(type(v) is not int or not 0<=v<(1<<64) for v in row):raise ValueError('u64 domain')
                else:
                    try:valid=all(type(v) in (int,float) and math.isfinite(v) for v in row)
                    except OverflowError:valid=False
                    if not valid:raise ValueError('binary64 domain')
                checked.append(tuple(row))
            chunks=[checked[i:i+CHUNK] for i in range(0,len(checked),CHUNK)]
            outputs=[None]*len(chunks)
            def lane(index,w):
                for j in range(index,len(chunks),len(self.workers)):outputs[j]=w.request(j,chunks[j])
            with ThreadPoolExecutor(max_workers=len(self.workers)) as threads:
                tasks=[threads.submit(lane,i,w) for i,w in enumerate(self.workers)]
                for t in tasks:t.result()
            return [v for group in outputs for v in group]
