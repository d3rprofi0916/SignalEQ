#include "shared.hpp"
#include <cassert>
#include <cstdio>
using namespace eq;
int main(){
    Shared s;
    constexpr int n=200000;
    std::atomic<bool> done{false};
    std::thread ui([&]{
        Config cfg;
        for(int i=1;i<=n;++i){
            cfg.shape.band[0].hz=i;cfg.shape.band[63].hz=i;
            s.settings.publish(cfg);
        }
        done=true;
    });
    Config observed;int seen=0;
    do{
        if(s.settings.take(observed)){
            assert(observed.shape.band[0].hz==observed.shape.band[63].hz);
            assert(observed.shape.band[0].hz>seen);
            seen=int(observed.shape.band[0].hz);
        }
    }while(!done);
    ui.join();assert(s.settings.latest().shape.band[0].hz==n);
    FrameRing ring(1024);
    std::thread sender([&]{
        for(int i=0;i<n;++i){
            while(ring.space()<7)std::this_thread::yield();
            ring.produce(7,[&](unsigned j){return Frame{{float(i*7+j),0}};});
        }
    });
    uint64_t count=0;
    while(count<n*7){
        auto end=ring.written();
        while(count<end){assert(ring.at(count).v[0]==float(count));++count;}
        ring.consume(count);
    }
    sender.join();
    // A non-responsive GUI cannot block render. After the visual capacity is
    // exhausted, skip the tap without consuming any extra audio samples.
    unsigned skipped=0;
    for(int i=0;i<1000;++i){
        if(s.visual.space()>=1920)s.visual.produce(1920,[](unsigned){return Frame{};});
        else ++skipped;
    }
    assert(skipped==966);
    Levels l;
    s.read(&l);assert(!s.visual.size());
    std::printf("200000 configuration updates, %llu frames in order, %u visual blocks skipped without waiting OK\n",
        (unsigned long long)count,skipped);
}
