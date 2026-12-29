#pragma once
#include "shared.hpp"
#include "gate.hpp"
#include <optional>

namespace eq {
struct EndStream {};

// Render owns this object. Tests use the identical startup, pause, recovery,
// route-guard and visualization path, substituting only the device methods.
class RenderWorker {
    Shared& shared;
    Pipe& pipe;
    Metrics& metrics;
    const unsigned capacity;
    std::vector<Frame> buffer;
    std::optional<Playout> player;
    uint64_t last=0,submittedFrames=0;
    Recovery recovery;
    PauseTail tail;
    bool started=false;
public:
    RenderWorker(Shared& editor,Pipe& p,Metrics& m,unsigned frames)
        :shared(editor),pipe(p),metrics(m),capacity(frames),buffer(capacity),recovery(metrics){
        metrics.renderCapacity=capacity;
        player.emplace(pipe,capacity);
        metrics.target=player->target();
    }
    bool live()const{return started;}
    template<class Client,class Guard,class Clock=decltype(&usecs)>
    void service(Client& output,bool idle,bool park,Guard allowed,Clock nowUs=usecs){
        if(!allowed())throw EndStream{};
        if(idle){recovery.pause(nowUs());metrics.rates.reset();}
        if(idle && park && !pipe.ready.size() && !pipe.raw.size()){
            if(started && output.padding()==0){
                output.park();started=false;last=0;submittedFrames=0;player.emplace(pipe,capacity);
                metrics.render.clearGap();++metrics.standbys;
            }
            return;
        }
        if(!started && !pipe.ready.size())return;
        uint64_t now=nowUs();
        metrics.render.tick(now,10000);
        const unsigned padding=output.padding();
        metrics.padding=padding;
        const auto interval=last?now-last:0;
        const unsigned raw=pipe.raw.size(),ready=pipe.ready.size();
        const auto received=pipe.raw.written();
        if(started && !idle)metrics.before(raw,ready,padding);
        auto batch=player->fill(buffer.data(),padding,idle,interval);
        tail.limit(batch,idle,now,pipe.rate,padding);
        last=now;
        metrics.depth(pipe.ready.size());
        metrics.target=player->target();metrics.ahead=player->deviceTarget();
        metrics.ppm=player->correction();
        if(batch.low && !idle)++metrics.partial;
        if(batch.dry)++metrics.renderDry;
        if(batch.empty)++metrics.inputDry;
        if(!idle && !batch.priming)metrics.zero.fetch_add(batch.silence);
        if(batch.dry || batch.empty)recovery.begin(now,raw,ready,padding,interval);
        if(batch.dry || batch.empty || batch.silence || player->waiting())metrics.rates.reset();
        else if(started && !idle)metrics.rates.sample(now,received,submittedFrames,padding,metrics.flagged);
        if(batch.count){
            if(!allowed())throw EndStream{};
            output.submit(buffer.data(),batch.count,allowed);
            submittedFrames+=batch.count;
            if(!started){
                output.start();started=true;
                metrics.started=nowUs();
            }
            auto submitted=nowUs();
            metrics.lastOutput=submitted;
            recovery.submitted(submitted,batch.count-batch.silence,batch.silence,player->waiting());
            // GUI may be arbitrarily slow. A full visualization ring
            // drops display data only, never back-pressures rendering.
            if(shared.visible && shared.visual.space()>=batch.count)
                shared.visual.produce(batch.count,[&](unsigned i){return buffer[i];});
        }
        metrics.render.end(nowUs());
    }
};
}
