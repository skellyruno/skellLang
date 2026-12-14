import assert from "node:assert/strict";
import {spawnSync} from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
const compiler=path.resolve(process.argv[2]),source=path.resolve("examples/collections/science.skell");
const root=fs.mkdtempSync(path.join(os.tmpdir(),"skell-science-"));
try{
  for(const opt of [true,false]){
    const dest=path.join(root,opt?"opt.wasm":"raw.wasm");
    const p=spawnSync(compiler,["compile",source,dest,...(opt?[]:["--no-opt"])],{encoding:"utf8",timeout:10000});
    assert.equal(p.status,0,p.stderr);
    const {dx,dy,slope}=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(dest))).exports;
    for(let i=-100;i<=100;i++){
      const x=i/8;assert.equal(slope(x),3*x*x+2);
      for(let j=-40;j<=40;j++){
        const y=j/8;assert.equal(dx(x,y),2*x*y-1);assert.equal(dy(x,y),x*x+6*y);
      }
    }
    assert.throws(()=>slope(Number.MAX_VALUE),WebAssembly.RuntimeError);
  }
  console.log("PASS: generated polynomial partial derivatives in native WASM, both optimization modes");
}finally{fs.rmSync(root,{recursive:true,force:true});}
