import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import {spawnSync} from "node:child_process";
import {performance} from "node:perf_hooks";
const compiler=path.resolve(process.argv[2]),dir=fs.mkdtempSync(path.join(os.tmpdir(),"skell-sums-"));
const source=path.resolve("examples/collections/summation.skell");
const run=args=>{const r=spawnSync(compiler,args,{encoding:"utf8",timeout:30000});assert.equal(r.status,0,r.stderr);return r.stdout;};
const u=x=>BigInt.asUintN(64,x);
try{
 const proof=JSON.parse(run(["inspect",source])).recipes;
 for(const name of ["cubic","squares","rejectsum"])assert.equal(proof.find(r=>r.signature.startsWith(name+" ")).proof.symbolic_polynomial_sums,name==="rejectsum"?0:1);
 const modes=[false,true].map(opt=>{
   const out=path.join(dir,opt?"opt.wasm":"raw.wasm");
   run(["compile",source,out,...(opt?[]:["--no-opt"])]);
   return new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(out))).exports;
 });
 let seed=1n;
 const next=()=>seed=u(seed*6364136223846793005n+1442695040888963407n);
 for(let j=0;j<8000;++j){
   const start=next(),step=next(),n=j%129;
   let i=start,a=0n,b=0n;
   for(let k=0;k<n;++k){a=u(a+i*i*i+i);i=u(i+step);b=u(b+i*i);}
   for(const f of modes){assert.equal(u(f.cubic(start,step,n)),u(a+i));assert.equal(u(f.squares(start,step,n)),b);}
 }
 for(const n of [0,1,2,3,4,4096])for(const f of modes){
   let i=~0n,a=0n,b=0n;for(let k=0;k<n;++k){a=u(a+i*i*i+i);i=u(i+3n);b=u(b+i*i);}
   assert.equal(u(f.cubic(~0n,3n,n)),u(a+i));assert.equal(u(f.squares(~0n,3n,n)),b);
 }
 for(const f of modes)for(const n of [-1,.5,4097,NaN,Infinity])assert.throws(()=>f.cubic(1n,2n,n),WebAssembly.RuntimeError);
 const work=f=>{let s=0n;for(let j=0;j<4096;++j)s=u(s+f.cubic(BigInt(j),3n,4096));return s;};
 const expected=work(modes[0]);assert.equal(work(modes[1]),expected);
 const samples=[[],[]];
 for(let j=0;j<9;++j)for(const mode of j%2?[1,0]:[0,1]){
   const begin=performance.now();assert.equal(work(modes[mode]),expected);if(j>=2)samples[mode].push(performance.now()-begin);
 }
 const med=a=>a.sort((x,y)=>x-y)[Math.floor(a.length/2)];
 const raw=med(samples[0]),opt=med(samples[1]);
 console.log("Polynomial summation: raw",raw.toFixed(6),"ms optimized",opt.toFixed(6),"ms speedup",(raw/opt).toFixed(3));
 console.log("PASS: degree-three polynomial summation, both assignment orders, wrap and count traps");
}finally{fs.rmSync(dir,{recursive:true,force:true});}
