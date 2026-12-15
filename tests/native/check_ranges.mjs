import assert from "node:assert/strict";
import {execFileSync,spawnSync} from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const root=fs.mkdtempSync(path.join(os.tmpdir(),"ranges-"));
const compiler=path.resolve(process.argv[2]);
const src=path.join(root,"case.skell");
let serial=0;
function compile(source,opt=true,kind="wasm",exe=compiler){
  fs.writeFileSync(src,source);
  const out=path.join(root,String(serial++)+"."+kind);
  execFileSync(exe,["compile",src,out,...opt?[]:["--no-opt"]]);
  if(kind==="ll")return fs.readFileSync(out,"utf8");
  return new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(out))).exports;
}
function inspect(source){
  fs.writeFileSync(src,source);
  return JSON.parse(execFileSync(compiler,["inspect",src])).recipes;
}
const read=name=>fs.readFileSync("examples/collections/"+name+".skell","utf8");
const flow=read("flow"),solvers=read("solvers");
const owner=`skelly rune 2
skell recipe reuse with n as number, k as number yields number
skell let first as numbers = allocate n
skell put first at 0 = 7
skell let moved as numbers = move first
skell let view as numbers = borrow moved
skell let other as numbers = allocate n
skell put other at 0 = 3
skell let old = lookup view at 0
skell endborrow view
skell let last as numbers = allocate n
skell let zero = lookup last at 0
skell put last at 1 = 11
skell resize last to k
skell resize last to 2
skell let suffix = lookup last at 1
skell let live = lookup other at 0
skell return old+zero+suffix+live
skell end
reveal reuse
awaken
`;
const counter=body=>`skelly rune 2
skell recipe count with n as number yields number
skell let data as numbers = allocate 4
skell var i = 0
skell repeat n limit 4
    ${body}
    skell put data at i = n
    skell set i = i+1
skell endrepeat
skell return lookup data at 3
skell end
reveal count
awaken
`;
function oracle(n,q){
  // Central differences on all five parameters, independent of backprop.
  let w=[.5,.5,.25,.25,0];
  const predict=(x,[a,b,c,d,bias])=>c*(1+a*x)**2+d*(b*x-1)**2+bias;
  for(let i=0;i<n;i++){
    const x=i%3-1,y=[.5,0,1][i%3];
    const loss=p=>.5*(predict(x,p)-y)**2;
    w=w.map((v,j)=>{
      const a=w.slice(),b=w.slice();a[j]+=1e-6;b[j]-=1e-6;
      return v-.08*(loss(a)-loss(b))/2e-6;
    });
  }
  return predict(q,w);
}
try{
  const borrowed=read("borrowed").replaceAll("\r","");
  const kernels=read("kernels").replaceAll("\r","");
  const info=inspect(kernels);
  assert.equal(info.find(x=>x.signature.startsWith("stride ")).proof.closed_form_loops,1);
  assert.equal(inspect(solvers)[0].proof.paired_native_sweeps,1);
  assert.equal(inspect(kernels.replace("position+13","position+0.25")).at(-1).proof.closed_form_loops,0);
  assert.equal(inspect(solvers)[0].proof.native_bounded_variant,true);
  const kernel=compile(solvers,true,"ll");
  assert.match(kernel,/@skell_bounded_screened/);
  assert.match(kernel,/llvm\.loop\.vectorize\.enable/);
  assert.doesNotMatch(compile(solvers,false,"ll"),/@skell_bounded_screened/);
  assert.doesNotMatch(compile(solvers.replace("(load+left+right)*0.25","load+left+right"),true,"ll"),/@skell_bounded_screened/);
  for(const bad of [
    kernels.replace("combine(result,data,data","combine(data,data,data"),
    kernels.replace("product(c,a,b,n)","product(a,a,b,n)"),
    kernels.replace("output as borrowmut tensor","output as borrowed tensor"),
    kernels.replace("skell return n","skell resize dst to 7\nskell return n"),
    kernels.replace("skell let count = combine","skell let alias as numbers = borrow result\nskell let count = combine"),
    kernels.replace("skell let count = combine(result,data,data","skell let alias as numbers = borrowmut result\nskell let count = combine(alias,alias,data"),
    borrowed.replace("skell let count = length values","skell put values at 0 = 5"),
    borrowed.replace("skell return acc","skell return values"),
    borrowed.replace("skell let first = total(data)","skell release data\nskell let first = total(data)"),
    borrowed.replace("skell let first = total(data)","skell let exclusive as numbers = borrowmut data\nskell let first = total(data)"),
    borrowed.replace("readcell(moved,r,c)","total(moved)"),
    borrowed.replace("readcell(moved,r,c)","readcell(grid,r,c)"),
    borrowed.replace("reveal ramp","reveal total\nreveal ramp")
  ]){
    fs.writeFileSync(src,bad);
    assert.equal(spawnSync(compiler,["check",src]).status,1);
  }
  const report=inspect(flow).find(r=>r.signature.startsWith("heat ")).proof;
  assert.equal(report.induction_variables,2);
  assert.equal(report.bounds_proven,15);
  assert.equal(report.bounds_retained,3);
  assert.equal(report.native_stack_buffers,1);
  assert.equal(inspect(owner)[0].proof.wasm_local_reuse_bytes,8388608);
  const ir=opt=>compile(flow,opt,"ll").split("define double @sk_heat")[1].split("\n}")[0];
  const fast=ir(true),raw=ir(false);
  assert.match(fast,/alloca \[64 x double\]/);
  assert.doesNotMatch(fast,/@skell_heap_allocate/);
  assert.match(raw,/@skell_heap_allocate/);
  assert.equal(raw.split("@llvm.trunc.f64").length-fast.split("@llvm.trunc.f64").length,16);
  for(const opt of [true,false]){
    const {stride,entry,shared}=compile(kernels,opt);
    for(const n of [0,1,51,4096])assert.equal(stride(n),17+n*13);
    for(const n of [4097,-1,.5,NaN])assert.throws(()=>stride(n),WebAssembly.RuntimeError);
    for(const n of [1,2,5,8])assert.equal(entry(n,-3,7),-21);
    assert.throws(()=>entry(9,2,3),WebAssembly.RuntimeError);
    assert.equal(shared(1024,-3),-9);
    const viaAlias=kernels.replace("skell let count = combine(result","skell let alias as numbers = borrowmut result\nskell let count = combine(alias")
      .replace("skell return lookup result","skell endborrow alias\nskell return lookup result");
    assert.equal(compile(viaAlias,opt).shared(8,5),15);
    const expr=compile("skelly rune 2\nskell recipe signed with x as number yields number\nskell return 1*x/1-0\nskell end\nreveal signed\nawaken\n",opt);
    assert(Object.is(expr.signed(-0),-0));
    const {ramp,matrix}=compile(borrowed,opt);
    for(const axes of [["n","3","n"],["2","n","4","n"]]){
      const indices=axes.map(a=>a==="n"?"n-1":String(Number(a)-1)).join(",");
      const volume=axes.map(a=>a==="n"?5:Number(a)).reduce((a,b)=>a*b);
      const source=`skelly rune 2
skell recipe shape with n as number yields number
skell let t as tensor = allocate ${axes.join(",")}
skell put t at ${indices} = 11
skell let size = length t
skell let value = cell t at ${indices}
skell return size+value
skell end
reveal shape
awaken
`;
      const shape=compile(source,opt).shape;
      assert.equal(shape(5),volume+11);
      assert.throws(()=>shape(0),WebAssembly.RuntimeError);
      assert.throws(()=>shape(1048576),WebAssembly.RuntimeError);
    }
    for(const n of [1,2,31,1024])assert.equal(ramp(n),n*(n+1)/2+198);
    for(const args of [[1,1,0,0],[4,13,3,12],[1024,1024,1023,1023]])assert.equal(matrix(...args),42);
    for(const args of [[0,3,0,0],[2,0,0,0],[.5,2,0,0],[2,3,0,3],[2,3,2,0],[1025,1024,0,0],[2,3,-1,0]]){
      assert.throws(()=>matrix(...args),WebAssembly.RuntimeError);
      assert.equal(matrix(2,3,1,2),42);
    }
    const {reuse}=compile(owner,opt);
    assert.equal(reuse(4,0),10);
    assert.equal(reuse(4,1),10);
    assert.equal(reuse(4,1048576),21);
    for(const bad of [-1,.5,1048577])assert.throws(()=>reuse(4,bad),WebAssembly.RuntimeError);
    assert.equal(reuse(4,2),21);
    const grow=compile(owner.replace("allocate n\nskell put last","allocate 2\nskell put last"),opt);
    assert.equal(grow.reuse(4,100000),21);
    assert.equal(compile(counter(""),opt).count(4),4);
    for(const body of ["skell set i = i+1","skell if n > 0\nskell set i = -1\nskell endif",
      "skell repeat 1 limit 1\nskell set i = 0.5\nskell endrepeat"]){
      const bad=compile(counter(body),opt);
      assert.throws(()=>bad.count(4),WebAssembly.RuntimeError);
      assert.equal(bad.count(0),0);
    }
    const {screened,network}=compile(solvers,opt);
    assert.throws(()=>screened(48,1,33),WebAssembly.RuntimeError);
    assert.throws(()=>network(768,1e308,1,2,3,1),WebAssembly.RuntimeError);
    for(const load of [-2,0,1,10]){
      const u=Array.from({length:33},(_,i)=>screened(48,load,i));
      assert.equal(u[0],0);assert.equal(u[32],0);
      for(let i=1;i<32;i++)assert(Math.abs(4*u[i]-u[i-1]-u[i+1]-load)<1e-12);
    }
    for(const n of [0,1,3,32,768])assert(Math.abs(network(n,.08,.5,0,1,.5)-oracle(n,.5))<1e-7);
    assert(Math.abs(network(768,.08,.5,0,1,.5)-.3125)<4e-5);
  }
  console.log("Range proofs, alias lifetimes, resizing, residuals and numerical gradients passed");
}finally{fs.rmSync(root,{recursive:true,force:true});}
