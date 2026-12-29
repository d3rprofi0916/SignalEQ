#include "shared.hpp"
#include "route.hpp"
#include <cassert>
#include <cstdio>
using namespace eq;
template<class F> void reject(F attempt){
    try{attempt();assert(false);}catch(const std::runtime_error&){}
}
int main(){
    auto old=Selection::parse(R"(Route1 1 "phones" "free")");
    assert(old.app=="spotify" && old.input=="free" && old.output=="phones" && old.enabled && !old.assign);
    assert(Selection::parse(R"(Route1 0 "" "")").app.empty());
    assert(Selection::parse(Selection{}.save()).app.empty());
    assert(appName(old.app)=="Spotify.exe");
    reject([]{Selection::parse(R"(Route2 1 "phones" "free" "" 1)");});
    assert(Selection::parse(old.save())==old);
    reject([]{Selection::parse(R"(Route1 1 "phones" "phones")");});
    reject([]{Selection::parse(R"(Route2 1 "phones" "free" "app")");});
    auto next=old;
    for(auto id:{"pkg:Test|Spotify.exe","exe:C:\\Spotify\\Spotify.exe","pkg:Test|AppleMusic.exe","exe:C:\\Apps\\TIDAL.exe","exe:C:\\Müsik\\Amazon Music.exe"}){
        next.app=id;next.assign=true;
        assert(Selection::parse(next.save())==next);
        auto name=appName(id);
        assert(name.find(".exe")!=std::string::npos && name.find_first_of("\\|:")==name.npos);
        if(name.find("Spotify")!=name.npos)assert(name=="Spotify.exe");
    }
    std::vector<Option> devices={{"phones","USB",true},{"free","USB"},{"other","Line"}};
    validateDevices(next,devices);
    std::swap(devices[0],devices[2]);validateDevices(next,devices);
    next.output="other";validateDevices(next,devices);
    next.input="phones";reject([&]{validateDevices(next,devices);});
    next.input="other";reject([&]{validateDevices(next,devices);});
    next.input="missing";reject([&]{validateDevices(next,devices);});
    next.input="free";
    Shared shared;shared.select(old);
    shared.status.outHz=48000;
    auto now=usecs();shared.publish(Phase::running,"active",now);
    auto live=shared.read();
    assert(live.live(now+10000) && !live.live(now+350000) && live.pcmBitsPerSecond()==12288000);
    live.rate=44100;assert(live.pcmBitsPerSecond()==2822400);
    shared.publish(Phase::paused,"paused");assert(!shared.read().live(110000));
    shared.select(next);assert(shared.selection()==next && !shared.read().outHz);
    Tree t={{1,{0,true,100}},{2,{1,true,150}},{3,{0,false,120}}};
    constexpr Pid self=99;
    // The old check failed at the first scan after enabling loopback. Model repeated
    // starts with an extra active session appearing in either enumeration order.
    for(int attempt=0;attempt<7;++attempt){
        for(Pid other:{self,0u,3u}){
            SessionRoute scan;
            if(attempt%2)assert(scan.observe(t,2,true,true,self));
            assert(!scan.observe(t,other,true,true,self));
            if(!(attempt%2))assert(scan.observe(t,2,true,true,self));
            assert(!scan.busyForAssignment() && !scan.ambiguous && scan.wrong.empty());
            assert(scan.pids==std::set<Pid>{2} && stableRoot(t,scan.pids)==1 && covers(t,1,100,scan.pids));
        }
    }
    SessionRoute r;
    assert(!r.observe(t,3,false,true,self) && !r.extras && r.pids.empty() && r.wrong.empty());
    assert(!r.observe(t,self,true,true,self) && r.extras==SessionRoute::own);
    assert(!r.observe(t,0,true,true,self) && (r.extras&SessionRoute::unidentified));
    assert(!r.observe(t,3,true,false,self) && !r.busyForAssignment());
    assert(r.pids.empty() && !stableRoot(t,r.pids));
    assert(!r.observe(t,3,true,true,self) && r.busyForAssignment());
    assert(!r.observe(t,2,false,true,self) && r.wrong.count(2) && r.busyForAssignment());
    assert(!r.observe(t,2,true,false,self) && r.ambiguous);
    assert(!r.onSource);
    r={};
    assert(r.observe(t,2,true,true,self) && !r.observe(t,2,false,true,self) && r.wrong.count(2));
    assert(!r.observe(t,3,true,true,self) && r.busyForAssignment());
    assert(!r.observe(t,2,true,false,self) && r.ambiguous);
    Routing policy;assert(policy.claim(1,100) && !policy.claim(1,100));
    t[1].born=300;t[2].born=350;
    assert(!covers(t,1,100,r.pids) && covers(t,1,300,r.pids) && policy.claim(1,300));
    t[3]={2,false,400};assert(!stableRoot(t,r.pids));
    // Termination followed by a new process tree and a replacement renderer.
    t.clear();assert(!covers(t,1,300,{}) && !stableRoot(t,{}));
    t={{11,{0,true,500}},{12,{11,true,510}},{13,{11,true,520}}};
    assert(!covers(t,1,300,{12}) && stableRoot(t,{12})==11 && policy.claim(11,500));
    assert(covers(t,11,500,{13}) && !policy.claim(11,500));
    std::puts("Selection OK: migration, device switches, formats, app restart, other applications and mixed trees");
}
