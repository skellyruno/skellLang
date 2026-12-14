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
    const {dx,dy,slope,rx,ry,reverse_slope,cell2,cell3}=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(dest))).exports;
    for(let i=-100;i<=100;i++){
      const x=i/8;assert.equal(slope(x),3*x*x+2);assert.equal(reverse_slope(x),slope(x));
      for(let j=-40;j<=40;j++){
        const y=j/8;assert.equal(dx(x,y),2*x*y-1);assert.equal(dy(x,y),x*x+6*y);
        assert.equal(rx(x,y),dx(x,y));assert.equal(ry(x,y),dy(x,y));
      }
    }
    assert.throws(()=>slope(Number.MAX_VALUE),WebAssembly.RuntimeError);
    for(let a=0;a<2;a++){
      for(let b=0;b<3;b++)assert.equal(cell2(a,b,7),7+a*3+b);
      for(let b=0;b<2;b++)for(let c=0;c<2;c++)assert.equal(cell3(a,b,c),a*4+b*2+c);
    }
    for(const [a,b] of [[0,3],[1,-1],[-1,3],[.5,0],[2,0],[NaN,1]])assert.throws(()=>cell2(a,b,0),WebAssembly.RuntimeError);
    assert.throws(()=>cell3(0,0,2),WebAssembly.RuntimeError);
  }
  console.log("PASS: generated polynomial partial derivatives in native WASM, both optimization modes");
}finally{fs.rmSync(root,{recursive:true,force:true});}
