import assert from "node:assert/strict";
import {execFileSync} from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const compiler = path.resolve(process.argv[2]);
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "skell-live-"));
const run = (...args) => execFileSync(compiler, args, {cwd:dir});
const read = name => fs.readFileSync(path.join(dir,name));
const wasm = name => new WebAssembly.Instance(new WebAssembly.Module(read(name))).exports;
const dead = `skell recipe unused with x as number yields number
skell return 1/(x-x)
skell end
`;
const source = `skelly rune 2
${dead}skell recipe twice with x as number yields number
skell return x*2
skell end
skell recipe reciprocal with x as number yields number
skell return 1/x
skell end
skell recipe scale with x as number yields number
skell return when 2*3 > 5 then twice(x) otherwise unused(x)
skell end
skell recipe eager with x as number yields number
skell let checked = reciprocal(x)
skell return x
skell end
skell recipe guard with x as number yields truth
skell return false and unused(x) > 0 or x > 0
skell end
reveal guard
reveal eager
reveal scale
reveal twice
awaken
`;
try {
  const lexer=path.resolve("examples/RuneLexer.skell");
  for(const mode of ["raw","opt"]){
    run("compile",lexer,mode+".lexer.wasm",...(mode==="raw"?["--no-opt"]:[]));
    const predicates=wasm(mode+".lexer.wasm");
    for(let i=0;i<256;i++){
      const c=String.fromCharCode(i);
      assert.equal(predicates.alpha(i),Number(/[a-zA-Z]/.test(c)));
      assert.equal(predicates.digit(i),Number(/[0-9]/.test(c)));
      assert.equal(predicates.continuation(i),Number(/[a-zA-Z0-9_]/.test(c)));
    }
  }
  fs.writeFileSync(path.join(dir,"math.skell"),source);
  for (const ext of ["wasm","ll"]) {
    run("compile","math.skell","opt."+ext);
    run("compile","math.skell","raw."+ext,"--no-opt");
  }
  assert.match(read("raw.ll").toString(),/@sk_unused\(/);
  assert.doesNotMatch(read("opt.ll").toString(),/@sk_unused\(/);
  assert.match(read("opt.ll").toString(),/@sk_reciprocal\(/);
  const raw = wasm("raw.wasm"), opt = wasm("opt.wasm");
  assert.deepEqual(Object.keys(opt),["guard","eager","scale","twice"]);
  for (const mod of [raw,opt]) {
    assert.throws(()=>mod.eager(0),WebAssembly.RuntimeError);
    assert.throws(()=>mod.scale(Infinity),WebAssembly.RuntimeError);
    assert.throws(()=>mod.scale(Number.MAX_VALUE),WebAssembly.RuntimeError);
    assert(Object.is(mod.scale(-0),-0));
    for(let i=-8192;i<=8192;i++) {
      const x=i/32;
      assert.equal(mod.scale(x),2*x);
      assert.equal(mod.guard(x),Number(x>0));
      if(i) assert.equal(mod.eager(x),x);
    }
  }
  // Removing the dead declaration and branches by hand must produce the
  // identical module, including type, call, and export indices.
  const small = source.replace(dead,"")
    .replace("when 2*3 > 5 then twice(x) otherwise unused(x)","twice(x)")
    .replace("false and unused(x) > 0 or ","");
  fs.writeFileSync(path.join(dir,"small.skell"),small);
  run("compile","small.skell","small.wasm");
  assert.deepEqual(read("opt.wasm"),read("small.wasm"));
  fs.writeFileSync(path.join(dir,"page.skell"),`skelly web 1
site Example
page home Home
state count 1
value count Count
calculate count scale Result
calculate count scale Again
end page
awaken
`);
  run("web","page.skell","site","--wasm","math.skell");
  const site=wasm("site/site.wasm");
  assert.deepEqual(Object.keys(site),["scale"]);
  assert.equal(site.scale(21),42);
  assert.throws(()=>site.scale(NaN),WebAssembly.RuntimeError);
  console.log("PASS: lazy branches, eager traps, dense WASM indices and site exports");
} finally {
  fs.rmSync(dir,{recursive:true,force:true});
}
