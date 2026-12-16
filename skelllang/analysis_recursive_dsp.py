"""Offline owned audio-DSP research: bounded cubic feedforward plus linear feedback.
No binary inputs, arbitrary expression search, or deployment into audio callbacks.
"""
import numpy as np
from .analysis_discovery import vector, lag, simulate, TOL


def discover_recursive(x_values, y_values):
    x,y = vector(x_values),vector(y_values)
    if x.shape != y.shape:
        raise ValueError('length mismatch')
    split=len(x)*3//4
    tried=0
    for n,p in ((1,1),(1,2),(2,1),(2,2),(4,1),(4,2)):
        design=np.column_stack([lag(x,k) for k in range(n)]+[lag(y,k) for k in range(1,p+1)]+[x**3])
        c,_,rank,sv=np.linalg.lstsq(design[:split],y[:split],rcond=1e-10)
        tried+=1
        if rank!=design.shape[1] or sv[-1]<sv[0]*1e-9 or not np.isfinite(c).all():
            continue
        b,a,k=c[:n],c[n:n+p],float(c[-1])
        # Require both nonlinear feedforward and recursive structure.
        if abs(k)<1e-8 or np.max(np.abs(a))<1e-8 or np.sum(np.abs(a))>=.95 or np.max(np.abs(c))>16:
            continue
        err=float(np.max(np.abs(simulate(x,b,a,k)-y)))
        if err<=TOL:
            return {'status':'candidate','family':'recursive-cubic','b':b.tolist(),'feedback':a.tolist(),'cubic':k,'max_observed_error':err,'candidates_tried':tried}
    return {'status':'abstain','candidates_tried':tried}
