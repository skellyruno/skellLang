#pragma once
#include "rune_wasm.h"

namespace skell {
// A bounded unsigned subset is exact in both WGSL u32 and Rune binary64.
// Require a proof for every intermediate. Never silently narrow general f64.
inline std::string batch_shader(const Function& f){
    if(!f.locals.empty())return {};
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
async function dispatch(plan, input) {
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
    pass.dispatchWorkgroups(Math.ceil(input.length/64));
    pass.end();
    encoder.copyBufferToBuffer(buffer,0,readback,0,size);
    device.queue.submit([encoder.finish()]);
    await readback.mapAsync(GPUMapMode.READ);
    const result=new Float64Array(new Uint32Array(readback.getMappedRange()));
    readback.unmap();
    complete=true;
    return result;
  } finally {
    if(complete&&plan.pending===devicePromise&&idleBuffers.length<2)
      idleBuffers.push({size,pending:plan.pending,buffer,readback});
    else {readback?.destroy();buffer?.destroy();}
  }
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
