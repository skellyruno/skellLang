const N=4096, repeats=128;
const f=Math.fround;
const input=new Float32Array(N),out=new Float32Array(N),bits=new Uint32Array(out.buffer);
for(let i=0;i<N;i++)input[i]=((i*37)%4096-2048)/2048;
function clean(x){return Number.isFinite(x)?x:0;}
function kernel(p,d,b,m){
    for(let i=0;i<p.length;i++){
        const s=clean(p[i]),x=f(f(s*d)+b),wet=f(x-f(f(x*Math.abs(x))*.25));
        p[i]=clean(f(s+f(m*f(wet-s))));
    }
}
for(let i=0;i<32;i++){out.set(input);kernel(out,.875,.0625,.625);}
const times=[];let hash=0;
for(let trial=0;trial<3;trial++){
    let total=0;hash=2166136261;
    for(let j=0;j<repeats;j++){
        out.set(input);const t=process.hrtime.bigint();
        kernel(out,.875,.0625,.625);
        total+=Number(process.hrtime.bigint()-t);
        for(let k=0;k<N;k++)hash=Math.imul(hash^bits[k],16777619)>>>0;
    }
    times.push(total/(N*repeats));
}
times.sort((a,b)=>a-b);
console.log("JavaScript-f32",times[1].toFixed(6),hash.toString(16).padStart(8,"0"));
