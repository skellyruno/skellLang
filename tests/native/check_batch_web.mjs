import assert from "node:assert/strict";
import fs from "node:fs";
import {performance} from "node:perf_hooks";
const [rawPath,optPath,batchPath]=process.argv.slice(2);
const load=async path=>(await WebAssembly.instantiate(fs.readFileSync(path))).instance.exports;
const raw=await load(rawPath), opt=await load(optPath), bulk=await load(batchPath);
assert(fs.statSync(optPath).size < fs.statSync(rawPath).size);
assert.deepEqual(Object.keys(raw),Object.keys(opt));
assert.equal(bulk["batch.memory"].buffer.byteLength,16*65536);
assert.throws(()=>bulk["batch.memory"].grow(1));
const n=8192,mem=new Float64Array(bulk["batch.memory"].buffer);
const x=mem.subarray(0,n),v=mem.subarray(n,2*n),dt=mem.subarray(2*n,3*n),out=mem.subarray(3*n,4*n);
for(let i=0;i<n;i++){x[i]=(i-4096)/32;v[i]=i%77-38;dt[i]=1/60;}
bulk["batch.integrate"](n);
for(let i=0;i<n;i++){
  const expected=raw.integrate(x[i],v[i],dt[i]);
  assert(Object.is(opt.integrate(x[i],v[i],dt[i]),expected));
  assert(Object.is(out[i],expected));
  assert(Object.is(opt.distance(x[i],v[i]),raw.distance(x[i],v[i])));
}
for(const m of [raw,opt,bulk]){
  assert.throws(()=>m.integrate(Infinity,0,0));
  assert.throws(()=>m.integrate(1e308,1e308,2));
}
const before=out.slice();
for(const count of [-1,32769])assert.throws(()=>bulk["batch.integrate"](count));
bulk["batch.integrate"](0);
assert.deepEqual(out,before);
x[0]=-0;v[0]=-0;dt[0]=1;
bulk["batch.integrate"](n);assert(Object.is(out[0],-0));
x[0]=NaN;assert.throws(()=>bulk["batch.integrate"](n));x[0]=1;
const expected=Float64Array.from(x,(z,i)=>raw.integrate(z,v[i],dt[i]));
const scalar=()=>{for(let i=0;i<n;i++)out[i]=opt.integrate(x[i],v[i],dt[i]);};
const batch=()=>bulk["batch.integrate"](n);
for(let i=0;i<100;i++){scalar();batch();}
let timings=[[],[]];
for(let trial=0;trial<9;trial++){
  for(const mode of trial%2?[1,0]:[0,1]){
    const fn=mode?batch:scalar;
    const start=performance.now();
    for(let k=0;k<256;k++)fn();
    timings[mode].push(performance.now()-start);
    assert.deepEqual(out,expected);
  }
}
const med=times=>times.sort((a,b)=>a-b)[4];
console.log("WASM batch: %d entities, scalar %d ms, bulk %d ms, speedup %dx",n,med(timings[0]),med(timings[1]),med(timings[0])/med(timings[1]));
console.log("WASM whole-program bytes",fs.statSync(rawPath).size,"->",fs.statSync(optPath).size);
console.log("PASS: bulk parity, negative zero, overflow traps, bounds and fixed memory");
