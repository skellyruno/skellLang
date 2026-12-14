import assert from "node:assert/strict";
import {spawnSync} from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
const compiler=path.resolve(process.argv[2]),src=path.resolve("examples/collections/owned.skell");
const root=fs.mkdtempSync(path.join(os.tmpdir(),"skell-owned-"));
const run=(expected,...args)=>{
  const p=spawnSync(compiler,args,{cwd:root,encoding:"utf8",timeout:10000});
  assert.equal(p.status,expected,p.stderr);
};
try{
  for(const opt of [true,false]){
    const out=path.join(root,opt?"opt.wasm":"raw.wasm");
    run(0,"compile",src,out,...(opt?[]:["--no-opt"]));
    const m=new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(out))).exports;
    for(let count=0;count<=4;count++){
      assert.equal(m.prefixsize(count),count);
      for(let x=-100;x<=100;x++){
        const expected=[x,x+2,x*x,-x];
        for(let index=0;index<4;index++){
          if(index<count)assert(Object.is(m.prefixvalue(count,index,x),expected[index]));
          else assert.throws(()=>m.prefixvalue(count,index,x),WebAssembly.RuntimeError);
        }
      }
    }
    for(const bad of [-1,0.5,5,Infinity,NaN])assert.throws(()=>m.prefixsize(bad),WebAssembly.RuntimeError);
    for(const bad of [-1,0.5,4,Infinity,NaN])assert.throws(()=>m.prefixvalue(4,bad,1),WebAssembly.RuntimeError);
    assert.equal(m.textsize(),4);assert.equal(m.emptytext(),0);
    for(const count of [0,1,31,1024,1048576]){
      assert.equal(m.uniformlength(count),count);
      if(count)assert(Object.is(m.uniform(count,count-1,-0),-0));
      assert.throws(()=>m.uniform(count,count,1),WebAssembly.RuntimeError);
    }
    for(const bad of [-1,.5,1048577,NaN,Infinity])assert.throws(()=>m.uniformlength(bad),WebAssembly.RuntimeError);
    for(const bad of [-1,.5,1048576,NaN,Infinity])assert.throws(()=>m.uniform(1048576,bad,2),WebAssembly.RuntimeError);
    assert.throws(()=>m.emptylookup(0),WebAssembly.RuntimeError);
    assert.deepEqual([0,1,2,3].map(m.codepoint),[83,75,0x1fa7b,10]);
    assert.throws(()=>m.codepoint(4),WebAssembly.RuntimeError);
  }
  const source=fs.readFileSync(src,"utf8");
  for(const bad of [source.replace("lookup active at index","active[3]"),
    source.replace("take count from all","take true from all"),
    source.replace("\\u{1FA7B}","\\u{D800}"),
    source.replace("\\u{1FA7B}","\\u{110000}")]){
    const file=path.join(root,"bad.skell");fs.writeFileSync(file,bad);run(1,"check",file);
  }
  console.log("PASS: dynamic logical lengths, Unicode text scalars, inaccessible capacity and checked traps");
}finally{fs.rmSync(root,{recursive:true,force:true});}
