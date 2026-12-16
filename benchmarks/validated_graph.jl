using LinearAlgebra
BLAS.set_num_threads(1)
function data(m,n,x)
    a=Matrix{Float64}(undef,m,n)
    for i=1:m,j=1:n
        x=(x*1664525+1013904223)%2^32
        a[i,j]=((x>>24)%127-63)/67.
    end
    a
end
check(v)=all(x->abs(x)<=1e100,v)||error("domain")
function forward!(a,b,c,p,r,out)
    check(a)
    check(b)
    check(c)
    mul!(p,a,b)
    check(p)
    r .= p .+ c
    check(r)
    r .= max.(0.,r)
    check(r)
    r .+= p
    check(r)
    copyto!(out,r)
end
function bench()
    a,b,c=data(28,29,17),data(29,35,31),data(28,35,11)
    c[1,1]=.25
    p,r,out=similar(c),similar(c),similar(c)
    forward!(a,b,c,p,r,out)
    times=Float64[]
    worst=0.
    for t=0:30
        a[1,1]=t/31.
        ref=zeros(size(c))
        for j=1:35,k=1:29,i=1:28
            ref[i,j]+=a[i,k]*b[k,j]
        end
        ref .+= max.(0.,ref .+ c)
        start=time_ns()
        for _=1:16
            forward!(a,b,c,p,r,out)
        end
        push!(times,(time_ns()-start)/16000.)
        worst=max(worst,maximum(abs.(ref.-out)))
        @assert worst<=1e-12
    end
    @show VERSION BLAS.get_config() sort(times)[[16,30]] worst
end
bench()
