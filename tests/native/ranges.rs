// C ABI for the Linux comparison harness. Standard Rust bounds checks
// remain in both variants. Only the checked variant validates the domain.
#[no_mangle]
pub extern "C" fn rust_screened(n: f64, load: f64, probe: f64, checked: bool) -> f64 {
    if checked {
        assert!(n.fract() == 0.0 && (0.0..=48.0).contains(&n));
        assert!(probe.fract() == 0.0 && (0.0..=32.0).contains(&probe));
        assert!(load.is_finite());
    }
    let mut u = [[0.0; 33]; 2];
    for t in 0..n as usize {
        for i in 1..32 {
            let left = load + u[t % 2][i - 1];
            let sum = left + u[t % 2][i + 1];
            if checked {
                assert!(left.is_finite() && sum.is_finite());
            }
            u[1 - t % 2][i] = sum * 0.25;
        }
    }
    u[n as usize % 2][probe as usize]
}
