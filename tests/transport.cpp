#include "legacy/replay.hpp"
#include "shared.hpp"
#include "gate.hpp"
#include "route.hpp"
#include <cassert>
#include <cstdio>

using namespace eq;
static constexpr Frame tone{{.0008f,-.0008f}};
static void feed(Pipe& p,unsigned n){
    p.raw.produce(n,[](unsigned){return tone;});
    auto pos=p.raw.read();
    p.ready.produce(n,[&](unsigned i){return p.raw.at(pos+i);});
    p.raw.consume(pos+n);
}
static void check(const Frame* b,unsigned n){
    for(unsigned i=0;i<n;++i){
        auto x=b[i].v[0];assert(std::isfinite(x) && x>=0 && x<=tone.v[0] && x==-b[i].v[1]);
    }
}
static void logs(){
    legacy::replay(5760,0,11520,11520,"Render-Unterlauf");
    legacy::replay(11520,1920,9600,3,"Eingangspuffer leer");
    std::puts("Legacy fill: 30 ms -> Render-Unterlauf | 60 ms -> 9597 consumed, 3 left, 9600 submitted silent");
    std::vector<Frame> out(19200);
    {
        Pipe p(192000);Playout r(p,5760);
        feed(p,r.target());assert(r.fill(out.data(),0).count==5760);
        feed(p,3840);assert(p.ready.size()==11520);
        auto b=r.fill(out.data(),0,false,37000);
        assert(b.count==5760 && b.dry && !b.empty && !b.silence && r.live());
        assert(p.ready.size()==5760 && out.front().v[0]==0 && out[5759].v[0]==tone.v[0]);
        check(out.data(),b.count);
        std::puts("30 ms snapshot: render already empty, refilled 5760 frames with fade, no client restart");
    }
    {
        Pipe p(192000);Playout r(p,11520);
        feed(p,r.target());assert(r.fill(out.data(),0).count==11520);
        feed(p,1920);assert(p.ready.size()==9600);
        auto b=r.fill(out.data(),1920,false,49000);
        assert(b.count==9600 && !b.dry && !b.empty && !b.silence && !p.ready.size());
        for(unsigned i=0;i<b.count;++i)assert(out[i].v[0]==tone.v[0]);
        std::puts("60 ms snapshot: submitted all 9600 requested frames, no zeros, no restart");
    }
    for(unsigned psize:{5760,11520}){
        Pipe p(192000);Playout r(p,psize);feed(p,r.target());
        r.fill(out.data(),0);unsigned padding=psize;
        uint64_t frames=0;
        for(unsigned n=0;n<10;++n){
            padding-=1920;feed(p,1920);
            auto b=r.fill(out.data(),padding,false,10000);
            assert(b.count==1920 && !b.empty && !b.dry && !b.silence);
            padding+=b.count;frames+=b.count;
        }
        assert(frames==19200 && padding==psize);
    }
    std::puts("Isolated checker: ten 10 ms render cycles at each legacy capacity OK");
}
static void starvation(){
    for(unsigned hz:{44100u,48000u,96000u,192000u}){
        unsigned n=hz/100;
        Pipe p(hz);Playout r(p,6*n);std::vector<Frame> b(6*n);
        feed(p,r.target());r.fill(b.data(),0);
        auto part=r.fill(b.data(),n);
        assert(part.count==4*n && part.low && !part.empty && !part.silence);
        auto gap=r.fill(b.data(),0);
        assert(gap.dry && gap.empty && r.waiting() && gap.silence==n);
        check(b.data(),gap.count);
        feed(p,n);assert(r.fill(b.data(),0).silence==n && p.ready.size()==n);
        feed(p,n);
        auto resumed=r.fill(b.data(),0);
        assert(resumed.rejoined && resumed.count==2*n && !r.waiting());
        assert(b[0].v[0]==0 && b[n].v[0]==tone.v[0]);
        check(b.data(),resumed.count);
        // All remaining buffered frames are drained, not discarded at pause.
        feed(p,n);auto rest=r.fill(b.data(),4*n,true);
        assert(rest.count==2*n && rest.silence==n && !p.ready.size());
        for(unsigned i=0;i<n;i++)assert(b[i].v[0]==tone.v[0]);
        for(unsigned i=n;i<2*n;i++)assert(b[i].v[0]==0);
        // Stop/start a fresh client should not send any uninitialised sound.
        Pipe fresh(hz);Playout empty(fresh,6*n);assert(!empty.fill(b.data(),0).count);
    }
    std::puts("Partial writes, controlled silence, ramp, tail at pause and restart gates OK");
}
static void drift(unsigned hz,int ppm,int seconds){
    unsigned n=hz/100;Pipe p(hz);Playout r(p,n*10);
    std::vector<Frame> b(n*10);feed(p,r.target());
    unsigned pad=r.fill(b.data(),0).count;
    unsigned least=UINT32_MAX,most=0;int64_t drift=0;
    for(int t=0;t<100*seconds;t++){
        assert(pad>=n);pad-=n;
        drift+=int64_t(n)*ppm;int delta=int(drift/1000000);drift-=delta*1000000;
        feed(p,unsigned(int(n)+delta));
        auto block=r.fill(b.data(),pad,false,10000);
        assert(!block.dry && !block.empty && !block.silence && block.count==n);
        for(unsigned i=0;i<n;i++)assert(b[i].v[0]==tone.v[0] && b[i].v[1]==tone.v[1]);
        pad+=block.count;
        least=std::min(least,p.ready.size());most=std::max(most,p.ready.size());
    }
    assert(least>hz*.010 && most<hz*.090 && std::abs(r.correction()-ppm)<=8);
    std::printf("Drift: Hz=%u simulated_s=%d source_ppm=%+d correction_ppm=%+d ready_frames=%u..%u\n",hz,seconds,ppm,r.correction(),least,most);
}
static void adaptive(){
    Pipe p(192000);Playout r(p,19200);std::vector<Frame> data(19200);
    feed(p,r.target());unsigned pad=r.fill(data.data(),0).count;
    assert(pad==11520 && r.target()==19200);
    feed(p,5760);pad-=5760;
    pad+=r.fill(data.data(),pad,false,30000).count;
    assert(r.deviceTarget()==15360 && pad==15360 && r.target()==19200);
    feed(p,13440);pad-=13440;
    auto b=r.fill(data.data(),pad,false,68680);
    pad+=b.count;
    assert(!b.dry && !b.empty && !b.silence && r.deviceTarget()==17280 && pad==17280);
    for(int i=0;i<36003;++i){
        feed(p,1920);pad-=1920;
        auto fill=r.fill(data.data(),pad,false,10000);pad+=fill.count;
        assert(!fill.empty && !fill.dry && !fill.silence);
    }
    assert(r.deviceTarget()==11520 && pad==11520);
    std::puts("Adaptive allocation: 60 -> 80 -> 90 -> 60 ms; 68.68 ms pilot gap bridged, total target 100 ms");
}
static void gate(){
    Permission p;auto before=p.ticket();
    assert(!p.active());p.changed();p.confirm(before,true,100);
    assert(!p.active());p.confirm(p.ticket(),true,150);
    assert(p.active() && p.valid(151) && !p.valid(1000151));
    p.revoke();assert(!p.valid(151));
    RouteGrace g;assert(g.hold(true,true,10) && g.hold(true,false,20));
    assert(g.hold(true,false,5019) && !g.hold(true,false,5020));
    assert(g.hold(true,true,5080) && !g.hold(false,true,5100));
    Tree tree{{10,{1,true,1}},{11,{10,true,2}},{12,{10,true,3}}};
    assert(stableRoot(tree,{11})==10 && covers(tree,10,1,{12}) && covers(tree,10,1,{}));
    assert(!covers(tree,10,4,{11}));
    tree[50]={12,false,5};
    assert(!covers(tree,10,1,{11}) && stableRoot(tree,{11})==11 && !stableRoot(tree,{12}));
    Staging stage(48000);Pipe audio(48000);
    stage.hold(nullptr,10,0);assert(!stage.size());
    stage.hold(&tone,1,100);assert(audio.raw.size()==0);
    stage.release(audio,200);assert(audio.raw.size()==1);
    stage.hold(&tone,1,300);stage.release(audio,250301);assert(stage.dropped==1 && audio.raw.size()==1);
    std::puts("Short inactivity, stale checks, changed identities, unrelated child, staging expiration OK");
}
int main(){
    logs();starvation();adaptive();gate();
    for(unsigned hz:{44100,48000,96000,192000})
        for(int ppm:{-500,500})drift(hz,ppm,180);
    for(int ppm:{-100,100})drift(192000,ppm,600);
}
