// Mock device lifecycle and buffer transfers, not GPU performance.
import assert from "node:assert/strict";
import {pathToFileURL} from "node:url";
const oldNavigator=Object.getOwnPropertyDescriptor(globalThis,"navigator");
let requests=0,allocations=0,destroyed=0,lose,failPipeline=false,failReadback=false,dispatches=0,corrupt=false;
globalThis.GPUBufferUsage={STORAGE:1,COPY_SRC:2,COPY_DST:4,MAP_READ:8};
globalThis.GPUMapMode={READ:1};
function device() {
  const lost=new Promise(resolve=>{lose=resolve;});
  let bound;
  return {lost,
    createShaderModule(){return {};},
    async createComputePipelineAsync(){
      if(failPipeline){failPipeline=false;throw Error("pipeline failed");}
      return {getBindGroupLayout(){return {};}};
    },
    createBuffer({size}){++allocations;return {data:new Uint32Array(size/4),async mapAsync(){
      if(failReadback){failReadback=false;lose({reason:"unknown"});throw Error("lost");}
    },getMappedRange(){return this.data.buffer;},unmap(){},destroy(){++destroyed;}};},
    queue:{writeBuffer(buffer,offset,data){buffer.data.set(data,offset/4);},submit(){}},
    createBindGroup({entries}){return entries[0].resource.buffer;},
    createCommandEncoder(){return {
      beginComputePass(){return {setPipeline(){},setBindGroup(_,buffer){bound=buffer;},
        dispatchWorkgroups(){++dispatches;for(let i=0;i<bound.data.length;++i)bound.data[i]**=2;
          if(corrupt)bound.data[0]=0;},end(){}};},
      copyBufferToBuffer(src,so,dst,doff,size){dst.data.set(src.data.subarray(so/4,(so+size)/4),doff/4);},
      finish(){return {};}
    };}
  };
}
Object.defineProperty(globalThis,"navigator",{configurable:true,value:{gpu:{async requestAdapter(){
  ++requests;return {async requestDevice(){return device();}};
}}}});
try {
  const {mapNumbers}=await import(pathToFileURL(process.argv[2]).href+"?device-test");
  const values=new Float64Array([2,3,65535]);
  const expected=new Float64Array([4,9,65535**2]);
  const first=await mapNumbers("square",values,"gpu");
  assert.equal(first.backend,"webgpu");assert.deepEqual(first.values,expected);assert.equal(requests,1);
  assert.deepEqual((await mapNumbers("square",values,"gpu")).values,expected);
  assert.equal(allocations,2);
  assert.equal(destroyed,0);
  lose({reason:"unknown"});await Promise.resolve();
  assert.equal(destroyed,2);
  const recovered=await mapNumbers("square",values,"gpu");
  assert.deepEqual(recovered.values,expected);assert.equal(requests,2);
  lose({reason:"unknown"});await Promise.resolve();
  failPipeline=true;
  await assert.rejects(mapNumbers("square",values,"gpu"),/pipeline failed/);
  assert.deepEqual((await mapNumbers("square",values,"gpu")).values,expected);
  assert.equal(requests,3);
  failReadback=true;
  await assert.rejects(mapNumbers("square",values,"gpu"),/lost/);
  assert.deepEqual((await mapNumbers("square",values,"gpu")).values,expected);
  assert.equal(requests,4);
  const large=new Float64Array(65536).fill(2);
  const descriptor=Object.getOwnPropertyDescriptor(globalThis,"performance");
  try{
    // Deterministic simulated clock. Candidate, packing start/end, dispatch
    // start/end and reference end are the six timing reads in a sample.
    let times;
    Object.defineProperty(globalThis,"performance",{configurable:true,value:{now:()=>times.shift()??100000}});
    const sample=async gpu=>{
      times=[100000,100000,100001,100001,100001+gpu,100011+gpu];
      const result=await mapNumbers("square",large);
      assert.equal(result.values[0],4);
      return result.backend;
    };
    assert.equal(await sample(20),"wasm");
    const start=dispatches;
    for(let i=0;i<31;++i)assert.equal(await sample(1),"wasm");
    assert.equal(dispatches,start);
    assert.equal(await sample(1),"webgpu");
    for(let i=0;i<31;++i)assert.equal(await sample(1),"webgpu");
    corrupt=true;
    assert.equal(await sample(1),"wasm");
    const disabled=dispatches;
    for(let i=0;i<34;++i)assert.equal(await sample(1),"wasm");
    assert.equal(dispatches,disabled);
  }finally{Object.defineProperty(globalThis,"performance",descriptor);}
  console.log("PASS: simulated WebGPU loss, stale-plan invalidation and pipeline retry");
}finally{
  if(oldNavigator)Object.defineProperty(globalThis,"navigator",oldNavigator);else delete globalThis.navigator;
  delete globalThis.GPUBufferUsage;delete globalThis.GPUMapMode;
}
