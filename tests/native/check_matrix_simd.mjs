import assert from "node:assert/strict";
import {readFileSync} from "node:fs";
import {pathToFileURL} from "node:url";
const path=process.argv[2],url=pathToFileURL(path).href;
const source=readFileSync(path,"utf8");
const bytes=Uint8Array.from(source.match(/const tensorBytes = new Uint8Array\(\[([0-9,]+)\]\)/)[1].split(",").filter(Boolean),Number);
assert(WebAssembly.validate(bytes));
const {multiplyTensors: mul}=await import(url);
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
console.log("PASS dense SIMD, growth, sparse, irregular edges, overflow, fallback and owned results");
