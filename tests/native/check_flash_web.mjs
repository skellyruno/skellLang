import assert from "node:assert/strict";
import fs from "node:fs";
import {performance} from "node:perf_hooks";
const load=async p=>(await WebAssembly.instantiate(fs.readFileSync(p))).instance.exports;
const [old,flash]=await Promise.all(process.argv.slice(2).map(load));
const planes=(m,n,a)=>{const data=new Float64Array(m["batch.memory"].buffer);return Array.from({length:a+1},(_,i)=>data.subarray(i*n,(i+1)*n));};
for(const n of [0,1,2,3,15,16,17,8191,8192,32768]){
 const [x,v,d,out]=planes(flash,n,3);
 for(let i=0;i<n;i++){x[i]=(i-7)/32;v[i]=(i%77-38);d[i]=1/60;}
 if(n){x[0]=-0;v[0]=-0;d[0]=1;}
 flash["batch.integrate"](n);
 for(let i=0;i<n;i++)assert(Object.is(out[i],old.integrate(x[i],v[i],d[i])));
 if(n>2){
   // Failed guard in the middle, but valid arithmetic: scalar fallback.
   x[2]=2**300;v[2]=0;d[2]=1;flash["batch.integrate"](n);
   for(let i=0;i<n;i++)assert(Object.is(out[i],old.integrate(x[i],v[i],d[i])));
   x[n-1]=NaN;assert.throws(()=>flash["batch.integrate"](n));
 }
}
for(const n of [-1,32769])assert.throws(()=>flash["batch.integrate"](n));
let [a,b,out]=planes(flash,2,2);
a.set([1,1e308]);b.set([1,2]);assert.throws(()=>flash["batch.guarded"](2));
a.set([1,2]);b.set([1,0]);assert.throws(()=>flash["batch.quotient"](2));
const n=8192;
const p=planes(old,n,3),q=planes(flash,n,3);
for(let i=0;i<n;i++){p[0][i]=q[0][i]=i/32;p[1][i]=q[1][i]=i%77-38;p[2][i]=q[2][i]=1/60;}
const expected=Float64Array.from(p[0],(x,i)=>old.integrate(x,p[1][i],p[2][i]));
const checkedJS=()=>{for(let i=0;i<n;i++){
 let x=q[0][i];const v=q[1][i],dt=q[2][i];
 if(!Number.isFinite(x)||!Number.isFinite(v)||!Number.isFinite(dt))throw Error("input");
 for(let j=0;j<4;j++){const product=v*dt;x=x+product;if(!Number.isFinite(product)||!Number.isFinite(x))throw Error("overflow");}
 q[3][i]=x;
}};
const uncheckedJS=()=>{for(let i=0;i<n;i++){
 const product=q[1][i]*q[2][i];let x=q[0][i];
 for(let j=0;j<4;j++)x+=product;
 q[3][i]=x;
}};
const tasks=[()=>old["batch.integrate"](n),()=>flash["batch.integrate"](n),checkedJS,uncheckedJS];
for(let i=0;i<100;i++)for(const f of tasks)f();
const times=tasks.map(()=>[]);
for(let trial=0;trial<9;trial++)for(let k=0;k<tasks.length;k++){
 const j=(k+trial)%tasks.length,start=performance.now();
 for(let i=0;i<256;i++)tasks[j]();
 times[j].push(performance.now()-start);
 assert.deepEqual(j===0?p[3]:q[3],expected);
}
const med=times.map(x=>x.sort((a,b)=>a-b)[4]);
console.log("SkellLang fused guarded: baseline SIMD %d ms, integrated SIMD %d ms, checked JS %d ms, unchecked JS %d ms",...med);
console.log("FLASH speedup: %dx vs previous SIMD, %dx vs checked JS",med[0]/med[1],med[2]/med[1]);
console.log("PASS: guarded fusion, scalar deoptimization, signed zero, invalid inputs, unused trap, division and capacity");
