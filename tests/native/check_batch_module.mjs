import assert from "node:assert/strict";
import {pathToFileURL} from "node:url";
const {mapNumbers}=await import(pathToFileURL(process.argv[2]));
for (const n of [0,1,63,64,65,65535,65536,131073,1048576]) {
  const input=Float64Array.from({length:n},(_,i)=>i%65536);
  const operation=mapNumbers("square",input);
  input.fill(-1);
  const result=await operation;
  for(let i=0;i<n;i++)assert.equal(result.values[i],(i%65536)**2);
}
const numbers=new Float64Array(65536);
numbers.set([-0,1.5,-2,65536]);
assert.equal((await mapNumbers("square",numbers)).backend,"wasm");
assert.deepEqual((await mapNumbers("square",numbers)).values.slice(0,4),new Float64Array([0,2.25,4,4294967296]));
await assert.rejects(mapNumbers("square",numbers,"gpu"),RangeError);
await assert.rejects(mapNumbers("inverse",new Float64Array([2]),"gpu"),RangeError);
await assert.rejects(mapNumbers("inverse",numbers),WebAssembly.RuntimeError);
await assert.rejects(mapNumbers("square",new Float64Array([Infinity])),WebAssembly.RuntimeError);
await assert.rejects(mapNumbers("square",new Float64Array(1048577)),TypeError);
await assert.rejects(mapNumbers("missing",numbers),TypeError);
await assert.rejects(mapNumbers("__memory",numbers),TypeError);
const shadow=new Float64Array([4]);
Object.defineProperty(shadow,"length",{value:128});
assert.deepEqual((await mapNumbers("square",shadow)).values,new Float64Array([16]));
const prior=await mapNumbers("square",new Float64Array([2,4]));
await assert.rejects(mapNumbers("inverse",new Float64Array([2,0,4])),WebAssembly.RuntimeError);
assert.deepEqual((await mapNumbers("inverse",new Float64Array([2,4]))).values,new Float64Array([0.5,0.25]));
assert.deepEqual(prior.values,new Float64Array([4,16]));
// Boundary pairs, late deoptimization, signed zeros and exact owned copies.
const mixed=new Float64Array([0,-0,1.25,-2.5,2**128,2**129,-3,0.125,5]);
assert.deepEqual((await mapNumbers("square",mixed,"cpu")).values,Float64Array.from(mixed,x=>x*x));
for(const i of [0,1,2,63,64,65,1023]){
  const invalid=new Float64Array(1025).fill(2);invalid[i]=NaN;
  await assert.rejects(mapNumbers("square",invalid,"cpu"),WebAssembly.RuntimeError);
  invalid[i]=Number.MAX_VALUE;
  await assert.rejects(mapNumbers("square",invalid,"cpu"),WebAssembly.RuntimeError);
}
assert.deepEqual((await mapNumbers("square",new Float64Array([3,5,7]),"cpu")).values,new Float64Array([9,25,49]));
// Force SIMD compile rejection using an isolated import and restore the host.
const original=WebAssembly.instantiate;
let rejected=0;
WebAssembly.instantiate=async function(bytes,...args){
  if(!rejected++){throw new WebAssembly.CompileError("test: SIMD unavailable");}
  return original.call(WebAssembly,bytes,...args);
};
try {
  const fallback=await import(pathToFileURL(process.argv[2]).href+"?portable");
  assert.deepEqual((await fallback.mapNumbers("square",mixed,"cpu")).values,Float64Array.from(mixed,x=>x*x));
  assert.equal(rejected,2);
} finally {WebAssembly.instantiate=original;}
console.log("PASS: owned batch snapshots, SIMD pairs/tails, portable fallback, bounds and traps");
