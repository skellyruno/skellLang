import assert from "node:assert/strict";
import {readFileSync} from "node:fs";
const {instance}=await WebAssembly.instantiate(readFileSync(process.argv[2]));
const {poly,dx,dy}=instance.exports;
for(let i=-64;i<=64;++i)for(let j=-64;j<=64;++j){
  const x=i/8,y=j/8;
  assert.equal(poly(x,y),x*x+x*y+y*y);
  assert.equal(dx(x,y),2*x+y);
  assert.equal(dy(x,y),x+2*y);
}
assert.throws(()=>poly(Number.MAX_VALUE,2),WebAssembly.RuntimeError);
console.log("PASS: 49923 exact polynomial and derivative checks plus overflow rejection");
