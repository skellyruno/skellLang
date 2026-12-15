import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import {spawnSync} from "node:child_process";
import {performance} from "node:perf_hooks";
const compiler=path.resolve(process.argv[2]),dir=fs.mkdtempSync(path.join(os.tmpdir(),"symbolic-"));
const source=path.resolve("examples/collections/symbolic.skell");
const run=(args)=>{const r=spawnSync(compiler,args,{encoding:"utf8",timeout:15000});assert.equal(r.status,0,r.stderr);return r.stdout;};
const u=x=>BigInt.asUintN(64,x);
try{
 const report=JSON.parse(run(["inspect",source])).recipes;
 const proof=name=>report.find(r=>r.signature.startsWith(name+" ")).proof;
 assert(proof("cancellation").symbolic_nodes_removed>=8);
 assert(proof("factorized").symbolic_nodes_removed>0);
 assert(proof("separable").symbolic_nodes_removed>=8);
 assert.equal(proof("recurrence").symbolic_loops,1);
 assert.equal(proof("nonadditive").symbolic_affine_loops,1);
 assert.equal(proof("affine").symbolic_affine_loops,1);
 assert.equal(proof("nonlinear").symbolic_loops,0);
 assert(proof("factorized").symbolic_verified_candidates>=1);
 assert.equal(proof("zeroeffect").symbolic_expressions,0);
 assert.equal(proof("checkedpack").symbolic_expressions,0);
 const modes=[];
 for(const opt of [false,true]){
   const dest=path.join(dir,opt?"opt.wasm":"raw.wasm");
   run(["compile",source,dest,...(opt?[]:["--no-opt"])]);
   modes.push(new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(dest))).exports);
 }
 let seed=123456789n;
 const next=()=>{seed=u(seed*6364136223846793005n+1442695040888963407n);return seed;};
 for(let i=0;i<12000;i++){
   const a=next(),b=next(),c=next(),d=next(),n=i%129;
   for(const f of modes){
     assert.equal(f.cancellation(a,b,c),0n);
     assert.equal(u(f.factorized(a,b,c,d)),u(a*(b+c+d)));
     assert.equal(u(f.separable(a,b,c,d)),u((a+b)*(c+d)));
     assert.equal(u(f.coefficient(a)),u(7n*a));
     assert.equal(u(f.recurrence(a,b,c,d,n)),u(a+BigInt(n)*b*(c+d)));
     let v=a;for(let j=0;j<8;j++)v=u(v*b);
     assert.equal(u(f.nonadditive(a,b,8)),v);
     let affine=a;for(let k=0;k<n;k++)affine=u(affine*b+c);
     assert.equal(u(f.affine(a,b,c,n)),affine);
     assert.equal(u(f.nonlinear(a,2)),u(a*a*a*a));
     assert.equal(u(f.largeconst()),(1n<<64n)-1n);
   }
 }
 for(const f of modes){
   assert.equal(u(f.recurrence(1n,2n,3n,4n,4096)),57345n);
   for(const a of [0n,1n,2n,3n,(1n<<64n)-1n])for(const n of [0,1,2,63,64,1023,4096]){
     let v=7n;for(let k=0;k<n;k++)v=u(v*a+11n);
     assert.equal(u(f.affine(7n,a,11n,n)),v);
   }
   for(const count of [-1,.5,4097,NaN,Infinity])assert.throws(()=>f.recurrence(1n,2n,3n,4n,count),WebAssembly.RuntimeError);
   assert.throws(()=>f.affine(1n,2n,3n,4097),WebAssembly.RuntimeError);
   assert.throws(()=>f.zeroeffect(1n,0n),WebAssembly.RuntimeError);
   assert.throws(()=>f.checkedpack(-1),WebAssembly.RuntimeError);
 }
 const rounds=[[],[]];let checksum=0n;
 const work=f=>{let result=0n;for(let i=0;i<4096;i++)result=u(result+f.recurrence(BigInt(i),3n,5n,7n,4096));return result;};
 const expected=work(modes[0]);assert.equal(work(modes[1]),expected);
 for(let round=0;round<9;round++)for(const j of round%2?[1,0]:[0,1]){
   const t=performance.now();checksum=work(modes[j]);const ms=performance.now()-t;
   assert.equal(checksum,expected);if(round>=2)rounds[j].push(ms);
 }
 const median=a=>a.sort((x,y)=>x-y)[Math.floor(a.length/2)];
 const raw=median(rounds[0]),opt=median(rounds[1]);
 console.log("Symbolic recurrence 4096 calls x 4096 iterations: raw",raw.toFixed(6),"ms optimized",opt.toFixed(6),"ms speedup",(raw/opt).toFixed(3),"checksum",checksum.toString());
 const samples=[[],[]];
 const affineWork=f=>{let v=0n;for(let i=0;i<4096;i++)v=u(v+f.affine(BigInt(i),3n,7n,4096));return v;};
 const affineExpected=affineWork(modes[0]);assert.equal(affineWork(modes[1]),affineExpected);
 for(let round=0;round<9;round++)for(const k of round%2?[1,0]:[0,1]){
   const start=performance.now();assert.equal(affineWork(modes[k]),affineExpected);
   if(round>=2)samples[k].push(performance.now()-start);
 }
 const rawAffine=median(samples[0]),optAffine=median(samples[1]);
 console.log("Affine recurrence: raw",rawAffine.toFixed(6),"ms optimized",optAffine.toFixed(6),"ms speedup",(rawAffine/optAffine).toFixed(3));
 console.log("PASS: exact polynomial cancellation, factoring, modular coefficients, additive recurrence, bounds and retained traps");
}finally{fs.rmSync(dir,{recursive:true,force:true});}
