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
    js+="const bytes = new Uint8Array([";
    for(auto b:emit_wasm_exports(m,roots,true,false,true))js+=std::to_string(b)+",";
    return js+R"JS(]);
const {instance} = await WebAssembly.instantiate(bytes);
const plans = new Map(), choices = new Map();
const typedLength = Object.getOwnPropertyDescriptor(Object.getPrototypeOf(Float64Array.prototype),"length").get;
let devicePromise;
async function createPlan(name) {
  devicePromise ??= (async () => {
    const adapter = await globalThis.navigator?.gpu?.requestAdapter();
    if (!adapter) throw new Error("WebGPU unavailable");
    return adapter.requestDevice();
  })();
  const device = await devicePromise;
  const module = device.createShaderModule({code:shaders.get(name)});
  const pipeline = await device.createComputePipelineAsync({layout:"auto",compute:{module,entryPoint:"main"}});
  return {device,pipeline};
}
async function dispatch(plan, input) {
  const {device,pipeline} = plan;
  const size=input.length*4;
  let buffer,readback;
  try {
    buffer=device.createBuffer({size,usage:GPUBufferUsage.STORAGE|GPUBufferUsage.COPY_SRC|GPUBufferUsage.COPY_DST});
    readback=device.createBuffer({size,usage:GPUBufferUsage.COPY_DST|GPUBufferUsage.MAP_READ});
    device.queue.writeBuffer(buffer,0,new Uint32Array(input));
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
    return new Float64Array(new Uint32Array(readback.getMappedRange()));
  } finally {
    readback?.destroy();
    buffer?.destroy();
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
  const candidate=mode!=="cpu" && length>0 && shaders.has(name) &&
    (!automatic || (length>=65536 && choices.get(key)!=="cpu" && globalThis.navigator?.gpu));
  // The synchronous path snapshots directly into private WASM memory.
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
  const eligible=candidate &&
    input.every(x=>Number.isInteger(x)&&x>=0&&x<=65535&&!Object.is(x,-0));
  if (!eligible) {
    if (mode==="gpu") throw new RangeError("batch outside proven GPU domain");
    return {backend:"wasm",values:cpu()};
  }
  let start,result;
  try {
    if (!plans.has(name)) plans.set(name,createPlan(name));
    const plan=await plans.get(name);
    start=performance.now();
    result=await dispatch(plan,input);
  } catch(error) {
    if (!automatic) throw error;
    choices.set(key,"cpu");
    return {backend:"wasm",values:cpu()};
  }
  if (automatic && !choices.has(key)) {
    const middle=performance.now();
    const reference=cpu();
    const end=performance.now();
    const matches=reference.every((x,i)=>Object.is(x,result[i]));
    const faster=matches && middle-start < end-middle;
    choices.set(key,faster?"gpu":"cpu");
    if (!faster) return {backend:"wasm",values:reference};
  }
  return {backend:"webgpu",values:result};
}
)JS";
}
}
