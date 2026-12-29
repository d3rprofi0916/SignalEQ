// Feed the live processor the same test tones used by the physical experiment.
// The reference meter uses projections and an independent analog gain formula.
#include "dsp.hpp"
#include "prototype/src/measurement.hpp"
#include <cstdio>
#include <cassert>
int main(){
    for(unsigned rate:{44100,48000,96000,192000}){
        lab::Generator source(rate,true),witness(rate,false);
        eq::Config settings;
        settings.shape.count=2;
        settings.shape.band[0]={eq::Peak,1000,-12,2,true};
        settings.shape.band[1]={eq::Notch,3500,0,4,true};
        eq::Processor live(rate,settings);
        lab::Meter a(rate),b(rate),d(rate),ref(rate),test(rate),empty(rate);
        lab::Frame zero{};
        for(unsigned n=0;n<2*rate;++n){
            auto x=source.next(),y=witness.next();
            auto out=live.process({{x.v[0],x.v[1]}});
            if(n<rate)continue;
            auto sum=y,filtered=y;
            for(unsigned c=0;c<2;++c){
                sum.v[c]+=x.v[c];
                filtered.v[c]+=out.v[c];
            }
            a.add(x);b.add(y);d.add(x);empty.add(zero);
            ref.add(sum);test.add(filtered);
        }
        lab::Result orig{a.result(),empty.result(),ref.result()};
        lab::Result separated{a.result(),d.result(),b.result()};
        lab::Result mix{a.result(),d.result(),test.result()};
        lab::evaluate(lab::Phase::baseline,orig,orig,rate);
        lab::evaluate(lab::Phase::diverted,separated,orig,rate);
        lab::evaluate(lab::Phase::filtered,mix,orig,rate);
        // Verify that the detector actually rejects a dry signal.
        auto wrong=mix;wrong.rear=orig.rear;
        bool failed=false;
        try{lab::evaluate(lab::Phase::filtered,wrong,orig,rate);}catch(...){failed=true;}
        assert(failed);
        auto& m=mix.rear.ch[0];
        std::printf("%u Hz offline L: A250 %.3f, A1000 %.3f, pilot %.3f, B1700 %.3f dBFS\n",
            rate,m.level[0].mean(),m.level[1].mean(),m.level[2].hi,m.level[3].mean());
    }
}
