#pragma once
#include "rune_wasm.h"

namespace skell {
// A bounded unsigned subset is exact in both WGSL u32 and Rune binary64.
// Require a proof for every intermediate. Never silently narrow general f64.
inline std::string batch_shader(const Function& f){
    if(!f.locals.empty()||has_exact_words(f))return {};
    const auto& e=f.returns;
    struct Term {std::string text;std::uint64_t bound;};
    std::vector<Term> terms;
    for(const auto& n:e.nodes){
        if(n.op==ExprOp::name)terms.push_back({"x",65535});
        else if(n.op==ExprOp::literal){
            const auto value=decimal(token(e,n));
            if(value>65535||value<0||std::floor(value)!=value)return {};
            const auto v=static_cast<std::uint64_t>(value);
            terms.push_back({std::to_string(v)+"u",v});
        }else if(n.op==ExprOp::word){
            const auto& a=terms.at(n.args[0]);
            const auto& b=terms.at(n.args[1]);
            const auto name=token(e,n);
            if(name=="rotl32")return {};
            const std::string op=name=="add32"?" + ":name=="sub32"?" - ":name=="mul32"?" * ":
                                 name=="xor32"?" ^ ":name=="and32"?" & ":" | ";
            terms.push_back({"("+a.text+op+b.text+")",4294967295ULL});
        }else if(n.op==ExprOp::add||n.op==ExprOp::mul){
            const auto& a=terms.at(n.args[0]);
            const auto& b=terms.at(n.args[1]);
            const bool add=n.op==ExprOp::add;
            const auto bound=add?a.bound+b.bound:a.bound*b.bound;
            if(bound>4294967295ULL)return {};
            terms.push_back({"("+a.text+(add?" + ":" * ")+b.text+")",bound});
        }else return {};
    }
    return R"WGSL(@group(0) @binding(0) var<storage,read_write> data: array<u32>;
@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) id: vec3<u32>){
  if(id.x < arrayLength(&data)){
    let x = data[id.x];
    data[id.x] = )WGSL"+terms.back().text+";\n  }\n}\n";
}

inline std::string emit_batch_module(const Module& m){
    std::string js="const shaders = new Map();\n";
    std::vector<std::size_t> roots;
    for(auto i:m.exports){
        const auto& f=m.functions[i];
        if(f.inputs.size()!=1||f.inputs[0].type!=Kind::number||f.result!=Kind::number)
            throw std::runtime_error("batch exports must be unary number recipes");
        roots.push_back(i);
        const auto shader=batch_shader(f);
        if(!shader.empty())js+="shaders.set('"+f.name+"', `"+shader+"`);\n";
    }
    const auto array=[&](const Bytes& bytes){
        std::string result="new Uint8Array([";
        for(auto b:bytes)result+=std::to_string(b)+",";
        return result+"])";
    };
    bool vector=false;
    for(auto i:roots)if(owned_pair_eligible(m.functions[i]))vector=true;
    js+="const bytes = "+array(emit_wasm_exports(m,roots,true,false,true))+";\n";
    if(vector){
        js+="const vectorBytes = "+array(emit_wasm_exports(m,roots,true,false,true,true))+";\n";
        js+=R"JS(let compiled;
try { compiled = await WebAssembly.instantiate(vectorBytes); }
catch (error) {
  if (!(error instanceof WebAssembly.CompileError)) throw error;
  compiled = await WebAssembly.instantiate(bytes);
}
const {instance} = compiled;
)JS";
    }else js+="const {instance} = await WebAssembly.instantiate(bytes);\n";
    return js+R"JS(
const plans = new Map(), choices = new Map();
const typedLength = Object.getOwnPropertyDescriptor(Object.getPrototypeOf(Float64Array.prototype),"length").get;
let devicePromise, epoch = 0, retryAfter = 0, activeGpu = 0;
const idleBuffers = [];
function discard(pair){pair.readback.destroy();pair.buffer.destroy();}
function invalidate(pending) {
  if (devicePromise !== pending) return;
  devicePromise = undefined;
  ++epoch;
  plans.clear();
  choices.clear();
  while(idleBuffers.length)discard(idleBuffers.pop());
  retryAfter = performance.now() + 1000;
}
function getDevice() {
  if (devicePromise) return devicePromise;
  const pending = (async () => {
    const adapter = await globalThis.navigator?.gpu?.requestAdapter();
    if (!adapter) throw new Error("WebGPU unavailable");
    return adapter.requestDevice();
  })();
  devicePromise = pending;
  pending.then(device => {
    device.lost.then(() => invalidate(pending), () => invalidate(pending));
  }, () => invalidate(pending));
  return pending;
}
async function createPlan(name) {
  const pending = getDevice();
  const device = await pending;
  if (pending !== devicePromise) throw new Error("WebGPU device lost");
  const module = device.createShaderModule({code:shaders.get(name)});
  const pipeline = await device.createComputePipelineAsync({layout:"auto",compute:{module,entryPoint:"main"}});
  if (pending !== devicePromise) throw new Error("WebGPU device lost");
  return {device,pipeline,pending};
}
function getPlan(name) {
  if (!plans.has(name)) {
    const plan = createPlan(name);
    plans.set(name,plan);
    plan.catch(() => { if (plans.get(name) === plan) plans.delete(name); });
  }
  return plans.get(name);
}
async function dispatch(plan, input, groups=Math.ceil(input.length/64), offset=0) {
  const {device,pipeline} = plan;
  const size=input.byteLength;
  let buffer,readback,complete=false;
  try {
    const cached=idleBuffers.findIndex(p=>p.size===size&&p.pending===plan.pending);
    if(cached!==-1)({buffer,readback}=idleBuffers.splice(cached,1)[0]);
    else {
      // At most two idle/in-flight pairs for a healthy generation.
      // Evict an idle size mismatch before allocating new resources.
      if(idleBuffers.length)discard(idleBuffers.pop());
      buffer=device.createBuffer({size,usage:GPUBufferUsage.STORAGE|GPUBufferUsage.COPY_SRC|GPUBufferUsage.COPY_DST});
      readback=device.createBuffer({size,usage:GPUBufferUsage.COPY_DST|GPUBufferUsage.MAP_READ});
    }
    device.queue.writeBuffer(buffer,0,input);
    const group=device.createBindGroup({layout:pipeline.getBindGroupLayout(0),
      entries:[{binding:0,resource:{buffer}}]});
    const encoder=device.createCommandEncoder();
    const pass=encoder.beginComputePass();
    pass.setPipeline(pipeline);
    pass.setBindGroup(0,group);
    pass.dispatchWorkgroups(groups);
    pass.end();
    encoder.copyBufferToBuffer(buffer,0,readback,0,size);
    device.queue.submit([encoder.finish()]);
    await readback.mapAsync(GPUMapMode.READ);
    const result=new Float64Array(new Uint32Array(readback.getMappedRange(),offset*4));
    readback.unmap();
    complete=true;
    return result;
  } finally {
    if(complete&&plan.pending===devicePromise&&idleBuffers.length<2)
      idleBuffers.push({size,pending:plan.pending,buffer,readback});
    else {readback?.destroy();buffer?.destroy();}
  }
}

// A single packed buffer contains [m,k,n], A, B and a disjoint output.
// Every invocation reaches both barriers even in a partial edge tile.
const matrixShader = `@group(0) @binding(0) var<storage,read_write> data: array<u32>;
var<workgroup> tileA: array<u32,64>;
var<workgroup> tileB: array<u32,64>;
@compute @workgroup_size(8,8)
fn main(@builtin(workgroup_id) group: vec3<u32>, @builtin(local_invocation_id) lid: vec3<u32>){
  let m=data[0]; let k=data[1]; let n=data[2];
  let stride=(n+7u)/8u;
  let row=(group.x/stride)*8u+lid.y;
  let col=(group.x%stride)*8u+lid.x;
  let i=lid.y*8u+lid.x;
  let b=3u+m*k;
  var total=0u;
  for(var t=0u;t<k;t+=8u){
    tileA[i]=0u; tileB[i]=0u;
    if(row<m && t+lid.x<k){tileA[i]=data[3u+row*k+t+lid.x];}
    if(col<n && t+lid.y<k){tileB[i]=data[b+(t+lid.y)*n+col];}
    workgroupBarrier();
    for(var q=0u;q<8u;q++){total+=tileA[lid.y*8u+q]*tileB[q*8u+lid.x];}
    workgroupBarrier();
  }
  if(row<m && col<n){data[b+k*n+row*n+col]=total;}
}`;
const matrixKey="$matrix";
shaders.set(matrixKey,matrixShader);

// Row-major rank-two tensors. Checked CPU accumulation preserves source
// order. The GPU path requires a proof for every product and partial sum.
export async function multiplyTensors(left,right,m,k,n,mode="auto"){
  if(!(left instanceof Float64Array)||!(right instanceof Float64Array)||
     ![m,k,n].every(x=>Number.isSafeInteger(x)&&x>0&&x<=1048576)||
     !["cpu","gpu","auto"].includes(mode)||m*k!==typedLength.call(left)||k*n!==typedLength.call(right)||
     m*k+k*n+m*n>1048576||m*k*n>67108864)throw new RangeError("tensor shape or work budget");
  const begin=performance.now();
  const a=new Float64Array(left),b=new Float64Array(right);
  function maximum(x){
    let max=0;
    for(const v of x){
      if(!Number.isFinite(v))throw new RangeError("nonfinite tensor");
      if(!Number.isInteger(v)||v<0||v>65535||Object.is(v,-0))max=Infinity;
      else if(v>max)max=v;
    }
    return max;
  }
  const ma=maximum(a),mb=maximum(b);
  const groups=Math.ceil(m/8)*Math.ceil(n/8);
  const exact=Number.isFinite(ma)&&Number.isFinite(mb)&&ma*mb*k<=4294967295;
  const cpu=()=>{
    const values=new Float64Array(m*n);
    for(let i=0;i<m;i++)for(let p=0;p<k;p++){
      const x=a[i*k+p];
      const dst=i*n,src=p*n;
      for(let j=0;j<n;j++)values[dst+j]+=x*b[src+j];
    }
    // A nonfinite product or partial sum stays nonfinite through every
    // remaining addition. No result escapes before this final validation.
    if(!exact)for(const value of values)if(!Number.isFinite(value))throw new RangeError("tensor overflow");
    return {backend:"cpu",values,shape:[m,n]};
  };
  if(mode==="cpu")return cpu();
  const auto=mode==="auto",key=matrixKey+":"+[m,k,n].map(x=>Math.floor(Math.log2(x))).join(":");
  const choice=choices.get(key);
  const sample=auto&&(!choice||(!choice.disabled&&++choice.calls>=32));
  if(!exact||groups>65535||activeGpu>=2){
    if(auto)return cpu();
    throw new RangeError("GPU tensor domain or capacity");
  }
  if(auto&&(m*k*n<65536||!globalThis.navigator?.gpu||begin<retryAfter||(!sample&&!choice?.gpu)))return cpu();
  const offset=3+a.length+b.length;
  const packed=new Uint32Array(offset+m*n);
  packed.set([m,k,n]);packed.set(a,3);packed.set(b,3+a.length);
  const generation=epoch;
  ++activeGpu;
  let values;
  try{
    const plan=await getPlan(matrixKey);
    values=await dispatch(plan,packed,groups,offset);
    if(plan.pending!==devicePromise)throw new Error("WebGPU device lost");
  }catch(error){
    if(!auto)throw error;
    if(epoch===generation)choices.set(key,{gpu:false,calls:0});
    return cpu();
  }finally{--activeGpu;}
  if(sample&&choices.get(key)===choice){
    const mid=performance.now(),reference=cpu(),end=performance.now();
    const matches=reference.values.every((x,i)=>x===values[i]);
    const gpu=matches&&(mid-begin)<(end-mid)*(choice?.gpu?1.1:0.9);
    choices.set(key,{gpu,calls:0,disabled:!matches});
    if(!gpu)return reference;
  }
  if(auto&&!choices.get(key)?.gpu)return cpu();
  return {backend:"webgpu",values,shape:[m,n]};
}

// Own the snapshot before awaiting device initialization. Caller mutations
// must not change a validated input while it is being dispatched.
export async function mapNumbers(name, values, mode="auto") {
  if (typeof name !== "string" || typeof instance.exports[name]!=="function" || !Object.hasOwn(instance.exports,name) ||
      !(values instanceof Float64Array) ||
      !["auto","cpu","gpu"].includes(mode)) throw new TypeError("invalid batch");
  const length=typedLength.call(values);
  if (length>1048576) throw new TypeError("invalid batch length");
  const key=name+":"+Math.floor(Math.log2(length||1));
  const automatic=mode==="auto";
  const choice=choices.get(key);
  // Periodically remeasure full transfer + compute versus WASM. A
  // disagreement disables this device/bucket until device replacement.
  const sample=automatic&&(!choice||(!choice.disabled&&++choice.calls>=32));
  const candidate=mode!=="cpu" && length>0 && shaders.has(name) &&
    (!automatic || (length>=65536 && activeGpu<2 && (sample||choice?.gpu) && globalThis.navigator?.gpu && performance.now()>=retryAfter));
  // The synchronous path snapshots directly into private WASM memory.
  const packingStart=candidate?performance.now():0;
  const input=candidate?new Float64Array(values):values;
  const cpu=()=>{
    const memory=instance.exports.__memory;
    const extra=length*8-memory.buffer.byteLength;
    if (extra>0) memory.grow(Math.ceil(extra/65536));
    const cells=new Float64Array(memory.buffer,0,length);
    cells.set(input);
    instance.exports[name](length);
    return cells.slice();
  };
  // Validate and pack together, avoiding a second full conversion pass.
  let packed;
  if(candidate){
    packed=new Uint32Array(length);
    for(let i=0;i<length;++i){
      const x=input[i];
      if(!Number.isInteger(x)||x<0||x>65535||Object.is(x,-0)){packed=undefined;break;}
      packed[i]=x;
    }
  }
  const eligible=packed!==undefined;
  const packingTime=candidate?performance.now()-packingStart:0;
  if (!eligible) {
    if (mode==="gpu") throw new RangeError("batch outside proven GPU domain");
    return {backend:"wasm",values:cpu()};
  }
  // Bound simultaneous transfers. Auto mode stays responsive under load;
  // forced mode reports saturation rather than silently choosing CPU.
  if(activeGpu>=2){
    if(!automatic)throw new Error("GPU batch capacity");
    return {backend:"wasm",values:cpu()};
  }
  let start,result;
  const generation=epoch;
  ++activeGpu;
  try {
    const plan=await getPlan(name);
    start=performance.now();
    result=await dispatch(plan,packed);
    if (plan.pending!==devicePromise) throw new Error("WebGPU device lost");
  } catch(error) {
    if (!automatic) throw error;
    if (generation===epoch) choices.set(key,{gpu:false,calls:0});
    return {backend:"wasm",values:cpu()};
  } finally { --activeGpu; }
  if (sample && choices.get(key)===choice) {
    const middle=performance.now();
    const reference=cpu();
    const end=performance.now();
    const matches=reference.every((x,i)=>Object.is(x,result[i]));
    // Require a ten percent win to switch, tolerate timing noise on GPU.
    const faster=matches && packingTime+middle-start < (end-middle)*(choice?.gpu?1.1:0.9);
    choices.set(key,{gpu:faster,calls:0,disabled:!matches});
    if (!faster) return {backend:"wasm",values:reference};
  }
  if(automatic&&!choices.get(key)?.gpu)return {backend:"wasm",values:cpu()};
  return {backend:"webgpu",values:result};
}
)JS";
}
}
