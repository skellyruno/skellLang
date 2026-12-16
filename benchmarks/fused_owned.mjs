import assert from "node:assert/strict";
import {pathToFileURL} from "node:url";
const url=pathToFileURL(process.argv[2]).href;
const fast=await import(url);
const original=WebAssembly.instantiate;
let attempts=0;
WebAssembly.instantiate=async function(bytes,...args){
  if(!attempts++)throw new WebAssembly.CompileError("portable qualification");
  return original.call(WebAssembly,bytes,...args);
};
let scalar;
try{scalar=await import(url+"?scalar");}finally{WebAssembly.instantiate=original;}
assert.equal(attempts,2);
function checked(x){
  function finite(v){if(!Number.isFinite(v))throw Error("nonfinite");return v;}
  const a=finite(finite(x)*.125),b=finite(a*a),c=finite(b+Math.abs(a)),d=finite(finite(c*.75)-a);
  return finite(d+finite(b*.25));
}
for(const n of [0,1,3,63,64,65,8192,1048576]){
  const input=Float64Array.from({length:n},(_,i)=>(i%131071-65535)/16);
  if(n)input[0]=-0;
  const reference=Float64Array.from(input,checked);
  const times=[[],[],[]];
  for(let r=0;r<(n===1048576?12:1);r++)for(let j=0;j<3;j++){
    const mode=(r+j)%3,start=performance.now();
    const result=mode===0?Float64Array.from(input,checked):(await (mode===1?scalar:fast).mapNumbers("transform",input,"cpu")).values;
    const elapsed=performance.now()-start;
    if(r>=3)times[mode].push(elapsed);
    assert.deepEqual(result,reference);
  }
  if(n===1048576)console.log("Fused multi-stage workload median ms JS/scalar/SIMD",times.map(t=>t.sort((a,b)=>a-b)[4]));
}
const invalid=new Float64Array([1,2,3,Number.MAX_VALUE]);
for(const module of [scalar,fast]){
  await assert.rejects(module.mapNumbers("eager",invalid,"cpu"),WebAssembly.RuntimeError);
  const outside=new Float64Array([1,-0,2**129,-3,2]);
  assert.deepEqual((await module.mapNumbers("transform",outside,"cpu")).values,Float64Array.from(outside,checked));
}
console.log("PASS: fused eager local SIMD, scalar parity, tails and unused overflow traps");
