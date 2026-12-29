#include "render.hpp"
#include <cassert>
#include <cstdio>

using namespace eq;
constexpr unsigned hz=192000, hop=hz/100;
struct Client {
    unsigned cap,used=0,starts=0,parks=0,writes=0,last=0;
    uint64_t frames=0;
    bool running=false;
    Frame first{},final{};
    unsigned padding()const{return used;}
    void consume(unsigned n){assert(running && used>=n);used-=n;}
    void start(){assert(!running && used);++starts;running=true;}
    void park(){assert(running && !used);++parks;running=false;}
    template<class Guard>void submit(const Frame* data,unsigned n,Guard allowed){
        assert(allowed() && n && n+used<=cap);
        first=data[0];final=data[n-1];
        for(unsigned i=0;i<n;++i){
            auto& f=data[i];
            assert(std::isfinite(f.v[0]) && f.v[0]>=0 && f.v[0]<=.0006f && f.v[0]==-f.v[1]);
        }
        used+=n;last=n;frames+=n;++writes;
    }
};
struct Fixture {
    Shared ui;
    Pipe p{hz};
    Processor dsp{hz,{}};
    Metrics m;
    Client device;
    RenderWorker worker;
    explicit Fixture(unsigned cap):device{cap},worker(ui,p,m,cap){
        ui.visible=true;
        feed(unsigned(m.target)-1);wake();
        assert(!device.starts && !device.used);
        feed(1);wake();assert(device.starts==1 && device.used==std::min(cap,6*hop));
    }
    void feed(unsigned n){
        p.raw.produce(n,[](unsigned){return Frame{{.0006f,-.0006f}};});
        while(p.process(dsp)){}
    }
    void wake(bool idle=false,bool park=false){
        worker.service(device,idle,park,[]{return true;});
    }
};
static void underruns(){
    Fixture a(3*hop);
    a.device.consume(3*hop);a.feed(2*hop);
    assert(a.p.ready.size()==11520);
    a.wake();
    assert(a.m.renderDry==1 && a.m.rejoins==1 && !a.m.inputDry && !a.m.zero);
    assert(a.device.starts==1 && a.device.last==5760 && !a.device.first.v[0] && a.device.final.v[0]>0);
    std::printf("Actual render worker: 30 ms case, local submit in %llu us, starts=%u\n",
        (unsigned long long)a.m.recoveryLast.load(),a.device.starts);
    Fixture b(6*hop);
    b.device.consume(5*hop);b.feed(hop);
    assert(b.p.ready.size()==9600);
    b.wake();
    assert(b.device.last==9600 && b.device.starts==1 && !b.m.renderDry && !b.m.inputDry && !b.m.zero);
    assert(!b.p.ready.size());
    b.device.consume(6*hop);b.wake();
    assert(b.m.recovering && b.m.renderDry==1 && b.m.inputDry==1 && b.m.zero==hop);
    // The device is empty and the input genuinely late. Hold the editor
    // mutex throughout a recovery and never consume the visualization queue.
    std::lock_guard<std::mutex> stalled(b.ui.guard);
    auto begin=usecs();
    for(unsigned i=0;i<2;++i){
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        b.device.consume(hop);b.feed(hop);b.wake();
    }
    auto end=usecs();
    assert(b.m.zero==2*hop && !b.m.recovering && b.m.rejoins==1 && b.device.starts==1);
    assert(b.m.recoveryLast>=20000 && b.m.recoveryLast<=end-begin+100000);
    assert(b.device.last==2*hop && !b.device.first.v[0] && b.device.final.v[0]>0);
    std::printf("Actual render worker: 60 ms case, 9600 submitted; induced outage: %llu us to local submit, zero frames=%llu, starts=%u\n",
        (unsigned long long)b.m.recoveryLast.load(),(unsigned long long)b.m.zero.load(),b.device.starts);
    for(unsigned i=0;i<100;++i){
        b.feed(hop);b.device.consume(hop);b.wake();
    }
    assert(b.ui.visual.space()<hop && b.device.starts==1 && !b.device.parks);
}
static void pause(){
    Fixture f(10*hop);
    for(unsigned i=0;i<80;i++){f.device.consume(hop);f.feed(hop);f.wake();}
    auto captured=f.p.raw.written();
    for(unsigned i=0;i<600;++i){
        if(f.device.running)f.device.consume(std::min(hop,f.device.used));
        f.wake(true,i>=500);
    }
    assert(!f.device.running && f.device.parks==1 && f.m.standbys==1);
    assert(f.p.ready.read()==captured && !f.m.inputDry && !f.m.renderDry && !f.m.zero);
    for(unsigned i=0;i<10;++i){f.feed(hop);f.wake();}
    assert(f.device.running && f.device.starts==2 && f.device.first.v[0]==.0006f);
    assert(f.device.used==6*hop);
    auto submitted=f.device.frames;
    bool caught=false;
    try{f.worker.service(f.device,false,false,[]{return false;});}
    catch(const EndStream&){caught=true;}
    assert(caught && f.device.frames==submitted);
    std::puts("Silence after track tail; one planned park; same client primed on resume; revoked route blocked");
}
int main(){underruns();pause();}
