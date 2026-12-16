"""Optional public-data audit; NumPy/sklearn needed only for this audit."""
import json, subprocess, sys
from pathlib import Path
import numpy as np
from sklearn.datasets import load_iris,load_digits,load_wine
from sklearn.model_selection import train_test_split


def evaluate(exe):
    results=[]
    for name,loader,scale,groups in [('iris',load_iris,10.,[[0],[1],[2]]),('wine',load_wine, np.array([20,10,5,40,200,5,6,2,5,20,3,5,2000]),[[0],[1],[2]]),('digits',load_digits,16.,[[0,1,2],[3,4,5],[6,7,8,9]])]:
        x,y=loader(return_X_y=True);x=x/scale;d=x.shape[1];c=int(y.max())+1;ridge=.1
        tr,te=train_test_split(np.arange(len(y)),test_size=.30,stratify=y,random_state=4102)
        rows=[f'{d} {c} {ridge} {len(groups)}'];stages=[];seen=[];classes=[]
        for group in groups:
            train=tr[np.isin(y[tr],group)];seen.extend(train);classes.extend(group);test=te[np.isin(y[te],classes)]
            rows.append(f'{len(train)} {len(test)}')
            rows.extend(str(y[i])+' '+' '.join(format(v,'.17g') for v in x[i]) for i in train)
            rows.extend(' '.join(format(v,'.17g') for v in x[i]) for i in test)
            stages.append((train,test,np.array(seen),list(classes)))
        data=subprocess.check_output([exe,'stream'],input='\n'.join(rows)+'\n',text=True,timeout=20).splitlines();at=0
        def fit(ix):
            a=np.column_stack((x[ix],np.ones(len(ix))));b=np.eye(c)[y[ix]]
            return np.linalg.solve(a.T@a+ridge*np.eye(d+1),a.T@b)
        for stage,(train,test,history,classes) in enumerate(stages):
            _,s,n,cells=data[at].split();at+=1;assert int(s)==stage and int(n)==len(history)
            predicted=np.array(list(map(int,data[at:at+len(test)])));at+=len(test)
            w=np.fromstring(data[at],sep=' ').reshape(d+1,c);at+=1
            oracle=fit(history);a=np.column_stack((x[test],np.ones(len(test))));reference=np.argmax(a@oracle,axis=1);recent=np.argmax(a@fit(train),axis=1)
            max_error=float(np.max(np.abs(w-oracle)));assert max_error<1e-8 and np.array_equal(predicted,reference),(name,stage,max_error)
            result={'dataset':name,'stage':stage+1,'seen':len(history),'test':len(test),'continual_correct':int(sum(predicted==y[test])),'pooled_correct':int(sum(reference==y[test])),'recent_only_correct':int(sum(recent==y[test])),'weight_max_error':max_error,'statistic_cells':int(cells)}
            results.append(result);print(result,flush=True)
        assert at==len(data)
    return results
if __name__=='__main__':
    result=evaluate(str(Path(sys.argv[1]).resolve()))
    if len(sys.argv)>2:
        with open(sys.argv[2],'x') as f:json.dump(result,f,indent=2)
