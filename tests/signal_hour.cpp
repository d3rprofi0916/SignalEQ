// Deterministic device-clock companion to the separate wall-clock test.
// One hour of PCM, checked against an independent synthetic test meter.
#include "render.hpp"
#include "prototype/src/measurement.hpp"
#include <cassert>
#include <cstdio>
#include <memory>
#include <array>
using namespace eq;
constexpr unsigned hz=192000,hop=1920,cap=19200;
struct Sink {
    unsigned pad=0,starts=0;
    uint64_t count=0;
    std::array<Frame,cap> block{};
    unsigned written=0;
    unsigned padding()const{return pad;}
    void start(){assert(!starts && pad>0);++starts;}
    void park(){assert(false);}
    template<class Guard>void submit(const Frame* b,unsigned n,Guard allowed){
        assert(allowed() && n && n+pad<=cap);
        std::copy_n(b,n,block.data());
        written=n;pad+=n;count+=n;
    }
};
int main(){
    Config c;c.shape.count=2;
    c.shape.band[0]={Peak,1000,-12,2,true};c.shape.band[1]={Notch,3500,0,4,true};
    Pipe pipe(hz);Processor filter(hz,c);Staging hold(hz);
    Shared editor;editor.visible=true;
    Metrics metrics;RenderWorker worker(editor,pipe,metrics,cap);
    Sink sink;
    Permission route;RouteGrace grace;
    lab::Generator a(hz,true),b(hz,false);
    std::array<Frame,hop> source;
    unsigned tracks=0,checks=0,wakes=0,windowCount=0;
    uint64_t accepted=0,frames=0;
    double maxPilot=-180,errB=0,errA=0;
    // The test meter works on ten 100-ms windows, then resets.
    lab::Meter meter(hz);
    int lastWake=-1;
    auto receive=[&](Frame f){
        auto mix=b.next();
        for(unsigned j=0;j<2;j++)mix.v[j]+=f.v[j];
        unsigned sec=unsigned(frames/hz);
        // Ignore windows intersecting a hard synthetic polarity switch.
        // Every frame is still accounted for in the continuity checks.
        if(sec%30!=0 && sec<3600){
            meter.add(mix);
            if(meter.result().complete()){
                for(auto& channel:meter.result().ch){
                    maxPilot=std::max(maxPilot,channel.level[lab::pilot].hi);
                    for(auto i:{0,1}){
                        auto& m=channel.level[i];
                        auto goal=-60.+lab::expected(hz,i);
                        errA=std::max({errA,std::abs(m.lo-goal),std::abs(m.hi-goal)});
                    }
                    auto& ref=channel.level[lab::witness];
                    errB=std::max({errB,std::abs(ref.lo+60),std::abs(ref.hi+60)});
                }
                meter.reset();windowCount+=10;
            }
        }
        ++frames;
    };
    constexpr unsigned ticks=360000;
    // 10 ms consumption, 50 ms uncertain session intervals, 40 ms
    // of DSP backlog, and 30/50/80 ms between render wakeups.
    for(unsigned tick=0;tick<ticks+10;++tick){
        if(tick>9){assert(sink.pad>=hop);sink.pad-=hop;}
        const unsigned track=tick/3000,offset=tick%3000;
        bool switching=track && tick<ticks && offset<5;
        if(!offset && track && tick<ticks){route.changed();++tracks;}
        uint64_t now=10000ull*(tick+1);
        if(tick%20==0 || (track && offset==5)){
            route.confirm(route.ticket(),!switching && tick<ticks,now);++checks;
        }
        assert(grace.hold(route.valid(now),route.active(),now/1000));
        if(tick<ticks){
            for(auto& f:source){
                auto sample=a.next();
                float sign=(track&1)?-1.f:1.f;
                f={{sign*sample.v[0],sign*sample.v[1]}};
            }
            if(!route.active())hold.hold(source.data(),hop,now);
            else {hold.release(pipe,now);pipe.capture(source.data(),hop);}
            accepted+=hop;
        }
        // DSP backlog, without dropping captured frames.
        if(!(offset>=2210 && offset<2214))
            while(pipe.process(filter)){}
        if(tick<9)continue;
        if((offset>=110 && offset<112) || (offset>=510 && offset<514) ||
                (offset>=1210 && offset<1217))continue;
        auto delta=lastWake<0?0:10000*(int(tick)-lastWake);
        lastWake=int(tick);if(delta>=24000)++wakes;
        bool idle=switching || tick>=ticks;
        sink.written=0;
        worker.service(sink,idle,false,[&]{return route.valid(now);},[&]{return now;});
        assert(!metrics.renderDry && !metrics.inputDry && !metrics.zero);
        for(unsigned j=0;j<sink.written;++j){
            if(frames<3600ull*hz)receive(sink.block[j]);
            else assert(sink.block[j].v[0]==0 && sink.block[j].v[1]==0);
        }
        if(tick<ticks)assert(sink.count==pipe.ready.read());
    }
    assert(sink.starts==1 && !metrics.standbys && metrics.render.interval==80000);
    assert(pipe.ready.read()==accepted && !metrics.ppm);
    assert(!hold.dropped && !pipe.ready.size() && !pipe.raw.size());
    assert(frames==accepted && accepted==3600ull*hz);
    assert(maxPilot<-100 && errB<.01 && errA<.01 && windowCount==34800);
    std::printf("Virtual device: %u Hz frames=%llu checked_ms=%llu track_changes=%u checks=%u late_cycles=%u\n",hz,
        (unsigned long long)frames,(unsigned long long)frames*1000/hz,tracks,checks,wakes);
    std::printf("100 ms windows per channel=%u; max pilot=%.5f dBFS; max error A=%.7f dB, B=%.7f dB\n",windowCount,maxPilot,errA,errB);
    std::printf("RenderWorker: starts=%u dry=%llu empty=%llu inserted_frames=%llu max_interval_us=%llu\n",
        sink.starts,(unsigned long long)metrics.renderDry.load(),(unsigned long long)metrics.inputDry.load(),
        (unsigned long long)metrics.zero.load(),(unsigned long long)metrics.render.interval.load());
    std::puts("No unplanned resets, no starvation, no lost or duplicated frames. PASS");
}
