import assert from "node:assert/strict";
import {readFileSync} from "node:fs";
import {pathToFileURL} from "node:url";
const {multiplyTensors: multiply,multiplyExactChain: chain}=await import(pathToFileURL(process.argv[2]));
const cfg=JSON.parse(readFileSync(new URL("./chain_challenge.json",import.meta.url)));
let seed=cfg.seed;
function next(){seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed;}
const word=x=>new Float64Array([x]);
for(const v of [-0,-1,NaN,Infinity,65536,0.5])
  await assert.rejects(chain([word(v),word(1)],[1,1,1]),RangeError);
await assert.rejects(chain([word(65535),word(65535),word(2)],[1,1,1,1]),RangeError);
await assert.rejects(chain([word(1),word(1)],[1,2,1]),RangeError);
const snap=[word(5),word(6),word(7)],dims=[1,1,1,1];
const pending=chain(snap,dims);
snap[2][0]=3; dims[1]=0;
assert.equal((await pending).values[0],210);

const report=[];
for(const d of cfg.shapes){
  const N=d.length-1;
  const data=Array.from({length:N},(_,i)=>Float64Array.from({length:d[i]*d[i+1]},()=>next()>>>31));
  function all(i,j){
    if(i===j)return [{i,j,cost:0}];
    const choices=[];
    for(let k=i;k<j;k++)for(const l of all(i,k))for(const r of all(k+1,j))
      choices.push({i,j,l,r,cost:l.cost+r.cost+d[i]*d[k+1]*d[j+1]});
    return choices;
  }
  const orders=all(0,N-1);
  async function fixed(p){
    if(!p.l)return data[p.i];
    return (await multiply(await fixed(p.l),await fixed(p.r),d[p.i],d[p.r.i],d[p.j+1],"cpu")).values;
  }
  // Independent left-fold integer oracle with arbitrary precision.
  let ref=Array.from(data[0],BigInt);
  for(let i=1;i<N;i++){
    const b=Array.from(data[i],BigInt),k=d[i],n=d[i+1];
    ref=Array.from({length:d[0]*n},(_,j)=>{
      let sum=0n;
      for(let t=0;t<k;t++)sum+=ref[Math.floor(j/n)*k+t]*b[t*n+j%n];
      return sum;
    });
  }
  const expected=Float64Array.from(ref,Number);
  const proof=await chain(data,d,"cpu");
  assert.equal(proof.operations,Math.min(...orders.map(p=>p.cost)));
  assert.deepEqual(proof.values,expected);
  assert.deepEqual((await chain(data,d,"auto")).values,expected);
  const methods=[...orders.map(p=>()=>fixed(p)),async()=> (await chain(data,d,"cpu")).values];
  const raw=[];
  for(let round=-3;round<cfg.rounds;round++){
    const ids=methods.map((_,i)=>i);
    for(let i=ids.length-1;i>0;i--){const j=next()%(i+1);[ids[i],ids[j]]=[ids[j],ids[i]];}
    for(const id of ids){
      const start=process.hrtime.bigint(),v=await methods[id](),ns=Number(process.hrtime.bigint()-start);
      assert.deepEqual(v,expected);
      if(round>=0)raw.push({round,id,ns});
    }
  }
  const medians=methods.map((_,i)=>raw.filter(r=>r.id===i).map(r=>r.ns).sort((a,b)=>a-b)[5]);
  report.push({d,words:ref.length,steps:proof.steps,costs:orders.map(p=>p.cost),medians,raw});
}
console.log(JSON.stringify({node:process.version,seed:cfg.seed,report}));
