import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {pathToFileURL} from 'node:url';
const cfg=JSON.parse(readFileSync(new URL('./transfer_challenge.json',import.meta.url)));
const modules=await Promise.all(process.argv.slice(2).map(p=>import(pathToFileURL(p))));
const [old,now]=modules;
let seed=cfg.seed;
function next(){seed=(Math.imul(1664525,seed)+1013904223)>>>0;return seed/4294967296;}
const fill=(n,d)=>Float64Array.from({length:n},()=>next()<d?1+Math.floor(next()*3):0);
const cases=[];
async function measure(shape,methods){
  const reference=await methods[0]();
  const raw=[];
  for(let r=-3;r<cfg.rounds;r++){
    const order=methods.map((_,i)=>i);
    for(let i=order.length-1;i>0;i--){const j=Math.floor(next()*(i+1));[order[i],order[j]]=[order[j],order[i]];}
    for(const id of order){
      const start=process.hrtime.bigint();
      const output=await methods[id]();
      const ns=Number(process.hrtime.bigint()-start);
      assert.deepEqual(output,reference);
      if(r>=0)raw.push({r,id,ns});
    }
  }
  const medians=methods.map((_,i)=>raw.filter(v=>v.id===i).map(v=>v.ns).sort((a,b)=>a-b)[5]);
  cases.push({shape,medians,raw});
}
for(const shape of cfg.matrix){
  const [m,k,n,da,db]=shape;
  const a=fill(m*k,da),b=fill(k*n,db);
  await measure(shape,modules.map(api=>async()=>(await api.multiplyTensors(a,b,m,k,n,'cpu')).values));
}
for(const d of cfg.chain){
  const [m,k,n,p]=d,arr=[fill(m*k,1),fill(k*n,1),fill(n*p,1)];
  function fixed(api,left){
    const mul=async (...args)=>(await api.multiplyTensors(...args,'cpu')).values;
    const [a,b,c]=arr;
    return left?async()=>mul(await mul(a,b,m,k,n),c,m,n,p):async()=>mul(a,await mul(b,c,k,n,p),m,k,p);
  }
  await measure(d,[fixed(old,true),fixed(old,false),fixed(now,true),fixed(now,false),
    async()=>(await now.multiplyExactChain(arr,d,'cpu')).values]);
}
console.log(JSON.stringify({node:process.version,seed:cfg.seed,cases}));
