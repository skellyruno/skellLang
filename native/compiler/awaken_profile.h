#pragma once
#include <array>
#include <cmath>
#include <istream>
#include <ostream>
#include <iomanip>
#include <locale>
#include <stdexcept>
#include <string>
namespace skell {
struct AwakenProfile {
    static constexpr std::size_t features=25;
    std::array<double,features> weights{};
    double score(const std::array<double,features>& x) const noexcept{
        double total=0.;for(std::size_t i=0;i<features;++i)total+=weights[i]*x[i];return total;
    }
    void validate() const{
        for(double w:weights)if(!std::isfinite(w)||std::abs(w)>10000.)throw std::invalid_argument("invalid Awaken weight");
    }
    static AwakenProfile read(std::istream& in){
        in.imbue(std::locale::classic());std::string version;
        if(!(in>>version)||version!="awaken-cost-v1")throw std::runtime_error("invalid Awaken profile");
        AwakenProfile p;for(double& w:p.weights)if(!(in>>w))throw std::runtime_error("incomplete Awaken profile");
        std::string extra;if(in>>extra)throw std::runtime_error("trailing Awaken profile data");
        p.validate();return p;
    }
    void write(std::ostream& out) const{
        validate();out.imbue(std::locale::classic());out<<"awaken-cost-v1\n"<<std::setprecision(17);
        for(double w:weights)out<<w<<'\n';
        if(!out)throw std::runtime_error("Awaken profile write failed");
    }
};
}
