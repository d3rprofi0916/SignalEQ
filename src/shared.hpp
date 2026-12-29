#pragma once
#include "selection.hpp"
#include "metrics.hpp"
#include "transport.hpp"
#include <atomic>
#include <condition_variable>
#include <chrono>
#include <mutex>

namespace eq {
enum class Phase { waiting, paused, route, starting, running, quiet, fault, disarmed };
struct Status {
    Phase phase=Phase::waiting;
    std::string message="Warte auf Quell-App";
    std::string output;
    unsigned rate=192000,outHz=0;
    uint64_t lastSignal=0;
    static bool recent(uint64_t now,uint64_t last){
        return last && (now<=last || now-last<350000);
    }
    bool live(uint64_t now)const{return phase==Phase::running && outHz && recent(now,lastSignal);}
    unsigned pcmBitsPerSecond()const{return rate*sizeof(Frame)*8;}
};
constexpr int fftSize=16384;
struct Levels{
    float l=0,r=0;
    bool overload=false;
    std::array<float,fftSize> samples{};
    unsigned index=0;
};
// Triple buffer: the editor owns one slot, DSP owns one and the third
// transfers ownership. No waiting even when presets change continuously.
class SettingsMailbox {
    Config slots[3]{};
    unsigned producer=0,consumer=1;
    std::atomic<unsigned> middle{2};
public:
    void publish(const Config& next){
        slots[producer]=next;
        producer=middle.exchange(producer|4,std::memory_order_acq_rel)&3;
    }
    bool take(Config& current){
        if(!(middle.load(std::memory_order_acquire)&4))return false;
        consumer=middle.exchange(consumer,std::memory_order_acq_rel)&3;
        current=slots[consumer];return true;
    }
    const Config& latest(){
        Config discard;
        take(discard);
        return slots[consumer];
    }
};
struct Shared {
    std::mutex guard;
    Status status;
    Selection route;
    bool testing=false;
    Selection selection(){
        std::lock_guard<std::mutex> lock(guard);
        return route;
    }
    void select(const Selection& next){
        std::lock_guard<std::mutex> lock(guard);
        route=next;armed=next.enabled;status=Status{};
    }
    SettingsMailbox settings;
    FrameRing visual{65536};
    std::atomic<bool> overload{false};
    std::atomic<bool> stop{false},suspended{false},visible{false},armed{false},spectrum{true},retry{false};

    std::condition_variable wake;
    std::mutex sleeper;
    void interrupt(bool shutdown=false){
        {
            std::lock_guard<std::mutex> lock(sleeper);
            if(shutdown)stop=true;else retry=true;
        }
        wake.notify_one();
    }
    void wait(int ms){
        std::unique_lock<std::mutex> lock(sleeper);
        auto changed=[&]{return stop.load() || retry.load();};
        if(!ms)wake.wait(lock,changed);
        else wake.wait_for(lock,std::chrono::milliseconds(ms),changed);
    }
    void configure(const Book& b){
        settings.publish(b.sound());spectrum=b.analyzer;
    }
    void publish(Phase phase,std::string text,uint64_t lastSignal=0){
        std::lock_guard<std::mutex> lock(guard);
        if(status.phase!=phase || status.message!=text)journal.note(text.c_str());
        status.lastSignal=lastSignal;status.phase=phase;status.message=std::move(text);
    }
    Status read(Levels* dest=nullptr) {
        Status snapshot;
        {std::lock_guard<std::mutex> lock(guard);snapshot=status;}
        if(snapshot.phase==Phase::running && !snapshot.live(usecs())){
            snapshot.phase=Phase::quiet;snapshot.message="Kein Eingangssignal";
        }
        if(dest){
            auto pos=visual.read(),end=visual.written();
            dest->l=dest->r=0;
            dest->overload=overload.exchange(false);
            if(snapshot.phase!=Phase::running && snapshot.phase!=Phase::quiet)*dest={};
            else for(;pos<end;++pos){
                auto f=visual.at(pos);
                dest->l=std::max(dest->l,std::abs(f.v[0]));
                dest->r=std::max(dest->r,std::abs(f.v[1]));
                if(spectrum.load(std::memory_order_relaxed)){
                    dest->samples[dest->index]=.5f*(f.v[0]+f.v[1]);
                    dest->index=(dest->index+1)%fftSize;
                }
            }
            visual.consume(end);
        }
        return snapshot;
    }
};
inline std::vector<float> spectrum(const Levels& l) {
    using C=std::complex<double>;
    std::vector<C> data(fftSize);
    for(int i=0,j=0;i<fftSize;++i) {
        data[j]=l.samples[(l.index+i)%fftSize]*(.5-.5*std::cos(2*pi*i/fftSize));
        int bit=fftSize>>1;
        while(bit && (j&bit)) {j^=bit;bit>>=1;} j^=bit;
    }
    for(int len=2;len<=fftSize;len*=2) {
        auto step=std::polar(1.,-2*pi/len);
        for(int i=0;i<fftSize;i+=len) {
            C w=1;
            for(int j=0;j<len/2;++j) {
                auto p=data[i+j], q=data[i+j+len/2]*w;
                data[i+j]=p+q;data[i+j+len/2]=p-q; w*=step;
            }
        }
    }
    std::vector<float> out(fftSize/2);
    for(int i=0;i<fftSize/2;++i)out[i]=float(db(std::abs(data[i])*4/fftSize));
    return out;
}
} // namespace eq
