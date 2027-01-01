#include "makeup.hpp"
#include "transport.hpp"
#include <cassert>
#include <cstdio>
#include <random>

using namespace eq;
constexpr unsigned hz=192000,hop=hz/100;
using Packet=std::vector<Frame>;
static Packet noise(std::mt19937& rng,float peak){
    std::uniform_real_distribution<float> d(-peak,peak);
    Packet p(hop);for(auto& f:p)f={{d(rng),d(rng)}};
    return p;
}
static Packet scaled(Packet p,float gain){for(auto& f:p)for(auto& v:f.v)v*=gain;return p;}
static bool equal(const void* data,const Packet& p){return !std::memcmp(data,p.data(),p.size()*sizeof(Frame));}
static float peak(const void* data){
    float top=0;auto f=static_cast<const Frame*>(data);
    for(unsigned i=0;i<hop;++i)for(float v:f[i].v)top=std::max(top,std::abs(v));
    return top;
}
// 60 ms settle plus 10 ms fade before the level is fully restored.
static void settle(Makeup& m,std::mt19937& rng){
    for(int i=0;i<7;++i){
        auto loud=noise(rng,1);
        assert(peak(m.apply(scaled(loud,sourceScale).data(),hop,true))<=1);
    }
    assert(m.active());
}
int main(){
    std::mt19937 rng(11);
    {   // Identical samples, including the filters and limiter that follow.
        Makeup m(hz);settle(m,rng);
        Config c;c.shape.count=2;c.shape.band[0]={Peak,1000,-6,2,true};c.shape.band[1]={LowShelf,80,4,.7,true};
        Processor direct(hz,c),restored(hz,c);
        for(float level:{1.f,2.f,.1f,1.e-4f,1.e-7f})for(int i=0;i<40;++i){
            auto p=noise(rng,level);
            auto out=m.apply(scaled(p,sourceScale).data(),hop,true);
            assert(equal(out,p));
            Packet copy(hop);std::memcpy(copy.data(),out,hop*sizeof(Frame));
            direct.prepare();restored.prepare();
            for(unsigned k=0;k<hop;++k){
                auto a=direct.process(p[k]),b=restored.process(copy[k]);
                assert(!std::memcmp(&a,&b,sizeof a));
            }
        }
        assert(!m.trips && m.fine);
        assert(!m.apply(nullptr,hop,true) && m.active()); // silence keeps the state
    }
    {   // Not lowered: signal path identical to 1.0, without a copy.
        Makeup m(hz);auto p=noise(rng,1);
        for(int i=0;i<20;++i)assert(m.apply(p.data(),hop,false)==p.data());
        assert(!m.active());
    }
    {   // A session at its original level is never amplified.
        Makeup m(hz);settle(m,rng);
        for(float level:{1.f,.5f,.05f,.005f}){
            auto p=noise(rng,level);
            assert(m.apply(p.data(),hop,true)==p.data() && !m.active());
            settle(m,rng);
        }
        assert(m.trips==4);
        // Mixed with lowered audio, the first loud sample may come late in the packet.
        auto p=scaled(noise(rng,1),sourceScale);p[hop-1].v[1]=.9f;
        assert(m.apply(p.data(),hop,true)==p.data() && m.trips==5);
        auto bad=scaled(noise(rng,1),sourceScale);bad[3].v[0]=NAN;
        settle(m,rng);assert(m.apply(bad.data(),hop,true)==bad.data() && !m.active());
    }
    {   // A lowered flag set too early must not amplify loud audio.
        Makeup m(hz);auto p=noise(rng,.8f);
        for(int i=0;i<50;++i)assert(m.apply(p.data(),hop,true)==p.data());
        assert(!m.active() && !m.trips);
        settle(m,rng);
        m.apply(p.data(),hop,false);assert(!m.active());
    }
    {   // Packet sizes above the preallocated block and a 16/24-bit grid.
        Makeup m(hz);settle(m,rng);
        Packet big(hz/2,Frame{{sourceScale*.5f,-sourceScale*.5f}});
        auto f=static_cast<const Frame*>(m.apply(big.data(),unsigned(big.size()),true));
        assert(f[big.size()-1].v[0]==.5f && f[big.size()-1].v[1]==-.5f);
    }
    std::puts("Source level: bit-exact round trip, unlowered audio never raised, 60 ms settle OK");
}
