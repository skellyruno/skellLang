// node benchmarks/prepared_weights.mjs baseline.mjs current.mjs [--signed]
import assert from "node:assert/strict";
import {pathToFileURL} from "node:url";
const old=await import(pathToFileURL(process.argv[2]));
const current=await import(pathToFileURL(process.argv[3]));
let seed=3842;
function next(){seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed;}
const median=a=>a.toSorted((x,y)=>x-y)[Math.floor(a.length/2)];
const report=[];
const signed=process.argv.includes("--signed");
const shapes=signed?[[64,512,512,1],[128,256,256,5],[64,128,128,100],[16,256,256,0]]:
  [[8,512,512,1],[32,256,256,5],[8,128,128,100],[16,256,256,0]];
for(const [m,k,n,density] of shapes){
  const b=Float64Array.from({length:k*n},()=>next()%100<density?(signed?(next()%127-63)/59:1+next()%13):0);
  const samples=Array.from({length:14},()=>Float64Array.from({length:m*k},()=>signed?(next()%97-48)/47:next()%7));
  const start=performance.now();
  const run=current.prepareTensorRight(b,k,n);
  const setupMs=performance.now()-start;
  const methods={
    baseline:a=>old.multiplyTensors(a,b,m,k,n,"cpu"),
    current:a=>current.multiplyTensors(a,b,m,k,n,"cpu"),
    prepared:a=>run(a,m,"cpu")
  };
  const rows=[];
  for(const a of samples){
    const order=Object.keys(methods);
    for(let i=order.length-1;i>0;i--){
      const j=next()%(i+1);
      [order[i],order[j]]=[order[j],order[i]];
    }
    const ms={},out={};
    for(const key of order){
      const t=performance.now();
      out[key]=(await methods[key](a)).values;
      ms[key]=performance.now()-t;
    }
    assert.deepEqual(out.prepared,out.baseline);
    assert.deepEqual(out.current,out.baseline);
    rows.push({order,ms});
  }
  rows.splice(0,3);
  const medianMs=Object.fromEntries(Object.keys(methods).map(key=>[key,median(rows.map(r=>r.ms[key]))]));
  report.push({m,k,n,density,signed,setupMs,medianMs,rows});
}
console.log(JSON.stringify(report,null,2));
