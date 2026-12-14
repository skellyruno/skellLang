import assert from "node:assert/strict";
import {pathToFileURL} from "node:url";

const modules=await Promise.all(process.argv.slice(2).map(file=>import(pathToFileURL(file))));
const square=x=>{
  if(!Number.isFinite(x))throw Error();
  const y=x*x;
  if(!Number.isFinite(y))throw Error();
  return y;
};
for(const n of [1024,65536,1048576]){
  const a=Float64Array.from({length:n},(_,i)=>i%65536);
  const cases=[async()=>{
    const out=new Float64Array(a);
    for(let i=0;i<out.length;i++)out[i]=square(out[i]);
    return out;
  },...modules.map(m=>async()=>(await m.mapNumbers("square",a,"cpu")).values)];
  const times=cases.map(()=>[]);
  for(let i=0;i<24;i++)for(let j=0;j<cases.length;j++){
    const mode=(i+j)%cases.length;
    const start=performance.now();
    const values=await cases[mode]();
    const elapsed=performance.now()-start;
    if(i>=3)times[mode].push(elapsed);
    for(let k=0;k<n;k++)if(values[k]!==a[k]*a[k])assert.fail("wrong square");
  }
  console.log(n,"median ms, checked JS then supplied WASM modules",times.map(t=>t.sort((a,b)=>a-b)[10]));
}
