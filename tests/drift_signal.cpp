// Fixed 1 kHz sinusoid in source samples. Compare the output frequency
// against the independently scheduled source/consumer ratio after lock.
#include "render.hpp"
#include <cassert>
#include <cstdio>
using namespace eq;
constexpr unsigned hz=192000, hop=hz/100, cap=hop*10;
struct Client {
    unsigned used=0,starts=0;
    uint64_t frames=0,crossings=0;
    double previous=0,begin=0,end=0,maxDelta=0,peak=0;
    unsigned padding()const{return used;}
    void start(){++starts;assert(starts==1);}
    void park(){assert(false);}
    template<class Guard>void submit(const Frame* data,unsigned n,Guard allowed){
        assert(allowed() && n && n+used<=cap);
        used+=n;
        for(unsigned i=0;i<n;++i,++frames){
            double s=data[i].v[0];
            assert(std::isfinite(s) && data[i].v[1]==-s);
            if(frames>=120ull*hz && previous<=0 && s>0){
                double pos=double(frames)-s/(s-previous);
                if(crossings++==0)begin=pos;
                end=pos;
            }
            peak=std::max(peak,std::abs(s));
            maxDelta=std::max(maxDelta,std::abs(s-previous));
            previous=s;
        }
    }
};
static void test(int skew){
    Pipe pipe(hz);Metrics m;Shared state;Client sink;
    RenderWorker worker(state,pipe,m,cap);
    std::array<Frame,192> sine;
    for(unsigned i=0;i<sine.size();++i){
        auto y=float(.001*std::sin(2*pi*i/sine.size()));sine[i]={{y,-y}};
    }
    Processor filter(hz,{});
    uint64_t pos=0;
    auto feed=[&](unsigned n){
        pipe.raw.produce(n,[&](unsigned){return sine[pos++%sine.size()];});
        while(pipe.process(filter)){}
    };
    uint64_t t=1;
    auto wake=[&]{worker.service(sink,false,false,[]{return true;},[&]{return t;});};
    feed(cap);wake();
    int64_t error=0;
    for(unsigned tick=1;tick<=21000;){
        unsigned periods=tick%3000==60?4:1;
        unsigned n=periods*hop;
        error+=int64_t(n)*skew;
        int drift=int(error/1000000);error-=int64_t(drift)*1000000;
        assert(sink.used>=n);sink.used-=n;
        feed(unsigned(int(n)+drift));t+=10000ull*periods;tick+=periods;
        wake();
    }
    assert(!m.renderDry && !m.inputDry && !m.zero && !m.standbys && sink.starts==1);
    assert(m.rates.duration()>=180000 && std::abs(m.rates.ppm()-skew)<=1);
    double frequency=(sink.crossings-1)*double(hz)/(sink.end-sink.begin);
    double target=1000*(1.+skew*.000001);
    std::printf("skew=%+d measured_ppm=%+d correction_ppm=%+d target_Hz=%.6f f_Hz=%.6f max_step=%.8f peak=%.8f starts=%u\n",
        skew,m.rates.ppm(),int(m.ppm),target,frequency,sink.maxDelta,sink.peak,sink.starts);
    assert(std::abs(frequency-target)<.01 && std::abs(int(m.ppm)-skew)<=10);
    assert(sink.maxDelta<.000034 && sink.peak<.001001);
}
int main(){
    for(int skew:{-1000,-500,-100,100,500,1000})test(skew);
}
