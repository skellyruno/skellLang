import assert from "node:assert/strict";
import {readFileSync} from "node:fs";
import {pathToFileURL} from "node:url";
const path=process.argv[2],url=pathToFileURL(path).href;
const source=readFileSync(path,"utf8");
const bytes=Uint8Array.from(source.match(/const tensorBytes = new Uint8Array\(\[([0-9,]+)\]\)/)[1].split(",").filter(Boolean),Number);
assert(WebAssembly.validate(bytes));
const {multiplyTensors: mul,prepareTensorRight}=await import(url);
for(const [m,k,n] of [[8,9,8],[32,128,64],[17,63,11]]){
  const edge=[-0,0,-Number.MIN_VALUE,Number.MIN_VALUE,-.5,.25,-3,1.25];
  for(const stride of [1,7,13]){
    const a=Float64Array.from({length:m*k},(_,i)=>i%stride?-0:edge[i%8]);
    const b=Float64Array.from({length:k*n},(_,i)=>i%11?-0:edge[i%8]);
    const ref=new Float64Array(m*n);
    for(let i=0;i<m;i++)for(let j=0;j<n;j++)for(let p=0;p<k;p++)
      ref[i*n+j]+=a[i*k+p]*b[p*n+j];
    assert.deepEqual((await mul(a,b,m,k,n,"cpu")).values,ref);
    assert.deepEqual((await prepareTensorRight(b,k,n)(a,m,"cpu")).values,ref);
  }
  const a=new Float64Array(m*k).fill(Number.MAX_VALUE),b=new Float64Array(k*n).fill(-0);
  assert.deepEqual((await mul(a,b,m,k,n,"cpu")).values,new Float64Array(m*n));
  b[0]=-2;
  await assert.rejects(mul(a,b,m,k,n,"cpu"),RangeError);
  await assert.rejects(prepareTensorRight(b,k,n)(a,m,"cpu"),RangeError);
  a[0]=Infinity;
  b.fill(0);
  await assert.rejects(mul(a,b,m,k,n,"cpu"),RangeError);
}
for(const [m,k,n,density] of [[64,64,64,1],[127,129,72,1],[16,1024,16,1],
                             [63,71,67,1],[49,83,88,0.02],[192,8,192,0.1]]){
  for(const sign of [true,false]){
    const a=Float64Array.from({length:m*k},(_,i)=>sign?(i%19-10)/7:i%7);
    const b=Float64Array.from({length:k*n},(_,i)=>sign?(i%23-9)/9:i%100<100*density?i%11:0);
    const expected=new Float64Array(m*n);
    for(let i=0;i<m;i++)for(let j=0;j<n;j++)
      for(let t=0;t<k;t++)expected[i*n+j]+=a[i*k+t]*b[t*n+j];
    const got=await mul(a,b,m,k,n,"cpu");
    assert.deepEqual(got.values,expected);
    const weights=b.slice(),run=prepareTensorRight(weights,k,n);
    weights.fill(NaN);
    const input=a.slice(),first=run(input,m,"cpu");
    input.fill(NaN);
    const [one,two]=await Promise.all([first,run(a,m,"cpu")]);
    assert.deepEqual(one.values,expected);
    one.values.fill(NaN);
    assert.deepEqual(two.values,expected);
    await assert.rejects(run(input,m,"cpu"),RangeError);
    await assert.rejects(run(a,m+1,"cpu"),RangeError);
    await assert.rejects(run(a,m,"bad"),RangeError);
    assert.throws(()=>prepareTensorRight(weights,k,n),RangeError);
    assert.throws(()=>prepareTensorRight(b,k+1,n),RangeError);
    got.values.fill(NaN);
    assert.deepEqual((await mul(a,b,m,k,n,"auto")).values,expected);
  }
}
const huge=new Float64Array(4096).fill(1e300);
await assert.rejects(mul(huge,huge,64,64,64,"cpu"),RangeError);
const one=new Float64Array(4096).fill(1);
const fallback=await import(url+"?no-simd");
const original=WebAssembly.Module;
try{
  WebAssembly.Module=class { constructor(){throw new WebAssembly.CompileError("no SIMD");} };
  assert.deepEqual((await fallback.multiplyTensors(one,one,64,64,64,"cpu")).values,
                   new Float64Array(4096).fill(64));
}finally{ WebAssembly.Module=original; }
console.log("PASS dense SIMD, growth, signed sparse and prepared weights, irregular edges, overflow, fallback and owned results");
