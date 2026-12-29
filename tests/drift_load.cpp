#include "transport.hpp"
#include <cassert>
#include <cstdio>

using namespace eq;
static bool run(unsigned hz,int ppm,unsigned seconds){
    const unsigned hop=hz/100;
    Pipe p(hz);Playout r(p,10*hop);
    const Frame tone{{.0008f,-.0008f}};
    auto push=[&](unsigned n){
        p.raw.produce(n,[&](unsigned){return tone;});
        p.ready.produce(n,[&](unsigned){return tone;});
        p.raw.consume(p.raw.written());
    };
    std::vector<Frame> buf(10*hop);
    push(r.target());
    unsigned pad=r.fill(buf.data(),0).count;
    int64_t error=0;
    unsigned least=UINT32_MAX,minDevice=UINT32_MAX,tick=0;
    while(tick<seconds*100){
        // A 40 ms service gap every 30 s keeps the shifted allocation active.
        unsigned ticks=tick%3000==60?4:1;
        if(pad<ticks*hop)break;
        pad-=ticks*hop;
        error+=int64_t(hop)*ticks*ppm;
        int delta=int(error/1000000);error-=delta*1000000;
        push(unsigned(int(hop*ticks)+delta));
        auto b=r.fill(buf.data(),pad,false,ticks*10000ull);
        if(b.dry || b.empty || b.silence)break;
        for(unsigned j=0;j<b.count;++j)assert(buf[j].v[0]==tone.v[0] && buf[j].v[1]==tone.v[1]);
        pad+=b.count;least=std::min(least,p.ready.size());
        minDevice=std::min(minDevice,pad);tick+=ticks;
    }
    bool ok=tick>=seconds*100 && minDevice>=6*hop && std::abs(r.correction()-ppm)<=10;
    std::printf("hz=%u skew=%+d duration_ms=%u correction=%+d min_software=%u min_device=%u %s\n",
        hz,ppm,tick*10,r.correction(),least,minDevice,ok?"PASS":"FAIL");
    return ok;
}
int main(){
    bool ok=true;
    for(unsigned hz:{44100,48000,96000,192000})
        for(int p:{-500,500})ok&=run(hz,p,240);
    for(int p:{-1000,-100,100,1000})ok&=run(192000,p,420);
    return ok?0:1;
}
