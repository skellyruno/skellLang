import {pathToFileURL} from "node:url";
import assert from "node:assert/strict";
const {multiplyTensors}=await import(pathToFileURL(process.argv[2]));
const n=384;
const a=Float64Array.from({length:n*n},(_,i)=>i%31);
const b=Float64Array.from({length:n*n},(_,i)=>i%19);
const reference=()=>{
  const c=new Float64Array(n*n);
  for(let i=0;i<n;i++)for(let k=0;k<n;k++){
    const x=a[i*n+k];
    for(let j=0;j<n;j++)c[i*n+j]+=x*b[k*n+j];
  }
  return c;
};
const expected=reference();
const times=[[],[]];
for(let trial=0;trial<8;trial++)for(let j=0;j<2;j++){
  const mode=(trial+j)%2;
  const start=performance.now();
  const c=mode?(await multiplyTensors(a,b,n,n,n,"cpu")).values:reference();
  const elapsed=performance.now()-start;
  assert.deepEqual(c,expected);
  if(trial>=3)times[mode].push(elapsed);
}
console.log("Tensor JS f64 384 median ms unchecked and checked",times.map(t=>t.sort((x,y)=>x-y)[2]),"first cell",expected[0]);
