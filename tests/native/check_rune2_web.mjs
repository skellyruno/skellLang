import assert from "node:assert/strict";
import fs from "node:fs";
import {pathToFileURL} from "node:url";
const [wasm,js]=process.argv.slice(2);
const {instance}=await WebAssembly.instantiate(fs.readFileSync(wasm));
const a=instance.exports,b=await import(pathToFileURL(js).href);
for(let i=-4096;i<=4096;++i){
  const x=i/1024;
  for(const on of [false,true]){
    const v=2*x,expected=on?v/(1+Math.abs(v)):x;
    assert.equal(a.gate(x,+on),expected);
    assert.equal(b.gate(x,on),expected);
  }
  assert.equal(a.positive(x),+b.positive(x));
}
assert.throws(()=>a.broken());assert.throws(()=>b.broken());
assert.equal(a.guard(0),42);assert.equal(b.guard(0),42);
assert.throws(()=>a.roots(-1));assert.throws(()=>b.roots(-1));
console.log("PASS: Rune 2 syntax, 16386 WASM/JS combinations and traps");
