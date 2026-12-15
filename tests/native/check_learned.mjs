import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import {spawnSync} from "node:child_process";
const compiler=path.resolve(process.argv[2]),profile=path.resolve(process.argv[3]);
const tmp=fs.mkdtempSync(path.join(os.tmpdir(),"awaken-policy-"));
const source=path.resolve("examples/collections/symbolic.skell");
const run=(args,ok=true)=>{const p=spawnSync(compiler,args,{encoding:"utf8",timeout:30000});assert.equal(p.status,ok?0:1,p.stderr);return p.stdout;};
try{
 const normal=JSON.parse(run(["inspect",source])).recipes;
 const learned=JSON.parse(run(["inspect",source,"--awaken-profile",profile])).recipes;
 assert.equal(normal.length,learned.length);
 for(let i=0;i<normal.length;i++){
   assert(learned[i].proof.symbolic_nodes_removed>=normal[i].proof.symbolic_nodes_removed);
   assert(learned[i].proof.symbolic_verified_candidates>=normal[i].proof.symbolic_verified_candidates);
 }
 const modes=[false,true].map((opt,i)=>{
   const dest=path.join(tmp,"test"+i+".wasm");
   run(["compile",source,dest,...(opt?["--awaken-profile",profile]:["--no-opt"])]);
   return new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(dest))).exports;
 });
 let seed=1n;const u=x=>BigInt.asUintN(64,x);
 const next=()=>seed=u(seed*6364136223846793005n+1n);
 for(let i=0;i<10000;++i){
   const a=next(),b=next(),c=next(),d=next();
   assert.equal(modes[0].factorized(a,b,c,d),modes[1].factorized(a,b,c,d));
   assert.equal(modes[0].affine(a,b,c,i%65),modes[1].affine(a,b,c,i%65));
   assert.equal(modes[1].cancellation(a,b,c),0n);
 }
 const bad=path.join(tmp,"bad.profile");fs.writeFileSync(bad,"awaken-cost-v1\nNaN\n");
 const dest=path.join(tmp,"bad.wasm");run(["compile",source,dest,"--awaken-profile",bad],false);
 assert(!fs.existsSync(dest));
 console.log("PASS: learned profile compiler integration, 10000 exact differential cases and malformed profile rejection");
}finally{fs.rmSync(tmp,{recursive:true,force:true});}
