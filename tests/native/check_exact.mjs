import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import {spawnSync} from "node:child_process";
import {pathToFileURL} from "node:url";
const compiler=path.resolve(process.argv[2]),tmp=fs.mkdtempSync(path.join(os.tmpdir(),"skell-exact-"));
const mask=(1n<<64n)-1n,u=x=>BigInt.asUintN(64,x);
let state=0x123456789abcdef0n;
const next=()=>{state=u(state*6364136223846793005n+1442695040888963407n);return state;};
function compile(src,name,flags=[],ok=true){
  const dest=path.join(tmp,name);
  const p=spawnSync(compiler,["compile",src,dest,...flags],{encoding:"utf8",timeout:15000});
  assert.equal(p.status,ok?0:1,p.stderr);if(!ok){assert(!fs.existsSync(dest));return;}
  return new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(dest))).exports;
}
try{
  for(const opt of [true,false]){
    const e=compile("examples/collections/words64.skell",opt?"o.wasm":"r.wasm",opt?[]:["--no-opt"]);
    for(let i=0;i<50000;i++){
      const a=next(),b=next()||1n,k=b&63n;
      assert.equal(u(e.combined(a,b)),u((a*b+a)^b));
      assert.equal(u(e.quotient(a,b)),a/b);
      assert.equal(u(e.residue(a,b)),a%b);
      assert.equal(u(e.rotateword(a,b)),u((a<<k)|(a>>(64n-k))));
      assert.equal(u(e.shiftword(a,b)),u((a<<k)|(b>>(a&63n))));
      assert.equal(e.compareword(a,b),Number(a>b));
      assert.equal(e.lowword(a),Number(a&0xffffffffn));
      assert.equal(e.highword(a),Number(a>>32n));
      assert.equal(u(e.packword(Number(a>>32n),Number(a&0xffffffffn))),a);
    }
    assert.equal(u(e.packword(4294967295,4294967295)),mask);
    for(const a of [0n,1n,mask,1n<<63n])for(const b of [0n,1n,3n,mask])for(const n of [0,1,64]){
      let v=a;for(let i=0;i<n;i++)v=u(v*b+a);
      assert.equal(u(e.recurrent(a,b,n)),v<a?u(-v):v);
    }
    for(const bad of [-1,.5,4294967296,NaN,Infinity])assert.throws(()=>e.packword(bad,1),WebAssembly.RuntimeError);
    assert.throws(()=>e.quotient(1n,0n),WebAssembly.RuntimeError);
    assert.throws(()=>e.residue(1n,0n),WebAssembly.RuntimeError);
  }
  compile("examples/collections/words128.skell","wide.wasm",[],false);
  compile("examples/collections/foreignword.skell","foreign.wasm",[],false);
  const bad=path.join(tmp,"bad.skell");
  fs.writeFileSync(bad,"skelly rune 2\nskell recipe bad with a as u64 yields u64\nskell return a+1\nskell end\nreveal bad\nawaken\n");
  compile(bad,"mixed.wasm",[],false);
  // The old WGSL emitter may not reinterpret new word ops as u32.
  fs.writeFileSync(bad,"skelly rune 2\nskell recipe wide with x as number yields number\nskell return hi32(pack64(x,0)*pack64(0,2))\nskell end\nreveal wide\nawaken\n");
  const batch=path.join(tmp,"wide.mjs");
  const built=spawnSync(compiler,["compile",bad,batch],{encoding:"utf8",timeout:15000});
  assert.equal(built.status,0,built.stderr);
  assert(!fs.readFileSync(batch,"utf8").includes("shaders.set('wide',"));
  const {mapNumbers}=await import(pathToFileURL(batch));
  const data=Float64Array.from({length:65536},(_,i)=>i);
  const result=await mapNumbers("wide",data);
  assert.equal(result.backend,"wasm");
  result.values.forEach((v,i)=>assert.equal(v,2*i));
  await assert.rejects(()=>mapNumbers("wide",data,"gpu"),RangeError);
  console.log("PASS: 100000 exact u64 cases, BigInt boundary, shifts, rotations, recurrence, invalid domains and target rejection");
}finally{fs.rmSync(tmp,{recursive:true,force:true});}
