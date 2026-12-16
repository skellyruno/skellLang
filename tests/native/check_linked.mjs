import assert from "node:assert/strict";
import {spawnSync} from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const dir=fs.mkdtempSync(path.join(os.tmpdir(),"skell-link-"));
const compiler=path.resolve(process.argv[2]);
function invoke(ok,...args){
  const r=spawnSync(compiler,args,{cwd:dir,encoding:"utf8",timeout:10000});
  assert.equal(r.status,ok?0:1,args.join(" ")+" "+r.stderr);
  if(!ok)assert.match(r.stderr,/SkellLang:/);
}
const write=(name,src)=>fs.writeFileSync(path.join(dir,name),src);
const load=name=>new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(path.join(dir,name)))).exports;
const main=fs.readFileSync("examples/collections/main.skell","utf8");
const dep=["--module",path.resolve("examples/collections/math.skell")];
try {
  write("main.skell",main);
  invoke(false,"check","main.skell");
  invoke(false,"check","main.skell",...dep,...dep);
  write("wrong.skellenc",main);
  invoke(false,"check","main.skell","--module","wrong.skellenc");
  for(const [from,to] of [["values[2]","values[3]"],["values[2]","values[x]"],
    ["values[2]","values[-1]"],["values[2]","values"],["combine(x, 3)","twice(x)"],
    ["x*x]","true]"],["x*x]","x*x,]"],["x*x]","values[0]]"],
    ["reveal mix","reveal combine"],["x*x]","x*x]\nskell let values = 1"]]){
    write("bad.skell",main.replace(from,to));
    invoke(false,"check","bad.skell",...dep);
  }
  write("trap.skell",main.replace("x*x]","x*x, 1/0]"));
  write("outer.skell","skelly rune 2\nskell recipe outer with x as number yields number\nskell return mix(x)\nskell end\nreveal outer\nawaken\n");
  invoke(false,"check","outer.skell","--module","main.skell",...dep);
  for(const mode of ["raw","opt"]){
    const flags=mode==="raw"?["--no-opt"]:[];
    invoke(true,"compile","outer.skell",mode+".wasm",...flags,...dep,"--module","main.skell");
    const mod=load(mode+".wasm");
    assert.deepEqual(Object.keys(mod),["outer"]);
    for(let i=-4096;i<=4096;i++){
      const x=i/16;
      assert.equal(mod.outer(x),(x+x+3)+x*x-x);
    }
    invoke(true,"compile","trap.skell",mode+"trap.wasm",...flags,...dep);
    assert.throws(()=>load(mode+"trap.wasm").mix(1),WebAssembly.RuntimeError);
    invoke(true,"compile",path.resolve("examples/RuneLexer.skell"),mode+"scan.wasm",...flags);
    const {scan}=load(mode+"scan.wasm");
    const tokenize=s=>{
      const tokens=[];
      for(let i=0;i<s.length;){
        const start=i;
        let state=0;
        for(;;){
          const next=scan(state,s.charCodeAt(i)||-1,s.charCodeAt(i+1)||-1);
          if(next===-1)return null;
          if(next===0)break;
          assert(i<s.length);
          state=next;i++;
        }
        assert(i>start);
        if(state!==6)tokens.push(s.slice(start,i));
      }
      return tokens;
    };
    assert.deepEqual(tokenize("a[0] <= .5 and b!=2.0"),["a[0]","<=",".5","and","b","!=","2.0"]);
    for(const bad of ["a[","v[x]","x=",".","1!","a[]"])assert.equal(tokenize(bad),null);
  }
  console.log("PASS: ordered dependencies, private recipes, collections, eager traps and scanner");
} finally {fs.rmSync(dir,{recursive:true,force:true});}
