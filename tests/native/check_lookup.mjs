import assert from "node:assert/strict";
import {spawnSync} from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
const compiler=path.resolve(process.argv[2]),src=path.resolve("examples/collections/lookup.skell");
const root=fs.mkdtempSync(path.join(os.tmpdir(),"skell-lookup-"));
const run=(expected,...args)=>{
  const p=spawnSync(compiler,args,{cwd:root,encoding:"utf8",timeout:10000});
  assert.equal(p.status,expected,p.stderr);
};
try{
  for(const opt of [true,false]){
    const out=path.join(root,opt?"opt.wasm":"raw.wasm");
    run(0,"compile",src,out,...(opt?[]:["--no-opt"]));
    const {sample,shifted,eager}=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(out))).exports;
    for(let j=-4096;j<=4096;j++){
      const x=j/16,expected=[x,x+2,x*x,-x];
      for(let i=0;i<4;i++)assert(Object.is(sample(i,x),expected[i]));
    }
    assert.equal(sample(-0,2),2);
    for(const i of [-1,0.5,4,Infinity,NaN,1e30])assert.throws(()=>sample(i,2),WebAssembly.RuntimeError);
    assert.equal(shifted(-1),10);assert.equal(shifted(1),30);
    assert.throws(()=>shifted(2),WebAssembly.RuntimeError);
    assert.throws(()=>eager(0),WebAssembly.RuntimeError);
  }
  const source=fs.readFileSync(src,"utf8");
  for(const substitution of ["lookup missing at index","lookup values at true","lookup values at lookup values at index"]){
    const bad=path.join(root,"bad.skell");
    fs.writeFileSync(bad,source.replace("lookup values at index",substitution));
    run(1,"check",bad);
  }
  console.log("PASS: 65544 checked dynamic collection lookups, invalid indices and eager traps");
}finally{fs.rmSync(root,{recursive:true,force:true});}
