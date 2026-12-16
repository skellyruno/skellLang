#pragma once
#include "continual_evolution.h"
#include <cctype>
#include <sstream>
namespace skell::awaken {
// A candidate is never deployed by this API. A caller supplies an independent
// qualification set, schema identity and explicit acceptance policy.
class Deployment {
    ContinualHead model_;
    std::size_t source_;
    std::vector<std::size_t> indices_;
    std::string schema_;
    static bool schema_ok(const std::string& s){
        if(s.empty()||s.size()>64)return false;
        for(unsigned char ch:s)if(!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='-'||ch=='_'||ch=='.'))return false;
        return true;
    }
public:
    Deployment(ContinualHead model,std::size_t source,std::vector<std::size_t> indices,std::string schema):model_(std::move(model)),source_(source),indices_(std::move(indices)),schema_(std::move(schema)){
        if(!schema_ok(schema_)||source_<1||source_>128||indices_.size()!=model_.features()||!model_.seen())throw std::invalid_argument("deployment shape");
        for(std::size_t i=0;i<indices_.size();++i)if(indices_[i]>=source_||(i&&indices_[i]<=indices_[i-1]))throw std::invalid_argument("deployment mapping");
    }
    std::size_t predict(const std::vector<double>& row)const{
        if(row.size()!=source_)throw std::invalid_argument("deployment input shape");
        for(double v:row)if(!std::isfinite(v)||std::abs(v)>100.)throw std::invalid_argument("deployment input domain");
        std::vector<double> z;z.reserve(indices_.size());for(auto i:indices_)z.push_back(row[i]);return model_.predict(z);
    }
    std::size_t source_features()const noexcept{return source_;}
    std::size_t classes()const noexcept{return model_.classes();}
    const std::vector<std::size_t>& indices()const noexcept{return indices_;}
    const std::string& schema()const noexcept{return schema_;}
    void write(std::ostream& out)const{
        out.imbue(std::locale::classic());out<<"skell-deployment-v1 "<<schema_<<' '<<source_<<' '<<indices_.size()<<'\n';
        for(auto i:indices_){out<<i<<' ';}out<<'\n';model_.write(out);
    }
    static Deployment read(std::istream& in,const std::string& expected){
        // Bounded trusted local stream, not an authentication mechanism.
        in.imbue(std::locale::classic());std::string tag,schema;std::size_t d=0,m=0;
        if(!(in>>tag>>schema>>d>>m)||tag!="skell-deployment-v1"||!schema_ok(schema)||schema!=expected||d<1||d>128||m<1||m>d)throw std::invalid_argument("deployment header");
        std::vector<std::size_t> indices(m);for(auto& i:indices)if(!(in>>i))throw std::invalid_argument("deployment mapping");
        auto model=ContinualHead::read(in);return Deployment(std::move(model),d,std::move(indices),schema);
    }
};
struct Qualification {bool accepted;std::size_t baseline_correct,candidate_correct,regressions;};
inline Qualification qualify(const ContinualHead& base,const Deployment& candidate,const std::vector<double>& x,const std::vector<std::size_t>& y){
    const auto d=base.features(),c=base.classes();
    if(!base.seen()||candidate.source_features()!=d||candidate.classes()!=c||y.empty()||y.size()>4096||x.size()!=d*y.size())throw std::invalid_argument("qualification shape");
    std::vector<std::size_t> counts(c);Qualification q{false,0,0,0};
    for(std::size_t i=0;i<y.size();++i){if(y[i]>=c)throw std::invalid_argument("qualification label");++counts[y[i]];std::vector<double> row(x.begin()+i*d,x.begin()+(i+1)*d);bool a=base.predict(row)==y[i],b=candidate.predict(row)==y[i];q.baseline_correct+=a;q.candidate_correct+=b;q.regressions+=a&&!b;}
    for(auto n:counts)if(n<8)throw std::invalid_argument("qualification coverage");
    q.accepted=q.regressions==0&&q.candidate_correct>=q.baseline_correct;return q;
}
}
