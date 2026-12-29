#include "gate.hpp"
#include <cassert>
#include <cstdio>

using namespace eq;
static constexpr unsigned rate=192000,hop=rate/100,cap=10*hop;
static Frame sample(uint64_t index){
    return {{float((index%8191+1)*1.e-7),float(-(double(index%5741)+1.)*1.e-7)}};
}
static void run(int inactiveTicks,bool paused){
    Pipe pipe(rate);
    Staging stage(rate);
    Playout player(pipe,cap);
    Processor neutral(rate,{});
    PauseTail tail;
    RouteGrace grace;
    Permission permission;
    uint64_t checked=0,produced=0;
    unsigned pad=0,silence=0,parks=0;
    bool parked=false;
    std::array<Frame,hop> source;
    std::vector<Frame> buf(cap);
    for(int tick=0;tick<300+inactiveTicks;++tick){
        uint64_t t=uint64_t(tick+1)*10000;
        const bool wait=tick>=100 && tick<100+inactiveTicks;
        if(tick==100)permission.changed();
        permission.confirm(permission.ticket(),!wait,t);
        assert(permission.valid(t) && permission.active()!=wait);
        const bool cold=!grace.hold(true,!wait,t/1000);
        if(cold && !parked){++parks;parked=true;}
        if(!paused || !wait){
            for(auto& f:source)f=sample(produced++);
            if(wait)stage.hold(source.data(),hop,t);
            else{stage.release(pipe,t);pipe.capture(source.data(),hop);}
        }
        while(pipe.process(neutral)){}
        if(tick<9)continue;
        if(tick>9)pad-=std::min(pad,hop);
        if(cold && !pipe.ready.size())continue;
        // A parked Windows renderer is re-primed on resume.
        if(parked && !wait)break;
        auto b=player.fill(buf.data(),pad,wait,10000);
        tail.limit(b,wait,t,rate,pad);pad+=b.count;silence+=b.silence;
        for(unsigned i=0;i<b.count-b.silence;++i,++checked){
            if(checked<rate/2)continue;
            auto expected=sample(checked);
            assert(buf[i].v[0]==expected.v[0] && buf[i].v[1]==expected.v[1]);
        }
        assert(!b.empty && !b.dry);
    }
    assert(!stage.dropped);
    if(!paused)assert(!silence && checked+pipe.ready.size()==produced);
    if(inactiveTicks<500)assert(!parks);
    if(parked)assert(checked==produced-hop);
    std::printf("inactive_ms=%d paused=%d checked_frames=%llu planned_parks=%u withheld_loss=0\n",
        inactiveTicks*10,paused,(unsigned long long)checked,parks);
}
int main(){
    for(int ticks:{1,2,4,5,6,7,8})run(ticks,false);
    for(int ticks:{10,15,20,25,30,120,280,490,540})run(ticks,true);
}
