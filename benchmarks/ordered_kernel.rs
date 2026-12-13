// Same IEEE arithmetic as the C++ and generated kernels. The caller owns
// three valid, disjoint arrays; n is their common length.
#[no_mangle]
pub unsafe extern "C" fn rust_kernel(state: *mut f32, target: *const f32, coeff: *const f32, n: usize) {
    let s = unsafe { std::slice::from_raw_parts_mut(state,n) };
    let t = unsafe { std::slice::from_raw_parts(target,n) };
    let c = unsafe { std::slice::from_raw_parts(coeff,n) };
    for ((x,y),k) in s.iter_mut().zip(t.iter()).zip(c.iter()) {
        *x = *x + *k * (*y - *x);
    }
}
