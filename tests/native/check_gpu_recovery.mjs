// Mock device lifecycle and buffer transfers, not GPU performance.
import assert from "node:assert/strict";
import {pathToFileURL} from "node:url";
const oldNavigator=Object.getOwnPropertyDescriptor(globalThis,"navigator");
let uploadBytes=0,readBytes=0;
let requests=0,allocations=0,destroyed=0,lose,failPipeline=false,failReadback=false,dispatches=0,corrupt=false;
globalThis.GPUBufferUsage={STORAGE:1,COPY_SRC:2,COPY_DST:4,MAP_READ:8};
globalThis.GPUMapMode={READ:1};
function device() {
  const lost=new Promise(resolve=>{lose=resolve;});
  let bound;
  return {lost,
    createShaderModule({code}){return {matrix:code.includes("tileA"),tile:code.includes("workgroup_size(16,16)")?16:8};},
    async createComputePipelineAsync({compute}){
      if(failPipeline){failPipeline=false;throw Error("pipeline failed");}
      return {tile:compute.module.tile,matrix:compute.module.matrix,getBindGroupLayout(){return {};}};
    },
    createBuffer({size}){++allocations;return {data:new Uint32Array(size/4),async mapAsync(){
      if(failReadback){failReadback=false;lose({reason:"unknown"});throw Error("lost");}
    },getMappedRange(){return this.data.buffer;},unmap(){},destroy(){++destroyed;}};},
    queue:{writeBuffer(buffer,offset,data){uploadBytes=data.byteLength;buffer.data.set(data,offset/4);},submit(){}},
    createBindGroup({entries}){return entries[0].resource.buffer;},
    createCommandEncoder(){return {
      beginComputePass(){let matrix,tile;return {setPipeline(p){matrix=p.matrix;tile=p.tile;},setBindGroup(_,buffer){bound=buffer;},
        dispatchWorkgroups(groups){++dispatches;
          if(matrix){
            const data=bound.data,[m,k,n]=data,base=3+m*k;
            assert.equal(groups,Math.ceil(m/tile)*Math.ceil(n/tile));
            data.fill(0,base+k*n);
            for(let i=0;i<m;++i)for(let j=0;j<n;++j)for(let p=0;p<k;++p)
              data[base+k*n+i*n+j]+=data[3+i*k+p]*data[base+p*n+j];
            if(corrupt)data[base+k*n]=0;
            return;
          }
          for(let i=0;i<bound.data.length;++i)bound.data[i]**=2;
          if(corrupt)bound.data[0]=0;},end(){}};},
      copyBufferToBuffer(src,so,dst,doff,size){readBytes=size;assert.equal(size,dst.data.byteLength);dst.data.set(src.data.subarray(so/4,(so+size)/4),doff/4);},
      finish(){return {};}
    };}
  };
}
Object.defineProperty(globalThis,"navigator",{configurable:true,value:{gpu:{async requestAdapter(){
  ++requests;return {async requestDevice(){return device();}};
}}}});
try {
  const {mapNumbers,multiplyTensors,multiplyExactChain}=await import(pathToFileURL(process.argv[2]).href+"?device-test");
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
    const matrix=new Float64Array(41*41).fill(2);
    times=[100000,100001,100011];
    const rejected=await multiplyTensors(matrix,matrix,41,41,41);
    assert.equal(rejected.backend,"cpu");
    assert.equal(rejected.values[0],164);
    corrupt=false;
    const left=new Float64Array(65*41).fill(3);
    times=[100000,100001,100011];
    const operation=multiplyTensors(left,matrix,65,41,41);
    left.fill(-1);
    const product=await operation;
    assert.equal(product.backend,"webgpu");
    assert(product.values.every(x=>x===246));
    // Same packed storage capacity, different input and output split.
    // A stale readback allocation would either truncate or leak extra words.
    for(const [m,k,n] of [[65,11,67],[11,65,67],[65,11,67],[65,11,67]]){
      const a=new Float64Array(m*k).fill(17),b=new Float64Array(k*n).fill(7);
      const result=await multiplyTensors(a,b,m,k,n,"gpu");
      assert.equal(uploadBytes,4*(3+m*k+k*n));
      assert.equal(readBytes,4*m*n);
      assert.equal(result.values.length,m*n);
      assert(result.values.every(x=>x===17*k*7));
    }
  }finally{Object.defineProperty(globalThis,"performance",descriptor);}
  // Independently enumerate every split and placement, including ties.
  for(const d of [[2,7,4,3],[5,6,1,4,8],[8,2,7,5,3,4,6]]){
    const matrices=d.slice(1).map((n,i)=>new Float64Array(n*d[i]).fill(1));
    for(const rates of [[0,3,0,50,1,0],[5,6,1,2,2,4],[0,0,0,0,0,0],[1,2,0,2,0,1]]){
      function enumerate(i,j){
        if(i===j)return [0];
        const costs=[];
        for(let t=i;t<j;t++){
          const m=d[i],k=d[t+1],n=d[j+1];
          for(const a of enumerate(i,t))for(const b of enumerate(t+1,j))for(const base of [0,3])
            costs.push(a+b+rates[base]+rates[base+1]*m*k*n+rates[base+2]*(m*k+k*n+m*n));
        }
        return costs;
      }
      const expected=Math.min(...enumerate(0,matrices.length-1));
      const actual=await multiplyExactChain(matrices,d,"mixed",rates);
      assert.equal(actual.estimatedCost,expected);
      assert(actual.values.every(x=>x===d.slice(1,-1).reduce((x,y)=>x*y,1)));
    }
    for(const invalid of [null,[],[0,1,1,1,1,-1],[1,0,0,1,0,NaN],[0,1,0,0,0,10000001]])
      await assert.rejects(multiplyExactChain(matrices,d,"mixed",invalid),RangeError);
  }
  console.log("PASS: mixed chain cost matched exhaustive CPU/GPU placement and tree search");
  console.log("PASS: simulated WebGPU loss, stale-plan invalidation and pipeline retry");
}finally{
  if(oldNavigator)Object.defineProperty(globalThis,"navigator",oldNavigator);else delete globalThis.navigator;
  delete globalThis.GPUBufferUsage;delete globalThis.GPUMapMode;
}
