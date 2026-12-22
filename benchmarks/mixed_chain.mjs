// node benchmarks/mixed_chain.mjs compiled.mjs [path/to/webgpu/index.js]
import assert from "node:assert/strict";
import {pathToFileURL} from "node:url";
import {performance} from "node:perf_hooks";
const {create,globals}=await import(process.argv[3]?pathToFileURL(process.argv[3]):"webgpu");
Object.assign(globalThis,globals);
const gpu=create([]);
const adapter=await gpu.requestAdapter();
assert(adapter&&!adapter.info.isFallbackAdapter,"physical adapter required");
const info=adapter.info;
Object.defineProperty(globalThis,"navigator",{configurable:true,value:{gpu}});
const {multiplyExactChain:chain}=await import(pathToFileURL(process.argv[2]));
let seed=3841;
function next(){seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed;}
const report={vendor:info.vendor,description:info.description,seed,cases:[]};
const median=values=>values.toSorted((a,b)=>a-b)[Math.floor(values.length/2)];
// Deliberately cross the host/device boundary in both directions.
for(const d of [[128,1024,256,128],[256,64,64,1024]]){
  const inputs=d.slice(1).map((v,i)=>Float64Array.from({length:v*d[i]},()=>next()>>>31));
  const rates=[0,2,0,10000000,1,0];
  const expected=await chain(inputs,d,"cpu");
  const rows=[];
  let steps;
  for(let i=0;i<14;i++){
    const order=["cpu","gpu","mixed"];
    for(let j=2;j>0;j--){
      const k=next()%(j+1);
      [order[j],order[k]]=[order[k],order[j]];
    }
    const ms={};
    for(const mode of order){
      const start=performance.now();
      const actual=await chain(inputs,d,mode,rates);
      ms[mode]=performance.now()-start;
      assert.deepEqual(actual.values,expected.values);
      if(mode==="mixed"){
        steps=actual.steps;
        assert.deepEqual(steps.map(s=>s.backend),d[1]===1024?["webgpu","cpu"]:["cpu","webgpu"]);
      }
    }
    if(i>=3)rows.push({order,ms});
  }
  const medianMs=Object.fromEntries(["cpu","gpu","mixed"].map(m=>[m,median(rows.map(r=>r.ms[m]))]));
  report.cases.push({d,steps,rates,medianMs,rows});
}
process.stdout.write(JSON.stringify(report,null,2)+"\n",()=>process.exit(0));
