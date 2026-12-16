import assert from "node:assert/strict";
import {spawnSync} from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const compiler=path.resolve(process.argv[2]);
const root=fs.mkdtempSync(path.join(os.tmpdir(),"skell-flow-"));
function compile(source,opt,good=true){
  const src=path.join(root,"case.skell"), dest=path.join(root,"case.wasm");
  fs.writeFileSync(src,source);
  fs.rmSync(dest,{force:true});
  const p=spawnSync(compiler,["compile",src,dest,...(opt?[]:["--no-opt"])],{encoding:"utf8",timeout:10000});
  assert.ifError(p.error);
  if(!good){
    assert(p.status>0 && !fs.existsSync(dest),source);
    return;
  }
  assert.equal(p.status,0,p.stderr);
  const module=new WebAssembly.Module(fs.readFileSync(dest));
  assert.deepEqual(WebAssembly.Module.imports(module),[]);
  assert(!WebAssembly.Module.exports(module).some(x=>x.kind==="memory"));
  return new WebAssembly.Instance(module).exports;
}
const heaps=`skelly rune 2
skell recipe child with n as number yields number
skell let data as numbers = allocate n
skell let old = lookup data at 0
skell put data at 0 = 2
skell return old+2
skell end
skell recipe parent with n as number yields number
skell let outer as numbers = allocate 4
skell let writable as numbers = borrowmut outer
skell put writable at 0 = 7
skell endborrow writable
skell let k = child(n)
skell let moved as numbers = move outer
skell let alias as numbers = borrow moved
skell let x = lookup alias at 0
skell endborrow alias
skell return k+x
skell end
reveal parent
awaken
`;
try{
  for(const opt of [true,false]){
    const {parent}=compile(heaps,opt);
    for(const n of [0,-1,1.5,1048577,Infinity]){
      assert.throws(()=>parent(n),WebAssembly.RuntimeError);
      assert.equal(parent(4),9);
      assert.equal(parent(1),9);
    }
    const {orbit,heat,fit,modmul}=compile(fs.readFileSync("examples/collections/flow.skell","utf8"),opt);
    for(const n of [0,1,10,4096]){
      assert(Math.abs(orbit(n,.001,1,0,0)-Math.cos(n*.001))<4e-7);
      assert(Math.abs(orbit(n,.001,1,0,1)+Math.sin(n*.001))<4e-7);
    }
    for(const n of [NaN,-1,.5,4097])assert.throws(()=>orbit(n,.1,1,0,0),WebAssembly.RuntimeError);
    for(const pulse of [1,16,30]){
      let grid=Array(32).fill(0);
      grid[pulse]=1;
      for(let n=0;n<=32;n++){
        if([0,1,8,32].includes(n))grid.forEach((x,i)=>assert(Math.abs(heat(n,.25,pulse,i)-x)<1e-15));
        grid=grid.map((x,i)=>i&&i<31?x/2+(grid[i-1]+grid[i+1])/4:0);
      }
    }
    assert.equal(heat(33,.6,16,32),-1);
    assert.equal(heat(1,.25,0,0),-1);
    for(const args of [[33,.25,16,1],[1,.25,16,32],[1,.25,1.5,1]]){
      assert.throws(()=>heat(...args),WebAssembly.RuntimeError);
      assert.equal(heat(0,.25,17,16),0);
    }
    assert.equal(fit(0,.1,-1,3,4),0);
    assert(Math.abs(fit(128,.1,-1,3,4)-9)<1e-5);
    let seed=7;
    const random=()=>seed=(Math.imul(seed,1664525)+1013904223)>>>0;
    for(let i=0;i<10000;i++){
      const m=random()||1,a=random()%m,b=random();
      assert.equal(modmul(a,b,m),Number(BigInt(a)*BigInt(b)%BigInt(m)));
    }
    assert.equal(modmul(4294967294,4294967295,4294967295),0);
    assert.equal(modmul(0,0,0),-1);
    for(const x of [-1,.1,4294967296])assert.throws(()=>modmul(1,x,3),WebAssembly.RuntimeError);
  }
  const wrap=body=>"skelly rune 2\nskell recipe test with n as number yields number\n"+body+"\nskell return n\nskell end\nreveal test\nawaken\n";
  compile(wrap("skell var x = n"),true);
  for(const body of [
    "skell set n = 2","skell let x = 1\nskell set x = 3","skell var x = true\nskell set x = n",
    "skell if n\nskell endif","skell if true\nskell else\nskell else\nskell endif",
    "skell if true\nskell let x = 1\nskell endif","skell if true","skell exit 1",
    "skell if true\nskell exit false\nskell endif","skell repeat n limit 4097\nskell endrepeat",
    "skell repeat n limit 1000\nskell repeat n limit 1000\nskell endrepeat\nskell endrepeat"
  ])compile(wrap(body),true,false);
  console.log("Flow, private heap, trap recovery and 20000 BigInt comparisons passed");
}finally{fs.rmSync(root,{recursive:true,force:true});}
