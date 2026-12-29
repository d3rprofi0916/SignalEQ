#pragma once
#include "dsp.hpp"
#include <atomic>
#include <cstring>

namespace eq {
static_assert(std::atomic<uint64_t>::is_always_lock_free);
static_assert(std::atomic<unsigned>::is_always_lock_free);

// Exactly one producer and one consumer. A batch is visible only once its
// last frame has been written. Neither side owns the other's cursor.
class FrameRing {
    std::vector<Frame> data;
    const unsigned mask;
    alignas(64) std::atomic<uint64_t> head{0};
    alignas(64) std::atomic<uint64_t> tail{0};
    static unsigned power2(unsigned capacity){
        unsigned n=8;while(n<capacity)n*=2;return n;
    }
public:
    explicit FrameRing(unsigned n):data(power2(n)),mask(unsigned(data.size()-1)){}
    uint64_t written()const{return head.load(std::memory_order_acquire);}
    uint64_t read()const{return tail.load(std::memory_order_acquire);}
    unsigned size()const{
        auto t=read(),h=written();
        return unsigned(std::min<uint64_t>(data.size(),h-t));
    }
    unsigned space()const{return unsigned(data.size())-size();}
    const Frame& at(uint64_t i)const{return data[i&mask];}
    template<class Next> void produce(unsigned n,Next next){
        auto h=head.load(std::memory_order_relaxed);
        require(n<=data.size()-(h-read()),"FIFO voll");
        for(unsigned i=0;i<n;++i)data[(h+i)&mask]=next(i);
        head.store(h+n,std::memory_order_release);
    }
    void consume(uint64_t end){tail.store(end,std::memory_order_release);}
};

// Capture -> raw -> one DSP owner -> ready -> render. Each clock may run
// independently. The GUI has no access to the audio rings.
struct Pipe {
    const unsigned rate;
    FrameRing raw,ready;
    explicit Pipe(unsigned hz):rate(hz),raw(hz/2),ready(hz/2){require(supported(rate),"Rate");}
    void capture(const void* ptr,unsigned n){
        auto bytes=static_cast<const unsigned char*>(ptr);
        raw.produce(n,[&](unsigned i){
            Frame f{};if(bytes)std::memcpy(&f,bytes+i*sizeof(Frame),sizeof(Frame));return f;
        });
    }
    unsigned process(Processor& filter){
        auto n=std::min({raw.size(),ready.space(),rate/200});
        if(!n)return 0;
        filter.prepare();filter.clearMeter();
        auto start=raw.read();
        ready.produce(n,[&](unsigned i){return filter.process(raw.at(start+i));});
        raw.consume(start+n);
        return n;
    }
};

inline double ease(double t){return t*t*(3.-2.*t);}

// The error is the number of captured-but-unconsumed frames, including DSP
// work in flight, plus WASAPI padding. Ignore packet jitter in the dead band.
// The target reserve is independent of the endpoint's negotiated capacity.
class ClockControl {
    unsigned rate;
    double reserve=.040,stable=0,smoothed=0,ppm=0;
public:
    explicit ClockControl(unsigned hz):rate(hz){}
    unsigned target()const{return unsigned(reserve*rate+.5);}
    int correction()const{return int(std::round(ppm));}
    double step()const{return 1+ppm*.000001;}
    void pressure(){
        reserve=std::min(.095,reserve+.010);stable=0;
    }
    void update(unsigned available,unsigned padding,unsigned cap,unsigned frames){
        const double dt=double(frames)/rate;
        stable+=dt;
        if(stable>=30){reserve=std::max(.040,reserve-.002);stable=0;}
        double e=(double(available)+padding-cap)/rate-reserve;
        smoothed+=std::min(1.,dt/1.5)*(e-smoothed);
        double goal=std::clamp((smoothed-std::clamp(smoothed,-.006,.006))*100000.,-1500.,1500.);
        ppm+=std::clamp(goal-ppm,-dt*300.,dt*300.);
        if(std::abs(ppm)<.00001)ppm=0;
    }
};

struct Refill {
    unsigned count=0,silence=0;
    bool low=false,dry=false,empty=false,rejoined=false,priming=false;
};
class Playout {
    Pipe& pipe;
    const unsigned rate,cap,nominal;
    ClockControl clock;
    unsigned ahead;
    uint64_t calm=0;
    // Shift existing reserve to the hardware queue when render wakes late.
    // A larger WASAPI allocation does not imply filling it on every cycle.
    void rebalance(uint64_t elapsedUs){
        if(elapsedUs>=24000){
            unsigned ms=elapsedUs>=32000?90:80;
            ahead=std::max(ahead,std::min(cap,rate*ms/1000));
            calm=0;
        }else if(ahead>nominal){
            calm+=elapsedUs;
            if(calm>=120000000){ahead=std::max(nominal,ahead-rate/100);calm=0;}
        }
    }
    bool running=false,starved=false,resume=false;
    unsigned ramp=0,pressureCount=0;
    double phase=0;
    Frame previous{};
public:
    uint64_t dryCount=0,emptyCount=0,zeroFrames=0,partial=0;
    Playout(Pipe& p,unsigned size):pipe(p),rate(p.rate),cap(size),nominal(std::min(cap,rate*60/1000)),clock(rate),ahead(nominal){
        require(cap && cap<=rate/5,"Ungültige Puffergröße");
    }
    unsigned target()const{return nominal+clock.target();}
    unsigned deviceTarget()const{return ahead;}
    int correction()const{return clock.correction();}
    bool live()const{return running;}
    bool waiting()const{return starved;}

    // Supply up to capacity-padding frames. A short packet is a valid WASAPI
    // write. No speculative dequeue, rewind, duplicate or uninitialised tail.
    Refill fill(Frame* dst,unsigned padding,bool idle=false,uint64_t elapsedUs=0){
        require(padding<=cap,"Ungültiger Pufferstand");
        Refill out;
        if(!idle && running)rebalance(elapsedUs);
        auto& queue=pipe.ready;
        auto start=queue.read();
        const unsigned have=unsigned(queue.written()-start);
        // A slower source needs real future samples for interpolation. If
        // front-loading the endpoint would take that reserve, move 10 ms
        // back to software instead of drifting further into starvation.
        if(!idle && clock.step()<1. && ahead>nominal && have+padding<ahead+rate/500)
            ahead=std::max(nominal,ahead-rate/100);
        const unsigned need=ahead>padding?ahead-padding:0;
        if(!need)return out;
        // After a real pause the endpoint contains silence and the software
        // reserve has been drained. Restore the original lead before handing
        // off the first new frame. This gap is not a clock-rate discrepancy.
        if(!idle && resume){
            if(have+padding<target()){
                out.priming=true;
                out.count=out.silence=std::min(need,target()-have-padding);
                std::fill_n(dst,out.count,Frame{});
                return out;
            }
            resume=false;
        }
        if(!running){
            if(have<target() && !(idle && have))return out;
            running=true;
        }else if(!padding && !idle){
            out.dry=true;++dryCount;
            ramp=rate/100;
        }
        const unsigned total=unsigned(pipe.raw.written()-start);
        out.low=have<need;
        // A delayed wake is not sustained clock drift. Do not bend the rate
        // in response to a single scheduler excursion or a new track.
        if(!idle && have+padding<rate/25){
            if(++pressureCount==3)clock.pressure();
        }else pressureCount=0;
        if(out.dry && !idle && pressureCount<3)clock.pressure();
        if(!idle && !starved && elapsedUs<24000 && !out.dry && !pressureCount)
            clock.update(total,padding,nominal,std::min(need,rate/50));
        if(out.low && !idle)++partial;
        if(starved && !idle && have<rate/50){
            out.count=out.silence=std::min(need,rate/100);
            std::fill_n(dst,out.count,Frame{});zeroFrames+=out.count;return out;
        }
        if(starved && have){starved=false;ramp=rate/100;out.rejoined=true;}
        unsigned n=std::min(need,have);
        // At nominal allocation the last few taps still matter. A partial
        // write preserves them when the endpoint has at least 10 ms left.
        const auto step=clock.step();
        if(!idle && step<1. && padding>=rate/100 && have>=4 && have-n<4){
            n=have-4;
            if(!out.low)++partial;
            out.low=true;
        }
        // Keep source frames for a future write if there is already enough
        // output queued. Only bridge with silence when audio is truly missing.
        const bool missing=n<need && n+padding<rate/100;
        if(idle && n<need && n+padding<rate/50)resume=true;
        if(missing && !idle && !starved){
            ++emptyCount;starved=true;out.empty=true;
        }
        // Near a boundary there may be no lookahead. Unity-rate reads can
        // always consume the exact last frame. Only interpolate with real taps.
        const bool interpolate=(phase!=0. || step!=1.) &&
            have>=n+4+(step>1.?(n+499)/500:0) && !idle;
        uint64_t pos=start;
        for(unsigned i=0;i<n;++i){
            Frame f=queue.at(pos);
            if(interpolate){
                const auto& d=queue.at(pos+1);const auto& e=queue.at(pos+2);
                for(unsigned c=0;c<2;++c){
                    double a=previous.v[c],b=f.v[c],x=d.v[c],y=e.v[c],t=phase;
                    double v=b+.5*t*(x-a+t*(2*a-5*b+4*x-y+t*(3*(b-x)+y-a)));
                    // Preserve the limiter's local sample bound.
                    double limit=std::max(std::abs(b),std::abs(x));
                    f.v[c]=float(std::clamp(v,-limit,limit));
                }
                phase+=step;
                while(phase>=1.){previous=queue.at(pos++);phase-=1.;}
            }else{previous=f;++pos;}
            if(ramp){
                auto gain=ease(1.-double(ramp)/(rate/100));--ramp;
                for(auto& v:f.v)v=float(v*gain);
            }
            if(missing && !idle && n-i<=rate/250){
                auto gain=ease(double(n-1-i)/std::min(n,rate/250));
                for(auto& v:f.v)v=float(v*gain);
            }
            dst[i]=f;
        }
        queue.consume(pos);
        out.count=n;
        if(missing || (idle && n<need)){
            out.silence=idle?need-n:std::min(need-n,rate/100);
            std::fill_n(dst+n,out.silence,Frame{});out.count+=out.silence;
            if(!idle)zeroFrames+=out.silence;
        }
        return out;
    }
};

// Short inactive intervals do not tear down the streams. A different endpoint,
// process identity or non-target child always cancels the grace period.
struct RouteGrace {
    bool pending=false;
    uint64_t since=0;
    bool hold(bool safe,bool active,uint64_t now){
        if(!safe){pending=false;return false;}
        if(active){pending=false;return true;}
        if(!pending){pending=true;since=now;}
        return now-since<5000;
    }
};
}
