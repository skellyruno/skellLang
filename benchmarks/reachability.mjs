// Run with Node and two equally built skell executables, baseline first.
import assert from "node:assert/strict";
import {execFileSync} from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import {performance} from "node:perf_hooks";

const compilers=process.argv.slice(2).map(p=>path.resolve(p));
assert.equal(compilers.length,2);
const dir=fs.mkdtempSync(path.join(os.tmpdir(),"skell-bench-"));
const median=a=>[...a].sort((a,b)=>a-b)[Math.floor(a.length/2)];
console.log(os.cpus()[0].model,process.platform,process.arch,process.version);
try {
  for(const unused of [0,30]) {
    let src="skelly rune 2\n";
    for(let i=0;i<unused;i++)
      src+="skell recipe spare"+i+" with x as number yields number\nskell return x*x+"+i+"\nskell end\n";
    src+="skell recipe square with x as number yields number\nskell return x*x\nskell end\nreveal square\nawaken\n";
    fs.writeFileSync(path.join(dir,"input.skell"),src);
    const times=[[],[]],bytes=[],kernels=[];
    for(let round=0;round<12;round++) {
      for(const i of (round%2?[1,0]:[0,1])) {
        const file=unused+"-"+i+"-"+round+".wasm";
        const start=performance.now();
        execFileSync(compilers[i],["compile","input.skell",file],{cwd:dir});
        if(round)times[i].push(performance.now()-start);
        const binary=fs.readFileSync(path.join(dir,file));
        if(round)assert.deepEqual(binary,bytes[i]);
        else bytes[i]=binary;
      }
    }
    for(const b of bytes)kernels.push(new WebAssembly.Instance(new WebAssembly.Module(b)).exports.square);
    kernels.push(x=>{
      if(!Number.isFinite(x))throw new RangeError();
      const y=x*x;
      if(!Number.isFinite(y))throw new RangeError();
      return y;
    });
    const samples=[[],[],[]];
    for(let round=0;round<24;round++)for(let j=0;j<3;j++){
      const k=(round+j)%3,fn=kernels[k];
      const start=performance.now();
      let sum=0;
      for(let i=0;i<1048576;i++)sum+=fn((i&1023)-512);
      const ms=performance.now()-start;
      assert.equal(sum,91626143744);
      if(round>=3)samples[k].push(ms);
    }
    console.log({unused,bytes:bytes.map(b=>b.length),freshProcessMs:times.map(median),
      millionCallsMsBaselineCandidateJS:samples.map(median)});
  }
} finally {
  fs.rmSync(dir,{recursive:true,force:true});
}
