"""Independent public-data audit. No test outcomes used for selection."""
import json, subprocess, sys
import numpy as np
from sklearn.datasets import load_iris, load_wine, load_digits
from sklearn.model_selection import train_test_split

def main(exe):
    results=[]
    for name,loader in [('iris',load_iris),('wine',load_wine),('digits',load_digits)]:
        x,y=loader(return_X_y=True); d=x.shape[1]; c=int(y.max())+1
        for seed in (4170,4171,4172):
            train,rest=train_test_split(np.arange(len(y)),test_size=.5,stratify=y,random_state=seed)
            valid,test=train_test_split(rest,test_size=.5,stratify=y[rest],random_state=seed+100)
            # Fit normalization only on training. Clip held-out domain explicitly.
            scale=np.maximum(np.max(np.abs(x[train]),axis=0),1.)
            z=np.clip(x/scale,-100.,100.)
            rows=[f'{d} {c} {len(train)} {len(valid)} {len(test)} .5']
            for split in (train,valid,test):
                rows.extend(str(y[i])+' '+' '.join(format(v,'.17g') for v in z[i]) for i in split)
            values=list(map(int,subprocess.check_output([exe],input='\n'.join(rows)+'\n',text=True,timeout=60).split()))
            result=dict(zip(('features','selected_features','validation_base','validation_selected','validation_n','test_base','test_selected','test_n','candidates'),values));result.update(dataset=name,seed=seed);results.append(result)
    print(json.dumps(results,indent=2))
if __name__=='__main__':main(sys.argv[1])
