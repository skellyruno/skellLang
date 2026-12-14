import assert from "node:assert/strict";
import fs from "node:fs";
const [a,b]=await Promise.all(process.argv.slice(2).map(async p=>(await WebAssembly.instantiate(fs.readFileSync(p))).instance.exports));
assert.deepEqual(Object.keys(a),Object.keys(b));
for(let i=-8192;i<=8192;i++){
 const x=i/32,v=(i%77)/8,dt=1/60;
 assert(Object.is(a.integrate(x,v,dt),b.integrate(x,v,dt)));
 assert(Object.is(a.guarded(x,v),b.guarded(x,v)));
 if(v)assert(Object.is(a.quotient(x,v),b.quotient(x,v)));
}
assert(Object.is(a.integrate(-0,-0,1),b.integrate(-0,-0,1)));
for(const m of [a,b]){
 assert.throws(()=>m.guarded(1e308,2));
 assert.throws(()=>m.quotient(1,0));
 assert.throws(()=>m.integrate(NaN,0,1));
}
console.log("PASS: independent native compiler output parity and traps");
