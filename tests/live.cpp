// Full wall-time run, with a paced virtual 10 ms hardware clock. No system
// audio. Unlike the independent stress clocks, a delayed machine does not
// fabricate several hundred milliseconds of packets in a single burst.
// Always report late wall periods and the largest stall separately.
#include "render.hpp"
#include <condition_variable>
#include <mutex>
#include <cstdio>
#include <chrono>
#include <thread>
#include <atomic>
#include <string>
#include <cstdlib>
using namespace eq;
using Time=std::chrono::steady_clock;
using namespace std::chrono;
constexpr unsigned hz=192000, hop=hz/100, cap=10*hop;
using Block=std::array<Frame,hop>;
struct Sink {
    std::array<Frame,cap> block{};
    unsigned used=0,count=0,starts=0,parks=0;
    unsigned padding()const{return used;}
    void start(){++starts;}
    void park(){++parks;}
    template<class Guard>void submit(const Frame* data,unsigned n,Guard allowed){
        require(n && used+n<=cap && allowed(),"submit");
        std::copy_n(data,n,block.data());
        count=n;used+=n;
    }
};
struct Sources {
    Block a[2],b{};
    Sources(){
        for(unsigned i=0;i<hop;++i){
            auto sine=[&](double f){return .001*std::sin(2*pi*f*i/hz);};
            // Each component is -60 dBFS, all are periodic in 10 ms.
            for(unsigned k=0;k<2;++k){
                float s=float(sine(k?400:200)+sine(1000)+sine(3500));
                a[k][i]={{s,-s}};
            }
            float separate=float(sine(1700));b[i]={{separate,separate}};
        }
    }
    const Block& input(unsigned t)const{
        static const Block pause{};
        if(t%12000>=6000 && t%12000<6100)return pause;
        return a[(t/1500)%2];
    }
};
static Config settings(){
    Config c;c.shape.count=5;
    c.shape.band[0]={Peak,1000,-12,2,true};
    c.shape.band[1]={Notch,3500,0,4,true};
    c.shape.band[2]={LowShelf,65,-.5,.75,true};
    c.shape.band[3]={Peak,240,-1.5,1.3,true};
    c.shape.band[4]={HighShelf,11000,-1,.71,true};
    return c;
}
struct Interval {
    uint64_t worst=0,work=0;
    Time::time_point last{};
    void begin(){
        auto t=Time::now();
        if(last!=Time::time_point{})worst=std::max(worst,uint64_t(duration_cast<microseconds>(t-last).count()));
        last=t;
    }
    void end(){work=std::max(work,uint64_t(duration_cast<microseconds>(Time::now()-last).count()));}
};
int main(int argc,char** argv){
    const unsigned secondsToRun=argc>1?unsigned(std::atoi(argv[1])):3600;
    if(!secondsToRun || secondsToRun>86400)return 2;
    const unsigned ticks=secondsToRun*100;
    Pipe p(hz);Sources src;Shared editor;Metrics m;Sink sink;
    // Leave the GUI unread so that visualization has to drop blocks.
    editor.visible=true;
    RenderWorker worker(editor,p,m,cap);
    Processor dsp(hz,settings()),reference(hz,settings());
    std::atomic<bool> stop{false};
    std::atomic<unsigned> restarts{0},checks{0},spikes{0},idleEvents{0};
    Interval ac,fx,play;
    uint64_t maxControl=0;
    uint64_t badFrames=0,bChanged=0,actual=0,missedPeriods=0,maxLateUs=0;
    unsigned least=UINT32_MAX,most=0,stallsIn=0,stallsFx=0;
    double biggest=0;
    const auto origin=Time::now()+milliseconds(150);
    std::mutex guard;std::condition_variable changed;
    unsigned released=0;
    uint64_t wallMiss=0,maxWallGap=0,totalStretch=0;
    auto waitTick=[&](unsigned n){
        std::unique_lock<std::mutex> l(guard);
        changed.wait(l,[&]{return released>n;});return released-1;
    };
    std::thread driver([&]{
        auto next=origin,prev=origin;
        for(unsigned t=0;t<ticks+12;++t){
            std::this_thread::sleep_until(next);
            auto now=Time::now();
            maxWallGap=std::max(maxWallGap,uint64_t(duration_cast<microseconds>(now-prev).count()));
            prev=now;
            if(now-next>=milliseconds(10)){
                ++wallMiss;
                totalStretch+=duration_cast<microseconds>(now-next).count();next=now;
            }
            {std::lock_guard<std::mutex> lock(guard);released=t+1;}
            changed.notify_all();
            next+=milliseconds(10);
        }
    });
    std::printf("Wall-paced shared device clock | hz=%u stereo | period_frames=%u | device_frames=%u | five filters | seconds=%u\n",hz,hop,cap,secondsToRun);
    std::fflush(stdout);
    std::thread supervisor([&]{
        RouteGrace state;
        for(unsigned n=0;!stop;n++){
            auto t=Time::now();auto now=duration_cast<milliseconds>(t-origin).count();
            if(now<0){std::this_thread::sleep_until(origin);continue;}
            bool idle=(now%15000<180) || ((now%120000)>=60000 && (now%120000)<61000);
            if(idle)++idleEvents;
            if(!state.hold(true,!idle,uint64_t(now)))++restarts;
            const int delay=n%19==0?180:n%7==0?49:n%5==0?37:n%2==0?28:43;
            std::this_thread::sleep_for(milliseconds(delay));++checks;
            maxControl=std::max(maxControl,uint64_t(duration_cast<microseconds>(Time::now()-t).count()));
            std::this_thread::sleep_until(t+milliseconds(200));
        }
    });
    std::thread load([&]{
        std::this_thread::sleep_until(origin);
        while(!stop){
            auto t=Time::now();
            volatile unsigned x=9;
            while(Time::now()-t<milliseconds(95))for(int j=0;j<600;++j)x=x*1664525u+1013904223u;
            ++spikes;std::this_thread::sleep_until(t+milliseconds(975));
        }
    });
    std::thread capture([&]{
        for(unsigned i=0;i<ticks+12;++i){
            waitTick(i);
            if(i%731==210){std::this_thread::sleep_for(milliseconds(18));++stallsIn;}
            ac.begin();
            p.capture(src.input(i).data(),hop);
            ac.end();
        }
    });
    std::thread processing([&]{
        unsigned done=0,nextDelay=435;
        while(!stop){
            if(done>=nextDelay*hop){
                std::this_thread::sleep_for(milliseconds(19));++stallsFx;nextDelay+=1133;
            }
            if(!p.raw.size()){std::this_thread::sleep_for(microseconds(350));continue;}
            fx.begin();
            done+=p.process(dsp);
            fx.end();
        }
    });
    auto& block=sink.block;
    unsigned& padding=sink.used;
    uint64_t startUs=0;unsigned priorTick=0;
    unsigned maxDevice=0;
    for(unsigned i=0;i<=ticks;){
        unsigned actualTick=waitTick(i+9);
        std::this_thread::sleep_for(milliseconds(4));  // Inspect after the current packet.
        if(i%3000==71)std::this_thread::sleep_for(milliseconds(24));
        if(i%733==153)std::this_thread::sleep_for(milliseconds(7));
        auto now=Time::now();
        {std::lock_guard<std::mutex> l(guard);actualTick=released-1;}
        uint64_t us=uint64_t(duration_cast<microseconds>(now-origin).count());
        if(i==0){startUs=us;priorTick=actualTick;}
        unsigned due=actualTick-priorTick;
        if(due>1)maxLateUs=std::max<uint64_t>(maxLateUs,(due-1)*10000);
        for(unsigned j=0;j<due;++j){
            if(padding<hop)++missedPeriods;
            padding-=std::min(padding,hop);
        }
        priorTick=actualTick;
        unsigned old=i;i=std::min(ticks+1,actualTick-8);
        play.begin();
        sink.count=0;
        worker.service(sink,false,false,[]{return true;});
        maxDevice=std::max(maxDevice,unsigned(m.ahead));
        play.end();
        auto queued=p.ready.size();
        least=std::min(least,queued);most=std::max(most,queued);
        // Oracle consumes exactly one copy of source A per sample in order.
        // Compare both channels and the independent in-phase B downmix.
        for(unsigned j=0;j<sink.count;++j){
            auto idx=unsigned(actual%hop);
            Frame exact=reference.process(src.input(unsigned(actual/hop))[idx]);
            auto& out=block[j];
            if(out.v[0]!=exact.v[0] || out.v[1]!=exact.v[1])++badFrames;
            auto& b=src.b[idx];
            double midpoint=.5*((double(out.v[0])+b.v[0])+(double(out.v[1])+b.v[1]));
            if(std::abs(midpoint-b.v[0])>1e-10)++bChanged;
            biggest=std::max(biggest,std::abs(double(out.v[0])));
            ++actual;
        }
        if(i/6000!=old/6000 || i>ticks){
            std::printf("elapsed_ms=%llu frames=%llu dry=%llu empty=%llu missed=%llu zeros=%llu mismatch=%llu B_change=%llu restarts=%u render_max_us=%llu ready=%u..%u ppm=%d\n",
               (unsigned long long)((us-startUs)/1000),(unsigned long long)actual,(unsigned long long)m.renderDry.load(),
               (unsigned long long)m.inputDry.load(),(unsigned long long)missedPeriods,(unsigned long long)m.zero.load(),
               (unsigned long long)badFrames,(unsigned long long)bChanged,restarts.load(),(unsigned long long)play.worst,least,most,m.ppm.load());
            std::fflush(stdout);
        }
    }
    std::printf("Device target maximum=%u, final=%u, total target=%u frames\n",maxDevice,unsigned(m.ahead),unsigned(m.target));
    stop=true;
    capture.join();processing.join();supervisor.join();load.join();driver.join();
    std::printf("Paced clock: periods at least 10 ms overdue=%llu max_wall_gap_us=%llu cumulative_extension_us=%llu\n",
       (unsigned long long)wallMiss,(unsigned long long)maxWallGap,(unsigned long long)totalStretch);
    auto elapsed=duration_cast<milliseconds>(Time::now()-origin).count();
    auto report=[](const char* name,Interval t){std::printf("%s max interval us=%llu work us=%llu\n",name,(unsigned long long)t.worst,(unsigned long long)t.work);};
    report("capture",ac);report("dsp",fx);report("render",play);
    std::printf("wall_ms=%lld checks=%u control_max_us=%llu cpu_bursts=%u input_stalls=%u dsp_stalls=%u inactive_checks=%u track_changes=%u pauses=%u max_late_us=%llu peak=%.8f\n",
        (long long)elapsed,checks.load(),(unsigned long long)maxControl,spikes.load(),stallsIn,stallsFx,idleEvents.load(),(ticks-1)/1500,
        (ticks+5999)/12000,(unsigned long long)maxLateUs,biggest);
    std::printf("RenderWorker: starts=%u parks=%u max_service_us=%llu max_ready_before=%llu min_padding=%llu visual_space=%u\n",
        sink.starts,sink.parks,(unsigned long long)m.render.work.load(),(unsigned long long)m.readyMax.load(),
        (unsigned long long)m.padMin.load(),editor.visual.space());
    bool ok=sink.starts==1 && !sink.parks && actual>=uint64_t(secondsToRun)*hz && elapsed>=1000ll*secondsToRun && !m.renderDry.load() && !m.inputDry.load() &&
        !m.zero.load() && !missedPeriods && !badFrames && !bChanged && !restarts && biggest<.005;
    std::puts(ok?"PASS":"FAIL");return ok?0:1;
}
