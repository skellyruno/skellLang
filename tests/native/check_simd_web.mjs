import assert from "node:assert/strict";
import fs from "node:fs";
import {performance} from "node:perf_hooks";
const load=async p=>(await WebAssembly.instantiate(fs.readFileSync(p))).instance.exports;
const [scalar,bulk,simd]=await Promise.all(process.argv.slice(2).map(load));
const views=(m,n)=>{
  const a=new Float64Array(m["batch.memory"].buffer);
  return [0,1,2,3].map(i=>a.subarray(i*n,(i+1)*n));
};
for(const n of [0,1,2,3,15,16,17,8191,8192,32768]){
  const [x,v,dt,out]=views(simd,n);
  for(let i=0;i<n;i++){x[i]=(i-7)/32;v[i]=i%77-38;dt[i]=1/60;}
  if(n){x[0]=-0;v[0]=-0;dt[0]=1;}
  simd["batch.integrate"](n);
  for(let i=0;i<n;i++)assert(Object.is(out[i],scalar.integrate(x[i],v[i],dt[i])));
  if(n){x[n-1]=NaN;assert.throws(()=>simd["batch.integrate"](n));}
}
for(const n of [-1,32769])assert.throws(()=>simd["batch.integrate"](n));
const [x,v,dt,out]=views(simd,2);
x.set([1,1e308]);v.set([1,1e308]);dt.set([1,2]);
assert.throws(()=>simd["batch.integrate"](2));
const n=8192;
const a=views(simd,n),b=views(bulk,n);
for(let i=0;i<n;i++){a[0][i]=b[0][i]=i/32;a[1][i]=b[1][i]=i%77-38;a[2][i]=b[2][i]=1/60;}
const expected=Float64Array.from(a[0],(x,i)=>scalar.integrate(x,a[1][i],a[2][i]));
const js=()=>{for(let i=0;i<n;i++)a[3][i]=a[0][i]+a[1][i]*a[2][i];};
const checkedJS=()=>{for(let i=0;i<n;i++){
  const x=a[0][i],v=a[1][i],dt=a[2][i],p=v*dt,y=x+p;
  if(!Number.isFinite(x)||!Number.isFinite(v)||!Number.isFinite(dt)||!Number.isFinite(p)||!Number.isFinite(y))throw Error("nonfinite");
  a[3][i]=y;
}};
const tasks=[()=>bulk["batch.integrate"](n),()=>simd["batch.integrate"](n),checkedJS,js];
for(let i=0;i<100;i++)for(const fn of tasks)fn();
const times=tasks.map(()=>[]);
for(let trial=0;trial<9;trial++)for(let k=0;k<tasks.length;k++){
  const j=(k+trial)%tasks.length,start=performance.now();
  for(let i=0;i<256;i++)tasks[j]();
  times[j].push(performance.now()-start);
  assert.deepEqual(j===0?b[3]:a[3],expected);
}
const med=times.map(t=>t.sort((a,b)=>a-b)[4]);
console.log("SIMD entity update median ms: scalar WASM %d, SIMD WASM %d, checked JS %d, unchecked JS %d",...med);
console.log("SIMD speedup over scalar bulk: %dx",med[0]/med[1]);
console.log("PASS: SIMD pair/tail/bounds/finite parity including maximum capacity");
