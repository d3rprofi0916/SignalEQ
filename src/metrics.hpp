#pragma once
#include "journal.hpp"
#include <cmath>
#include <cstdint>
namespace eq {
using Counter=std::atomic<uint64_t>;
inline uint64_t usecs() noexcept {
    return std::chrono::duration_cast<std::chrono::microseconds>(Mono::now().time_since_epoch()).count();
}
inline void maximum(Counter& c,uint64_t v) noexcept {
    // All metrics have one producer. The supervisor only observes them.
    if(v>c.load(std::memory_order_relaxed))c.store(v,std::memory_order_relaxed);
}
struct Timing {
    uint64_t last=0;
    Counter interval{0},work{0},late{0},loops{0};
    void tick(uint64_t t,uint64_t expected){
        if(last){
            auto diff=t-last;
            maximum(interval,diff);
            if(diff>expected)maximum(late,diff-expected);
        }
        last=t;++loops;
    }
    void end(uint64_t now=usecs()){maximum(work,now-last);}
    void clearGap(){last=0;}
};
// A single producer (render) records the first observation of each outage
// and its completion. Only the supervisor formats messages for the journal.
// A blocked writer can never hold up a buffer submission.
struct Incident {
    enum Stage { fault, submitted, interrupted } stage=fault;
    uint64_t number=0,afterStart=0,raw=0,ready=0,padding=0,interval=0;
    uint64_t output=0,zeros=0,duration=0;
};
class Incidents {
    std::array<Incident,64> events{};
    Counter head{0},tail{0},lost{0};
public:
    void post(Incident e)noexcept{
        auto h=head.load(std::memory_order_relaxed);
        if(h-tail.load(std::memory_order_acquire)>=events.size()){++lost;return;}
        events[h%events.size()]=e;head.store(h+1,std::memory_order_release);
    }
    void drain(Journal& log)noexcept{
        auto t=tail.load(std::memory_order_relaxed),end=head.load(std::memory_order_acquire);
        for(;t<end;++t){
            const auto& e=events[t%events.size()];
            if(e.stage==Incident::fault)
                log.note("Before underrun","ID Since_start_us Raw Ready Render Gap_us",
                         {e.number,e.afterStart,e.raw,e.ready,e.padding,e.interval});
            else log.note(e.stage==Incident::submitted?"Audio resubmitted":"Recovery ended on pause",
                          "ID Duration_us Audio_Frames Silent_Frames",{e.number,e.duration,e.output,e.zeros});
        }
        tail.store(t,std::memory_order_release);
        if(auto n=lost.exchange(0))log.note("Dropped incident reports","Count",{n});
    }
};
// In client-rate frames, compare process-loopback delivery to the progress
// of the render device. Do not mistake adaptive resampling or padding changes
// for clock skew. Packet and scheduling jitter still bound the precision.
class RateSurvey {
    uint64_t baseIn=0,baseOut=0,since=0,next=0,flags=0;
    Counter span{0},captured{0},played{0};
    std::atomic<int> estimate{0};
public:
    void reset(){since=0;span=0;}
    void sample(uint64_t now,uint64_t received,uint64_t submitted,unsigned padding,uint64_t glitches){
        if(submitted<padding){reset();return;}
        const uint64_t progress=submitted-padding;
        if(!since || flags!=glitches || received<baseIn || progress<baseOut){
            flags=glitches;since=now;baseIn=received;baseOut=progress;
            next=now+60000000;span=0;return;
        }
        if(now<next)return;
        const auto src=received-baseIn,dst=progress-baseOut;
        if(!dst){reset();return;}
        estimate=int(std::clamp(std::round(1.e6*(double(src)-double(dst))/double(dst)),-1.e6,1.e6));
        captured=src;played=dst;span=(now-since)/1000;
        next=now+30000000;
    }
    int ppm()const{return estimate.load();}
    uint64_t duration()const{return span.load();}
    void report(Journal& log)const{
        const auto ms=duration();
        if(!ms)return;
        const auto v=ppm();
        log.note("Rate comparison","Duration_ms Input_Frames Consumed_Frames Difference_plus_ppm Difference_minus_ppm",
                 {ms,captured,played,unsigned(std::max(0,v)),unsigned(std::max(0,-v))});
    }
};
struct Metrics {
    Timing capture,dsp,render,checks;
    Incidents incidents;
    RateSurvey rates;
    Counter noPackets{0},failedUs{0},lastOutput{0};
    Counter packets{0},flagged{0},zero{0},renderDry{0},inputDry{0},partial{0},overflows{0};
    Counter renderCapacity{0},ahead{0},padding{0},queueMin{UINT64_MAX},queueMax{0},target{0};
    Counter rawMax{0},readyMax{0},padMin{UINT64_MAX},padMax{0};
    Counter started{0},lastLoud{0},standbys{0},rejoins{0},recoveryLast{0},recoveryMax{0},recovering{0};
    Counter held{0},droppedUnverified{0},capMmc{0},dspMmc{0},renderMmc{0};
    Counter sourceRaised{0},sourceTrips{0},sourceFine{0};
    std::atomic<int> ppm{0};
    void recovered(uint64_t from,uint64_t until){
        auto duration=until-from;recoveryLast=duration;
        maximum(recoveryMax,duration);recovering=0;++rejoins;
    }
    void depth(unsigned frames){
        maximum(queueMax,frames);
        if(frames<queueMin.load(std::memory_order_relaxed))queueMin=frames;
    }
    void before(unsigned raw,unsigned ready,unsigned used){
        maximum(rawMax,raw);maximum(readyMax,ready);maximum(padMax,used);
        if(used<padMin.load(std::memory_order_relaxed))padMin=used;
    }
    void report(Journal& log,unsigned raw,unsigned ready){
        incidents.drain(log);
        log.note("Buffer","Raw Ready Min Max Render Capacity Device_target Total_target",
            {raw,ready,queueMin==UINT64_MAX?0:queueMin.load(),queueMax,padding,renderCapacity,ahead,target});
        log.note("Before refill","Raw_max Ready_max Render_min Render_max",
            {rawMax,readyMax,padMin==UINT64_MAX?0:padMin.load(),padMax});
        auto drift=ppm.load();
        log.note("Clock","Correction_plus_ppm Correction_minus_ppm Packets Flagged_packets Pending Dropped_unverified",
            {unsigned(std::max(0,drift)),unsigned(std::max(0,-drift)),packets,flagged,held,droppedUnverified});
        rates.report(log);
        log.note("Underruns","Render Input Partial_blocks Silent_Frames Overflows Standby",
            {renderDry,inputDry,partial,zero,overflows,standbys});
        log.note("Recovery","Local Last_us Maximum_us Pending",
            {rejoins,recoveryLast,recoveryMax,recovering});
        log.note("Source level","Lowered_and_raised Unconfirmed Finer_than_24_bit",{sourceRaised,sourceTrips,sourceFine});
        auto written=lastOutput.load();
        log.note("Source","Packet_gap_us Since_output_us",{noPackets,written?usecs()-written:0});
        log.note("Max_Gap_us","Capture DSP Render Check",
            {capture.interval,dsp.interval,render.interval,checks.interval});
        log.note("Max_work_us","Capture DSP Render Check",
            {capture.work,dsp.work,render.work,checks.work});
        log.note("Max_delay_us","Capture DSP Render Check",
            {capture.late,dsp.late,render.late,checks.late});
    }
};
class Recovery {
    Metrics& metrics;
    uint64_t since=0;
    Incident event{};
public:
    explicit Recovery(Metrics& m):metrics(m){}
    void begin(uint64_t now,unsigned raw,unsigned ready,unsigned used,uint64_t interval){
        if(since)return;
        since=now;metrics.recovering=1;
        uint64_t start=metrics.started;
        event={Incident::fault,event.number+1,now>=start?now-start:0,raw,ready,used,interval};
        metrics.incidents.post(event);
    }
    void pause(uint64_t now){
        if(!since)return;
        event.stage=Incident::interrupted;event.duration=now-since;
        metrics.incidents.post(event);since=0;metrics.recovering=0;
    }
    void submitted(uint64_t now,unsigned audio,unsigned silence,bool waiting){
        if(!since)return;
        event.zeros+=silence;
        if(!audio || waiting)return;
        event.stage=Incident::submitted;event.duration=now-since;event.output=audio;
        metrics.incidents.post(event);
        metrics.recovered(since,now);since=0;
    }
};
}
