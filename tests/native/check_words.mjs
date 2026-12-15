import assert from "node:assert/strict";
import {spawnSync} from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import {pathToFileURL} from "node:url";

const dir=fs.mkdtempSync(path.join(os.tmpdir(),"words-"));
const compiler=process.argv[2];
try{
  for(const opt of [true,false]){
    const dest=path.join(dir,opt?"opt.wasm":"raw.wasm");
    const run=spawnSync(compiler,["compile","examples/collections/words.skell",dest,...opt?[]:["--no-opt"]]);
    assert.equal(run.status,0,String(run.stderr));
    const f=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(dest))).exports;
    let seed=1234;
    const rand=()=>seed=(Math.imul(seed,1664525)+1013904223)>>>0;
    for(let i=0;i<10000;i++){
      const x=rand(),y=rand();
      assert.equal(f.sumword(x,y),(x+y)>>>0);
      assert.equal(f.difference(x,y),(x-y)>>>0);
      assert.equal(f.productword(x,y),Math.imul(x,y)>>>0);
      assert.equal(f.rotate(x,y),((x<<y)|(x>>>(32-y)))>>>0);
      assert.equal(f.mixbits(x,y),(x^y)>>>0);
    }
    for(const x of [-1,.1,4294967296,Infinity,NaN])assert.throws(()=>f.rotate(1,x),WebAssembly.RuntimeError);
    for(const x of [-4,-1,0,2,17])assert(Math.abs(f.slope(x)-(x*x+4*x-1)/(x+2)**2)<1e-12);
    assert.throws(()=>f.slope(-2),WebAssembly.RuntimeError);
  }
  const dest=path.join(dir,"foreign.wasm");
  assert.equal(spawnSync(compiler,["compile","examples/collections/foreign.skell",dest]).status,1);
  assert(!fs.existsSync(dest));
  const batch=path.join(dir,"batch.mjs");
  assert.equal(spawnSync(compiler,["compile","examples/collections/wordbatch.skell",batch]).status,0);
  const {mapNumbers}=await import(pathToFileURL(batch));
  const data=Float64Array.from({length:65536},(_,i)=>i);
  const {values}=await mapNumbers("scramble",data);
  values.forEach((v,i)=>assert.equal(v,(Math.imul(i,65535)^(i+71))>>>0));
  console.log("PASS word arithmetic, domain traps, symbolic quotient and 65536 batch outputs");
}finally{fs.rmSync(dir,{recursive:true,force:true});}
