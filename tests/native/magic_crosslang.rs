use std::{hint::black_box,time::Instant};
const N:usize=4096;
const REPEATS:usize=128;
fn clean(x:f32)->f32{if x.is_finite(){x}else{0.0}}
#[inline(never)]
fn kernel(p:&mut [f32],d:f32,b:f32,m:f32){
    for v in p{
        let s=clean(*v);
        let x=s*d+b;
        let wet=x-x*x.abs()*0.25;
        *v=clean(s+m*(wet-s));
    }
}
fn main(){
    let mut input=[0f32;N];
    let mut out=[0f32;N];
    for i in 0..N{input[i]=(((i*37)%4096) as i32-2048) as f32/2048.0;}
    for _ in 0..32{out.copy_from_slice(&input);kernel(black_box(&mut out),0.875,0.0625,0.625);black_box(&out);}
    let mut times=[0f64;3];
    let mut hash=0u32;
    for ns in &mut times{
        let mut total=0f64;
        hash=2166136261;
        for _ in 0..REPEATS{
            out.copy_from_slice(&input);
            let t=Instant::now();
            kernel(black_box(&mut out),0.875,0.0625,0.625);
            total+=t.elapsed().as_nanos() as f64;
            for v in &out{hash=(hash^v.to_bits()).wrapping_mul(16777619);}
        }
        *ns=total/(N*REPEATS) as f64;
    }
    times.sort_by(|a,b|a.partial_cmp(b).unwrap());
    println!("Rust-native {:.6} {:08x}",times[1],hash);
}
