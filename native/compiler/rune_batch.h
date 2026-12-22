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

// Private dense kernel: four independent f64x2 accumulators per row tile.
// Column lanes never cross. Products and sums round separately in the
// original k order. The caller checks shape and scans final results.
inline Bytes tensor_simd_module(){
    Bytes result{0,97,115,109,1,0,0,0};
    section(result,1,Bytes{1,0x60,4,0x7f,0x7f,0x7f,0x7f,0});
    section(result,3,Bytes{1,0});
    section(result,5,Bytes{1,1,1,0x80,1}); // 1..128 pages, at most 8 MiB
    Bytes exports{2};
    wasm_name(exports,"memory");append(exports,Bytes{2,0});
    wasm_name(exports,"run");append(exports,Bytes{0,0});
    section(result,7,exports);
    // Parameters are byte offsets/strides: end of A, A stride, B stride, C.
    // Locals: A row, column, A cursor, B cursor, A row end, broadcast, sums.
    Bytes b{2,5,0x7f,5,0x7b};
    const auto set=[&](unsigned i){byte(b,0x21);uleb(b,i);};
    const auto add=[&](unsigned i,unsigned j,unsigned dest){
        get(b,i);get(b,j);byte(b,0x6a);set(dest);
    };
    const auto bump=[&](unsigned i,unsigned step){
        get(b,i);byte(b,0x41);
        if(step==64)append(b,Bytes{0xc0,0});else byte(b,8); // signed LEB
        byte(b,0x6a);set(i);
    };
    const auto loop=[&](){append(b,Bytes{0x03,0x40});};
    const auto until=[&](unsigned i,unsigned limit){
        get(b,i);get(b,limit);append(b,Bytes{0x49,0x0d,0,0x0b});
    };
    loop();
    add(4,1,8);
    append(b,Bytes{0x41,0});set(5);
    loop();
    get(b,4);set(6);add(0,5,7);
    for(unsigned v=0;v<4;++v){f64(b,0.);owned_simd(b,20);set(10+v);}
    loop();
    get(b,6);owned_simd(b,10);append(b,Bytes{3,0});set(9); // load64_splat
    for(unsigned v=0;v<4;++v){
        get(b,10+v);get(b,9);get(b,7);
        owned_simd(b,0);byte(b,3);uleb(b,16*v);
        owned_simd(b,242);owned_simd(b,240);set(10+v);
    }
    bump(6,8);add(7,2,7);until(6,8);
    for(unsigned v=0;v<4;++v){
        get(b,3);get(b,10+v);owned_simd(b,11);byte(b,3);uleb(b,16*v);
    }
    bump(3,64);bump(5,64);until(5,2);
    get(b,8);set(4);until(4,0);
    byte(b,0x0b);
    Bytes code{1};uleb(code,b.size());append(code,b);section(result,10,code);
    return result;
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
    js+="const tensorBytes = "+array(tensor_simd_module())+";\n";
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
    js+=R"JS(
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
async function dispatch(plan, input, groups=Math.ceil(input.length/64), outputWords=0) {
  const {device,pipeline} = plan;
  // Map kernels overwrite their entire input. Tensor kernels write all
  // output cells after the input, including partial workgroup edges.
  const start=outputWords ? input.byteLength : 0;
  const readSize=outputWords ? outputWords*4 : input.byteLength;
  const size=start+readSize;
  let buffer,readback,complete=false;
  try {
    const cached=idleBuffers.findIndex(p=>p.size===size&&p.readSize===readSize&&p.pending===plan.pending);
    if(cached!==-1)({buffer,readback}=idleBuffers.splice(cached,1)[0]);
    else {
      // At most two idle/in-flight pairs for a healthy generation.
      // Evict an idle size mismatch before allocating new resources.
      if(idleBuffers.length)discard(idleBuffers.pop());
      buffer=device.createBuffer({size,usage:GPUBufferUsage.STORAGE|GPUBufferUsage.COPY_SRC|GPUBufferUsage.COPY_DST});
      readback=device.createBuffer({size:readSize,usage:GPUBufferUsage.COPY_DST|GPUBufferUsage.MAP_READ});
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
    encoder.copyBufferToBuffer(buffer,start,readback,0,readSize);
    device.queue.submit([encoder.finish()]);
    await readback.mapAsync(GPUMapMode.READ);
    const result=new Float64Array(new Uint32Array(readback.getMappedRange()));
    readback.unmap();
    complete=true;
    return result;
  } finally {
    if(complete&&plan.pending===devicePromise&&idleBuffers.length<2)
      idleBuffers.push({size,readSize,pending:plan.pending,buffer,readback});
    else {readback?.destroy();buffer?.destroy();}
  }
}

// A single packed buffer contains [m,k,n], A, B and a disjoint output.
// Every invocation reaches both barriers even in a partial edge tile.
)JS";
    const auto matrix_shader=[](int tile){
        const auto t=std::to_string(tile),edge=std::to_string(tile-1),cells=std::to_string(tile*tile);
        return R"WG(@group(0) @binding(0) var<storage,read_write> data: array<u32>;
var<workgroup> tileA: array<u32,)WG"+cells+R"WG(>;
var<workgroup> tileB: array<u32,)WG"+cells+R"WG(>;
var<workgroup> inner: u32;
@compute @workgroup_size()WG"+t+","+t+R"WG()
fn main(@builtin(workgroup_id) group: vec3<u32>, @builtin(local_invocation_id) lid: vec3<u32>){
  // Read/write storage is not uniform under WGSL analysis. Broadcast
  // the trip count before entering the loop containing barriers.
  if(lid.x==0u && lid.y==0u){inner=data[1];}
  let k=workgroupUniformLoad(&inner);
  let m=data[0]; let n=data[2];
  let stride=(n+)WG"+edge+R"WG(u)/)WG"+t+R"WG(u;
  let row=(group.x/stride)*)WG"+t+R"WG(u+lid.y;
  let col=(group.x%stride)*)WG"+t+R"WG(u+lid.x;
  let i=lid.y*)WG"+t+R"WG(u+lid.x;
  let b=3u+m*k;
  var total=0u;
  for(var t=0u;t<k;t+=)WG"+t+R"WG(u){
    tileA[i]=0u; tileB[i]=0u;
    if(row<m && t+lid.x<k){tileA[i]=data[3u+row*k+t+lid.x];}
    if(col<n && t+lid.y<k){tileB[i]=data[b+(t+lid.y)*n+col];}
    workgroupBarrier();
    for(var q=0u;q<)WG"+t+R"WG(u;q++){total+=tileA[lid.y*)WG"+t+R"WG(u+q]*tileB[q*)WG"+t+R"WG(u+lid.x];}
    workgroupBarrier();
  }
  if(row<m && col<n){data[b+k*n+row*n+col]=total;}
})WG";
    };
    js+="const matrixShader = `"+matrix_shader(8)+"`;\n";
    js+="const wideMatrixShader = `"+matrix_shader(16)+"`;\n";
    return js+R"JS(const matrixKey="$matrix";
shaders.set(matrixKey,matrixShader);
shaders.set(matrixKey+"16",wideMatrixShader);

// Row-major rank-two tensors. Checked CPU accumulation preserves source
// order. The GPU path requires a proof for every product and partial sum.
export async function multiplyTensors(left,right,m,k,n,mode="auto"){
  if(!(left instanceof Float64Array)||!(right instanceof Float64Array)||
     ![m,k,n].every(x=>Number.isSafeInteger(x)&&x>0&&x<=1048576)||
     !["cpu","gpu","auto"].includes(mode)||m*k!==typedLength.call(left)||k*n!==typedLength.call(right)||
     m*k+k*n+m*n>1048576||m*k*n>67108864)throw new RangeError("tensor shape or work budget");
  const a=new Float64Array(left),b=new Float64Array(right);
  return multiplyOwned(a,b,m,k,n,mode,scanTensor(a),scanTensor(b));
}
// Snapshot constant weights once. The returned function still owns its
// input and result on each call, including simultaneous GPU requests.
export function prepareTensorRight(right,k,n){
  if(!(right instanceof Float64Array)||![k,n].every(x=>Number.isSafeInteger(x)&&x>0&&x<=1048576)||
     k*n>1048576||typedLength.call(right)!==k*n)throw new RangeError("weight shape");
  const b=new Float64Array(right),sb=scanTensor(b);
  const sparse=n>=8&&sb.nnz*4<b.length?indexColumns(b,k,n,sb.nnz):null;
  return async function multiply(left,m,mode="auto"){
    if(!(left instanceof Float64Array)||!Number.isSafeInteger(m)||m<1||m>1048576||
       !["cpu","gpu","auto"].includes(mode)||typedLength.call(left)!==m*k||
       m*k+k*n+m*n>1048576||m*k*n>67108864)throw new RangeError("tensor shape or work budget");
    const a=new Float64Array(left);
    return multiplyOwned(a,b,m,k,n,mode,scanTensor(a),sb,sparse);
  };
}
function indexColumns(b,k,n,nnz){
  const offsets=new Uint32Array(k+1),cols=new Uint32Array(nnz);
  let cursor=0;
  for(let p=0;p<k;p++){
    for(let j=0;j<n;j++)if(b[p*n+j]!==0)cols[cursor++]=j;
    offsets[p+1]=cursor;
  }
  return {offsets,cols};
}
let denseKernel;
function denseProduct(a,b,m,k,n){
  if(denseKernel===undefined){
    try{denseKernel=new WebAssembly.Instance(new WebAssembly.Module(tensorBytes)).exports;}
    catch(e){if(!(e instanceof WebAssembly.CompileError))throw e;denseKernel=null;}
  }
  if(!denseKernel)return null;
  const {memory,run}=denseKernel,offset=a.length+b.length;
  const pages=Math.ceil((offset+m*n)/8192);
  if(memory.buffer.byteLength<pages*65536){
    try{memory.grow(pages-memory.buffer.byteLength/65536);}
    catch(e){if(e instanceof RangeError)return null;throw e;}
  }
  const data=new Float64Array(memory.buffer);
  data.set(a);data.set(b,a.length);
  run(a.byteLength,k*8,n*8,offset*8);
  return data.slice(offset,offset+m*n);
}
function scanTensor(x){
    let max=0,nnz=0;
    for(let i=0;i<x.length;i++){
      const v=x[i];
      if(!Number.isFinite(v))throw new RangeError("nonfinite tensor");
      if(v!==0)nnz++;
      if(!Number.isInteger(v)||v<0||v>65535||Object.is(v,-0))max=Infinity;
      else if(v>max)max=v;
    }
    return {max,nnz};
}
// Inputs are private snapshots. Preserve the original reduction order for
// every output. Both inputs are finite. Zero products are +0 or -0.
// Every sum starts at +0 and cannot become -0 under round-to-nearest:
// exact cancellation gives +0, and all binary64 addends are multiples
// of the least subnormal. Skipping zero products thus preserves bits.
// Nonfinite partial sums still reach the final overflow check.
async function multiplyOwned(a,b,m,k,n,mode,sa,sb,sparse=null){
  const begin=performance.now();
  const ma=sa.max,mb=sb.max;
  // More reuse for large outputs. Narrow reductions with few simultaneous
  // tiles retain the smaller workgroup. Both fit WebGPU default limits.
  const tile=m>=64&&n>=64 ? 16 : 8;
  const kernel=tile===16 ? matrixKey+"16" : matrixKey;
  const groups=Math.ceil(m/tile)*Math.ceil(n/tile);
  const exact=Number.isFinite(ma)&&Number.isFinite(mb)&&ma*mb*k<=4294967295;
  const compress=m>=8&&n>=8&&sb.nnz*4<b.length&&(sparse!==null||sa.nnz>k);
  const skip=sa.nnz*2<a.length;
  const cpu=()=>{
    if(!sa.nnz||!sb.nnz)return {backend:"cpu",values:new Float64Array(m*n),shape:[m,n]};
    const simd=!skip&&!compress&&n%8===0&&m*k*n>=262144?denseProduct(a,b,m,k,n):null;
    const values=simd||new Float64Array(m*n);
    if(!simd&&compress){
      // CSR columns reference the original snapshot. No copy of values.
      const {offsets,cols}=sparse||indexColumns(b,k,n,sb.nnz);
      for(let i=0;i<m;i++)for(let p=0;p<k;p++){
        const x=a[i*k+p];
        if(x===0)continue;
        for(let q=offsets[p];q<offsets[p+1];q++){
          const j=cols[q];
          values[i*n+j]+=x*b[p*n+j];
        }
      }
    }else if(!simd)for(let i=0;i<m;i++)for(let p=0;p<k;p++){
      const x=a[i*k+p];
      if(skip&&x===0)continue;
      const dst=i*n,src=p*n;
      for(let j=0;j<n;j++)values[dst+j]+=x*b[src+j];
    }
    // A nonfinite product or partial sum stays nonfinite through every
    // remaining addition. No result escapes before this final validation.
    if(!exact)for(const value of values)if(!Number.isFinite(value))throw new RangeError("tensor overflow");
    return {backend:"cpu",values,shape:[m,n]};
  };
  if(mode==="cpu"||(mode==="auto"&&exact&&(sa.nnz*16<a.length||sb.nnz*16<b.length)))return cpu();
  const auto=mode==="auto",key=kernel+":"+[m,k,n].map(x=>Math.floor(Math.log2(x))).join(":");
  const choice=choices.get(key);
  const sample=auto&&(!choice||(!choice.disabled&&++choice.calls>=32));
  if(!exact||groups>65535||activeGpu>=2){
    if(auto)return cpu();
    throw new RangeError("GPU tensor domain or capacity");
  }
  if(auto&&(m*k*n<65536||!globalThis.navigator?.gpu||begin<retryAfter||(!sample&&!choice?.gpu)))return cpu();
  const offset=3+a.length+b.length;
  const packed=new Uint32Array(offset);
  packed.set([m,k,n]);packed.set(a,3);packed.set(b,3+a.length);
  const generation=epoch;
  ++activeGpu;
  let values;
  try{
    const plan=await getPlan(kernel);
    values=await dispatch(plan,packed,groups,m*n);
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

// Exact integer matrix chains only. The bound for interval [i,j] is the
// product of its input maxima and inner dimensions, independent of split.
// Every partial sum is nonnegative and bounded by the same value. This
// permits reassociation without changing any accepted numerical result.
export async function multiplyExactChain(inputs,dimensions,mode="auto",costs=null){
  if(!Array.isArray(inputs)||inputs.length<2||inputs.length>12||
     !Array.isArray(dimensions)||dimensions.length!==inputs.length+1||
     !["cpu","gpu","auto","mixed"].includes(mode))throw new RangeError("chain signature");
  // Each step returns host-resident data. Costs include upload/readback,
  // so subtrees do not depend on the parent's backend. Integer ticks
  // avoid rounding-dependent ties in the bounded dynamic program.
  const mixed=mode==="mixed";
  const rates=mixed&&Array.isArray(costs)&&costs.length===6?
    [costs[0],costs[1],costs[2],costs[3],costs[4],costs[5]]:null;
  if(mixed&&(!rates||!rates.every(x=>Number.isSafeInteger(x)&&x>=0&&x<=10000000)))
    throw new RangeError("chain costs");
  const count=inputs.length,d=[],data=[],plans=[];
  for(let i=0;i<=count;i++){
    const v=dimensions[i];
    if(!Number.isSafeInteger(v)||v<1||v>1048576)throw new RangeError("chain shape");
    d.push(v);
  }
  let cells=0;
  for(let i=0;i<count;i++){
    const a=inputs[i],length=d[i]*d[i+1];
    cells+=length;
    if(cells>1048576||!(a instanceof Float64Array)||typedLength.call(a)!==length)
      throw new RangeError("chain storage");
    const copy=new Float64Array(a);
    const stats=scanTensor(copy),max=stats.max;
    if(!Number.isFinite(max))throw new RangeError("chain domain");
    data.push({values:copy,stats});
    plans[i]=[];
    plans[i][i]=[{ops:0,max,traffic:0,cost:0}];
  }
  let combinations=0;
  for(let width=2;width<=count;width++)for(let i=0;i+width<=count;i++){
    const j=i+width-1,m=d[i],n=d[j+1];
    for(let t=i;t<j;t++){
      const left=plans[i][t],right=plans[t+1][j],k=d[t+1];
      if(!left||!right)continue;
      for(const a of left)for(const b of right){
        if(++combinations>65536)throw new RangeError("chain planning budget");
        const max=a.max*b.max*k,ops=a.ops+b.ops+m*k*n;
        const moved=m*k+k*n+m*n;
        if(max>4294967295||ops>67108864||moved>1048576||
           (mode==="gpu"&&(a.max>65535||b.max>65535)))continue;
        const traffic=a.traffic+b.traffic+moved;
        let backend=mode,cost=ops;
        if(mixed){
          const cpu=rates[0]+rates[1]*m*k*n+rates[2]*moved;
          const gpu=rates[3]+rates[4]*m*k*n+rates[5]*moved;
          const tile=m>=64&&n>=64?16:8;
          const allowed=a.max<=65535&&b.max<=65535&&Math.ceil(m/tile)*Math.ceil(n/tile)<=65535;
          backend=allowed&&gpu<cpu?"gpu":"cpu";
          cost=a.cost+b.cost+(backend==="gpu"?gpu:cpu);
        }
        // A cheaper subtree can consume more of the global work budget.
        // Keep the nondominated frontier instead of discarding feasible plans.
        const group=plans[i][j]||(plans[i][j]=[]);
        const dominates=(p,q)=>p.ops<=q.ops&&(p.cost<q.cost||
            (p.cost===q.cost&&(p.ops<q.ops||p.traffic<=q.traffic)));
        const next={ops,max,traffic,split:t,cost,backend,a,b};
        if(group.some(p=>dominates(p,next)))continue;
        for(let l=group.length-1;l>=0;l--)if(dominates(next,group[l]))group.splice(l,1);
        if(group.length>=256)throw new RangeError("chain planning budget");
        group.push(next);
      }
    }
  }
  const root=plans[0][count-1]?.sort((a,b)=>a.cost-b.cost||a.ops-b.ops||a.traffic-b.traffic)[0];
  if(!root)throw new RangeError("no certified chain within budget");
  const steps=[];
  async function execute(i,j,plan){
    if(i===j)return data[i];
    const t=plan.split;
    const a=await execute(i,t,plan.a),b=await execute(t+1,j,plan.b);
    const r=await multiplyOwned(a.values,b.values,d[i],d[t+1],d[j+1],plan.backend,a.stats,b.stats);
    steps.push({i,j,split:t,backend:r.backend});
    return {values:r.values,stats:i===0&&j===count-1?null:scanTensor(r.values)};
  }
  const {values}=await execute(0,count-1,root);
  return {values,shape:[d[0],d[count]],steps,operations:root.ops,max:root.max,
          ...(mixed?{estimatedCost:root.cost}:{})};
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
