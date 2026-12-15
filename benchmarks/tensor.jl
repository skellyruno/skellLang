# Exactly representable integer inputs. Use optimized Julia BLAS.
using LinearAlgebra, Statistics
function measure(n)
    a = Float64[mod((i-1)*n+j-1,31) for i=1:n,j=1:n]
    b = Float64[mod((i-1)*n+j-1,19) for i=1:n,j=1:n]
    ref = sum(a[1,k]*b[k,1] for k=1:n)
    times = Float64[]
    for trial=1:8
        t = time_ns()
        c = a*b
        elapsed = time_ns()-t
        @assert c[1,1]==ref
        if trial>3
            push!(times,elapsed/1e6)
        end
    end
    println("Tensor Julia f64 ",n," median ms ",median(times)," first cell ",ref)
end
measure(384)
