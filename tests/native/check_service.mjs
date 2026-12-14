import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import {execFileSync,spawn,spawnSync} from "node:child_process";
import {once} from "node:events";
import {createInterface} from "node:readline";
const compiler=path.resolve(process.argv[2]);
const dir=fs.mkdtempSync(path.join(os.tmpdir(),"skell-service-"));
const src=path.resolve("examples/package/main.skell");
const pkg=["--package",path.resolve("examples/package/package.skell")];
const run=(...args)=>execFileSync(compiler,args,{cwd:dir,timeout:10000,encoding:"utf8"});
const invalid=(...args)=>{
  const r=spawnSync(compiler,args,{cwd:dir,timeout:10000,encoding:"utf8"});
  assert.equal(r.status,1);
  assert.match(r.stderr,/SkellLang:/);
};
let child;
try {
  const info=JSON.parse(run("inspect",src,...pkg));
  assert.equal(info.recipes.length,5);
  assert.equal(info.recipes[0].signature,"pick_number truth number number -> number");
  assert.equal(info.recipes[1].signature,"pick_truth truth truth truth -> truth");
  assert.equal(info.recipes[0].exported,false);
  assert.equal(info.recipes[0].line,2);
  assert.deepEqual(info.recipes[2].calls,["pick_number"]);
  run("compile",src,"all.wasm",...pkg);
  const {instance}=await WebAssembly.instantiate(fs.readFileSync(path.join(dir,"all.wasm")));
  assert.equal(instance.exports.enabled(0),0);
  assert.equal(instance.exports.enabled(1),1);
  assert.equal(instance.exports.magnitude(-17),17);
  assert.equal(info.recipes[0].unit,1);
  assert.equal(info.recipes[2].unit,0);
  run("compile",src,"symbols.wasm","--debug",...pkg);
  const debug=new WebAssembly.Module(fs.readFileSync(path.join(dir,"symbols.wasm")));
  const [names]=WebAssembly.Module.customSections(debug,"name");
  assert.match(Buffer.from(names).toString(),/pick_number@unit1_line2/);
  assert.match(Buffer.from(names).toString(),/selected/);
  assert.throws(()=>new WebAssembly.Instance(debug).exports.reciprocal(0),WebAssembly.RuntimeError);
  const release=new WebAssembly.Module(fs.readFileSync(path.join(dir,"all.wasm")));
  assert.equal(WebAssembly.Module.customSections(release,"name").length,0);
  invalid("check",src);
  for(const field of ["negative: x < 0, negative: x","value: x","negative: x, value: x"]){
    fs.writeFileSync(path.join(dir,"record.skell"),fs.readFileSync(src,"utf8").replace("negative: x < 0, value: x",field));
    invalid("check","record.skell",...pkg);
  }
  fs.copyFileSync("examples/package/select.skell",path.join(dir,"select.skell"));
  for(const row of ["module ../select","module select.skellenc","module select\nrequire pick_number truth -> number","module select\nmodule select"]){
    fs.writeFileSync(path.join(dir,"bad.skell"),"skelly package 1\n"+row+"\nawaken\n");
    invalid("check",src,"--package","bad.skell");
  }
  fs.writeFileSync(path.join(dir,"bad.skell"),"skelly rune 2\nskell generic bad with x as T yields T\nskell return x+1\nskell end\nreveal bad_number\nawaken\n");
  invalid("check","bad.skell");
  run("web",path.resolve("examples/package/site.skell"),"site","--wasm",src,...pkg);
  child=spawn(process.execPath,["site/server.mjs"],{cwd:dir,stdio:["ignore","pipe","inherit"]});
  const lines=createInterface({input:child.stdout});
  const [url]=await once(lines,"line",{signal:AbortSignal.timeout(10000)});
  assert.match(url,/^http:\/\/127\.0\.0\.1:\d+$/);
  const request=(name,rows,headers={})=>fetch(url+"/api/"+name,{
    method:"POST",headers:{"content-type":"application/json",...headers},
    body:JSON.stringify(rows),signal:AbortSignal.timeout(5000)
  });
  assert.equal((await fetch(url)).status,200);
  for(const file of ["service.wasm","server.mjs","all.wasm"])assert.equal((await fetch(url+"/"+file)).status,404);
  const rows=Array.from({length:256},(_,i)=>({label:"Å🩻"+i,value:-i-1}));
  assert.deepEqual(await (await request("magnitude",rows)).json(),rows.map(r=>({...r,value:-r.value})));
  assert.equal((await request("enabled",[])).status,404);
  assert.equal((await request("magnitude",[],{origin:"https://example.org"})).status,403);
  assert.equal((await request("magnitude",[],{"content-type":"text/plain"})).status,415);
  for(const bad of [[...rows,rows[0]],{},[null],[{label:"bad",value:"1"}],[{label:"x",value:2,extra:1}]]){
    assert.equal((await request("magnitude",bad)).status,400);
  }
  assert.equal((await request("reciprocal",[rows[0],{label:"zero",value:0}])).status,422);
  assert.deepEqual(await (await request("magnitude",[])).json(),[]);
  console.log("PASS: generics, package contracts, inspect and bounded loopback record API");
} finally {
  if(child&&child.exitCode===null){const done=once(child,"exit");child.kill();await done;}
  fs.rmSync(dir,{recursive:true,force:true});
}
