import assert from "node:assert/strict";
import {spawnSync} from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
const compiler=path.resolve(process.argv[2]),source=path.resolve("examples/collections/challenges.skell");
const root=fs.mkdtempSync(path.join(os.tmpdir(),"skell-challenges-"));
try{
  for(const opt of [true,false]){
    const dest=path.join(root,opt?"opt.wasm":"raw.wasm");
    const p=spawnSync(compiler,["compile",source,dest,...(opt?[]:["--no-opt"])],{encoding:"utf8",timeout:10000});
    assert.equal(p.status,0,p.stderr);
    const {integrate,series,rosen,rosen_x,rosen_y,train,capturefour}=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(dest))).exports;
    for(const n of [0,1,2,17,1024])assert.equal(series(n,3),3+n*(n-1)/2);
    assert(Math.abs(integrate(1024)-Math.PI)<1e-6);
    for(const n of [0,1,7,1024])assert.equal(capturefour(n),10*n+n*(n-1)/2);
    for(const n of [0,1,17,128]){
      let weight=-3;
      for(let i=0;i<n;i++)weight-=.03125*2*(weight*2-6)*2;
      assert(Math.abs(train(n,-3,2,6,.03125)-weight)<1e-12);
    }
    assert(Math.abs(train(128,-3,2,6,.03125)-3)<1e-12);
    assert.throws(()=>train(0,0,2,6,NaN),WebAssembly.RuntimeError);
    for(const bad of [-1,.5,1025,NaN,Infinity])assert.throws(()=>series(bad,0),WebAssembly.RuntimeError);
    for(const x of [-2,-.5,0,1,2])for(const y of [-1,0,.5,2]){
      assert.equal(rosen(x,y),(1-x)*(1-x)+100*(y-x*x)*(y-x*x));
      assert(Math.abs(rosen_x(x,y)-(-2*(1-x)-400*x*(y-x*x)))<1e-10);
      assert(Math.abs(rosen_y(x,y)-200*(y-x*x))<1e-10);
    }
  }
  console.log("PASS: WASM bounded folds, integral and Rosenbrock reverse gradients");
}finally{fs.rmSync(root,{recursive:true,force:true});}
