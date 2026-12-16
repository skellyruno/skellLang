#[no_mangle]
pub unsafe extern "C" fn rust_uniform(n:i64,out:*mut f64,x:*const f64,v:*const f64,dt:f64){
 for i in 0..n {
  let p= *v.offset(i as isize)*dt;
  let mut z= *x.offset(i as isize);
  for _ in 0..4 {z+=p;}
  *out.offset(i as isize)=z;
 }
}
