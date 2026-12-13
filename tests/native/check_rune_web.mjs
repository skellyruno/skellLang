import assert from "node:assert/strict";
import fs from "node:fs";
import {pathToFileURL} from "node:url";
const [opt,raw,jsOpt,jsRaw]=process.argv.slice(2);
const load=async path=>{
    const data=fs.readFileSync(path);
    assert(WebAssembly.validate(data));
    const module=await WebAssembly.compile(data);
    assert.deepEqual(WebAssembly.Module.imports(module),[]);
    return (await WebAssembly.instantiate(module)).exports;
};
const a=await load(opt), b=await load(raw);
const c=await import(pathToFileURL(jsOpt).href), d=await import(pathToFileURL(jsRaw).href);
for(let i=-1024;i<=1024;i++){
    const x=i/64;
    for(const enabled of [false,true]){
        const expected=enabled?20*x/(1+Math.abs(20*x)):x;
        assert.equal(a.sauce(x,+enabled),expected);
        assert.equal(b.sauce(x,+enabled),expected);
        assert.equal(c.sauce(x,enabled),expected);
        assert.equal(d.sauce(x,enabled),expected);
    }
    assert.equal(a.befr(x),+(x!==0 && 1/x>0));
    assert.equal(a.befr(x),+c.befr(x));
    assert.equal(a.roots(Math.abs(x)),c.roots(Math.abs(x)));
}
for(const m of [a,b,c,d]){
    assert.throws(()=>m.roots(-1));
    assert.throws(()=>m.broken());
    assert.equal(m.guarded(0),42);
    assert.throws(()=>m.guarded(Infinity));
}
assert.throws(()=>a.sauce(0,2));
assert.throws(()=>c.sauce(0,2));
assert(Object.is(a.sauce(-0,0),-0));
assert(Object.is(c.sauce(-0,false),-0));
console.log("PASS: 4098 inputs across optimized/unoptimized JS and actual WASM, truth ABI, finite checks, lazy branches and traps");
console.log("WASM bytes",fs.statSync(raw).size,"->",fs.statSync(opt).size);
