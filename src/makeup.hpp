#pragma once
#include "dsp.hpp"
#include <cstring>

namespace eq {
// Screen sharing may capture every process, whatever output it plays on. The
// source app is therefore lowered on its inaudible output and raised again in
// the private capture. A power of two changes only the float exponent, so the
// round trip returns the identical samples.
constexpr float sourceScale=1.f/1024,sourceMakeup=1024.f;

// Owned by the capture thread. Never amplify audio that was not lowered: a
// new session of the source app could otherwise be 60 dB too loud.
class Makeup {
    // Match the largest input Processor accepts (2.0) for float sources above
    // full scale. Anything higher cannot be lowered audio.
    static constexpr float bound=2*sourceScale;
    const unsigned settle,fade;
    unsigned wait,ramp=0;
    bool raised=false;
    std::vector<Frame> block;
public:
    uint64_t trips=0;
    bool fine=false; // samples below the 24-bit grid prove a float path
    explicit Makeup(unsigned rate):settle(rate*60/1000),fade(rate/100),wait(settle),block(rate/5){}
    bool active()const{return raised;}
    // Returns the packet to forward. The whole packet is inspected first.
    const void* apply(const void* data,unsigned n,bool lowered){
        if(!lowered){raised=false;wait=settle;return data;}
        const auto* src=static_cast<const unsigned char*>(data);
        if(src){
            if(block.size()<n)block.resize(n);
            std::memcpy(block.data(),src,n*sizeof(Frame));
            for(unsigned i=0;i<n;++i)for(float v:block[i].v)if(!(std::abs(v)<=bound)){
                if(raised)++trips;
                raised=false;wait=settle;return data;
            }
        }
        if(!raised){
            wait-=std::min(wait,n);
            if(!wait){raised=true;ramp=fade;}
            return data;
        }
        if(!src){ramp=0;return data;}
        for(unsigned i=0;i<n;++i){
            float gain=sourceMakeup;
            if(ramp){gain*=1.f-float(ramp)/float(fade);--ramp;}
            for(auto& v:block[i].v){
                if(!fine){float grid=v*8388608.f;fine=grid!=std::floor(grid);}
                v*=gain;
            }
        }
        return block.data();
    }
};
}
