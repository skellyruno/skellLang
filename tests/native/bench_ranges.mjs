import {execFileSync} from "node:child_process";
import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const root=fs.mkdtempSync(path.join(os.tmpdir(),"range-bench-"));
function load(exe,name,tag){
  const dest=path.join(root,tag+".wasm");
  execFileSync(exe,["compile","examples/collections/"+name+".skell",dest]);
  const bytes=fs.readFileSync(dest);
  console.log(tag,bytes.length,"bytes");
  return new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports;
}
function finite(x){if(!Number.isFinite(x))throw RangeError();return x;}
function heat(n,r,p,q,checked){
  if(checked){
    if(![n,p,q].every(Number.isInteger)||n<0||n>32||q<0||q>=32)throw RangeError();
    if(finite(r)<0||r>.5||p<1||p>30)return -1;
  }
  const a=new Float64Array(64);a[p]=1;
  let row=0;
  for(let i=0;i<n;i++,row=32-row)for(let j=1;j<31;j++){
    const k=row+j;
    // Initial values in [0,1] and stable ratio keep arithmetic finite.
    a[32-row+j]=a[k]+r*(a[k-1]-2*a[k]+a[k+1]);
  }
  return a[row+q];
}
function measure(name,fn,count){
  const times=[];let sum=0;
  for(let j=0;j<12;j++){
    const start=performance.now();
    for(let i=0;i<count;i++)sum+=fn(i);
    times.push((performance.now()-start)*1000/count);
  }
  console.log(name,times.slice(3).sort((a,b)=>a-b)[4].toFixed(3),"us/call",sum);
  return sum;
}
try{
  const current=load(process.argv[2],"flow","current");
  const {screened,network}=load(process.argv[2],"solvers","solvers");
  const run=(label,fn)=>measure(label,i=>fn(32,.25,1+i%30,16),2000);
  const expected=run("JS unchecked",(n,r,p,q)=>heat(n,r,p,q,false));
  assert.equal(run("JS domain checked",(n,r,p,q)=>heat(n,r,p,q,true)),expected);
  if(process.argv[3])assert.equal(run("previous WASM",load(process.argv[3],"flow","previous").heat),expected);
  assert.equal(run("checked WASM",current.heat),expected);
  measure("screened WASM",i=>screened(48,1+i%5,16),1000);
  measure("network WASM",i=>network(768,.08,.5,0,1,(i%10)/10),1000);
}finally{fs.rmSync(root,{recursive:true,force:true});}
