// Independent closed forms. Do not load the search grammar or its truth tables.
import assert from "node:assert/strict";
import {readFileSync} from "node:fs";
const {instance}=await WebAssembly.instantiate(readFileSync(process.argv[2]));
const laws=[
  (x,y)=>x*(y+1),
  (x,y)=>(2+x)*(1+y),
  (x,y)=>Math.max(x,y===4?0:y+1),
  (x,y)=>x*(x>y?x:y),
  (x,y)=>x**2+y**2,
  (x,y)=>x**2-y**2,
  (x,y)=>(x*x+4*x+4)*(y*y+2*y+1)+y*y
];
const names=["law0","law1","law2","law3","law4","law5","transfer"];
assert.deepEqual(Object.keys(instance.exports).sort(),names);
for(const [i,name] of names.entries()){
  const f=instance.exports[name];
  for(let x=0;x<5;x++)for(let y=0;y<5;y++)
    assert.equal(f(x,y),(laws[i](x,y)%5+5)%5,name+" at "+x+","+y);
  assert.equal(f(0,5),-1);
  assert.equal(f(5,0),-1);
  for(const v of [-1,.5,Infinity,NaN,2**32]){
    assert.throws(()=>f(v,1),WebAssembly.RuntimeError);
    assert.throws(()=>f(2,v),WebAssembly.RuntimeError);
  }
}
console.log("PASS: 175 compiled finite-domain comparisons and 84 invalid-input checks");
