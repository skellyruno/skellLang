// Same public source and trip counts. Supply an optional prior compiler.
import {execFileSync} from "node:child_process";
import {mkdtempSync,readFileSync,writeFileSync,rmSync} from "node:fs";
import {tmpdir} from "node:os";
import {join} from "node:path";
import assert from "node:assert/strict";
const root=mkdtempSync(join(tmpdir(),"skell-recurrence-"));
try{
  const src=join(root,"loop.skell");
  const text=readFileSync(new URL("../examples/collections/kernels.skell",import.meta.url),"utf8");
  writeFileSync(src,"skelly rune 2\n"+text.slice(text.indexOf("skell recipe stride"),text.indexOf("reveal shared"))+"reveal stride\nawaken\n");
  const variants=[];
  for(const [i,exe] of process.argv.slice(2).entries()){
    const dest=join(root,i+".wasm");
    execFileSync(exe,["compile",src,dest]);
    const {stride}=new WebAssembly.Instance(new WebAssembly.Module(readFileSync(dest))).exports;
    for(let n=0;n<=4096;n++)assert.equal(stride(n),17+13*n);
    variants.push([exe,stride]);
  }
  variants.push(["JS closed formula",n=>17+13*n]);
  const samples=variants.map(()=>[]);
  for(let trial=0;trial<12;trial++)for(let offset=0;offset<variants.length;offset++){
    const index=(trial+offset)%variants.length,fn=variants[index][1];
    let sum=0;
    const start=performance.now();
    for(let n=1;n<=4096;n++)sum+=fn(n);
    const elapsed=performance.now()-start;
    assert.equal(sum,17*4096+13*4096*4097/2);
    if(trial>=3)samples[index].push(elapsed);
  }
  variants.forEach(([name],i)=>console.log(name,"4096 calls median ms",samples[i].sort((a,b)=>a-b)[4]));
}finally{rmSync(root,{recursive:true,force:true});}
