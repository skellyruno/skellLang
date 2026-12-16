#include "../runtime/tensor_schedule.h"
namespace {
using namespace skell::schedule;
void graph_test(const std::vector<Choice>& kernels){
    Plan p;const auto a=p.append({Op::input,3,5}),b=p.append({Op::input,5,7}),c=p.append({Op::input,3,7});
    const auto product=p.append({Op::product,3,7,a,b}),sum=p.append({Op::add,3,7,product,c});
    p.append({Op::relu,3,7,sum});
    for(unsigned seed:{17u,43u,97u}){
        const std::vector<Values> inputs{data(15,seed),data(35,seed+1),data(21,seed+2)};
        Values reference(21);dot(inputs[0].data(),inputs[1].data(),reference.data(),{3,5,7});
        for(std::size_t i=0;i<reference.size();++i)reference[i]=std::max(0.,reference[i]+inputs[2][i]);
        for(const auto& kernel:kernels)if(p.execute(inputs,kernel.run)!=reference)throw std::logic_error("graph parity");
    }
    bool rejected=false;try{p.append({Op::add,3,7,a,b});}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected)throw std::logic_error("invalid graph accepted");
    std::puts("PASS: arbitrary-buffer rectangular graph lowering, residual, activation and shape rejection");
}
void qualification(const std::vector<Choice>& kernels,const std::vector<Measurement>& train){
    const double eps=std::ldexp(1.,-27);
    for(const auto& choice:kernels){
        for(std::size_t width=1;width<=65;++width){
            Values a{-1.,1.+eps},b(width*2,1.),out(width);
            std::fill(b.begin()+width,b.end(),1.-eps);
            checked(choice.run,a,b,out,{1,2,width});
            for(double v:out)if(v!=0.)throw std::logic_error("contracted arithmetic");
        }
        std::printf("Executed %s with strict rounding, widths 1..65\n",choice.name);
    }
    for(std::size_t width=1;width<=65;++width){
        Plan branch;
        branch.append({Op::input,1,width});
        branch.append({Op::input,1,width});
        branch.append({Op::add,1,width,0,1});
        branch.append({Op::relu,1,width,2});
        branch.append({Op::add,1,width,3,3});
        Prepared prepared(branch);
        std::vector<Values> inputs{data(width,19),data(width,29)};
        Values output(width);
        prepared.execute(inputs,output);
        if(output!=branch.execute(inputs,dot))throw std::logic_error("elementwise parity");
        const auto saved=output;
        for(auto index:{std::size_t(0),width-1}){
            inputs[0][index]=inputs[1][index]=-1e100;
            try{prepared.execute(inputs,output);throw std::logic_error("relu hid domain error");}
            catch(const std::domain_error&){}
            if(output!=saved)throw std::logic_error("failed graph modified output");
            inputs[0][index]=inputs[1][index]=0.;
        }
    }
    Plan p;
    p.append({Op::input,28,29});p.append({Op::input,29,35});p.append({Op::input,28,35});
    p.append({Op::product,28,35,0,1});p.append({Op::add,28,35,3,2});
    p.append({Op::relu,28,35,4});p.append({Op::add,28,35,5,3});
    Prepared compiled(p,train);
    if(compiled.workspace_bytes()!=2*28*35*sizeof(double))throw std::logic_error("fanout lifetime");
    std::vector<Values> inputs{data(28*29,17),data(29*35,31),data(28*35,11)};
    Values output(28*35,42.);
    const auto original=output;
    inputs[2][0]=std::nan("");
    try{compiled.execute(inputs,output);throw std::logic_error("accepted NaN");}catch(const std::domain_error&){}
    if(output!=original)throw std::logic_error("partial output");
    inputs[2][0]=.25;
    try{compiled.execute(inputs,inputs[2]);throw std::logic_error("accepted alias");}catch(const std::invalid_argument&){}
    Prepared portable(p);
    const auto picked=kernels.at(predict(train,{28,29,35}));
    std::array<std::array<double,31>,4> times{};
    const auto forward=[&](std::size_t mode){
        if(mode==0)output=p.execute(inputs,dot);
        else if(mode==1)output=p.execute(inputs,picked.run);
        else if(mode==2)portable.execute(inputs,output);
        else compiled.execute(inputs,output);
    };
    for(std::size_t mode=0;mode<times.size();++mode)forward(mode);
    for(std::size_t t=0;t<31;++t){
        inputs[0][0]=static_cast<double>(t)/31.;
        const auto reference=p.execute(inputs,dot);
        for(std::size_t pass=0;pass<times.size();++pass){
            const auto mode=(pass+t)%times.size();
            const auto start=std::chrono::steady_clock::now();
            for(int repeat=0;repeat<16;++repeat)forward(mode);
            times[mode][t]=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/16.;
            if(output!=reference)throw std::logic_error("prepared DAG mismatch");
        }
    }
    for(auto& samples:times)std::sort(samples.begin(),samples.end());
    std::printf("DAG 28x29x35 validated forward us median/p95 dot %.3f/%.3f %s %.3f/%.3f prepared-dot %.3f/%.3f prepared-selected %.3f/%.3f workspace %zu bytes\n",
        times[0][15],times[0][29],picked.name,times[1][15],times[1][29],
        times[2][15],times[2][29],times[3][15],times[3][29],compiled.workspace_bytes());
}
void run(){
    const auto kernels=choices();graph_test(kernels);std::vector<Measurement> train;
    for(Shape s:std::array<Shape,6>{{{4,8,8},{8,16,16},{16,16,32},{24,32,16},{32,32,32},{8,64,64}}})train.push_back(measure(kernels,s,17));
    qualification(kernels,train);
    double predicted=0.,baseline=0.,oracle=0.;unsigned hits=0;
    for(Shape s:std::array<Shape,6>{{{3,7,5},{6,12,13},{12,24,25},{21,31,17},{28,29,35},{9,57,61}}}){
        const auto selected=predict(train,s);const auto measured=measure(kernels,s,97);
        const auto best=std::min_element(measured.time.begin(),measured.time.end());
        hits+=selected==static_cast<std::size_t>(best-measured.time.begin())?1u:0u;
        predicted+=measured.time[selected]/measured.time[0];baseline+=1.;oracle+=*best/measured.time[0];
        std::printf("Heldout %zux%zux%zu: predicted %s %.3f ns, dot %.3f ns, oracle %s %.3f ns\n",s.rows,s.inner,s.cols,kernels[selected].name,measured.time[selected],measured.time[0],kernels[static_cast<std::size_t>(best-measured.time.begin())].name,*best);
    }
    bool rejected=false;Values a(4),b(4),c(4);
    try{checked(dot,a,b,a,{2,2,2});}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected)throw std::logic_error("invalid shape accepted");
    rejected=false;a[0]=std::nan("");
    try{checked(dot,a,b,c,{2,2,2});}catch(const std::domain_error&){rejected=true;}
    if(!rejected)throw std::logic_error("nonfinite data accepted");
    std::printf("Schedule calibration: %zu kernels, 6 heldout shapes, %u oracle matches; mean normalized time predicted %.6f, oracle %.6f\n",kernels.size(),hits,predicted/baseline,oracle/baseline);
}
}
int main(){try{run();return 0;}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
