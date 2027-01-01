#pragma once
#include "devices.hpp"
#include "app_policy.hpp"
#include "loopback.hpp"
#include "route.hpp"
#include "shared.hpp"
#include "watch.hpp"
#include "render.hpp"
#include <appmodel.h>
#include <tlhelp32.h>
#include <thread>
#include <xmmintrin.h>

namespace eq {
// Match only a known legacy installation or a previously selected executable.
// Store apps move on update, so use the package family plus executable name.
inline std::string identity(HANDLE h,bool legacySpotify=false) {
    if(!h || GetProcessId(h)==GetCurrentProcessId())return {};
    DWORD session=0,ours=0;
    if(!ProcessIdToSessionId(GetProcessId(h),&session) ||
       !ProcessIdToSessionId(GetCurrentProcessId(),&ours) || session!=ours)return {};
    wchar_t path[32768];DWORD n=32768;
    if(!QueryFullProcessImageNameW(h,0,path,&n))return {};
    std::wstring full(path,n);
    auto file=full.substr(full.find_last_of(L'\\')+1);
    auto exe=lower(file);
    if(exe==L"signaleq.exe" || exe==L"spotify-eq.exe" || exe==L"audiodg.exe" ||
       exe==L"svchost.exe" || exe==L"applicationframehost.exe")return {};
    wchar_t family[256]; UINT32 len=256;
    auto result=GetPackageFamilyName(h,&len,family);
    if(result==ERROR_SUCCESS){
        if(legacySpotify && exe==L"spotify.exe" && lower(family)==L"spotifyab.spotifymusic_zpdnekdrzrea0")return "spotify";
        return utf8(std::wstring(L"pkg:")+family+L"|"+file);
    }
    if(result!=APPMODEL_ERROR_NO_PACKAGE)return {};
    if(legacySpotify && exe==L"spotify.exe"){
        for(auto key:{L"APPDATA",L"LOCALAPPDATA",L"ProgramFiles",L"ProgramFiles(x86)"}) {
            auto root=lower(envPath(key));
            if(!root.empty() && lower(full)==root+L"\\spotify\\spotify.exe")return "spotify";
        }
    }
    return "exe:"+utf8(full);
}
inline bool matches(HANDLE process,const std::string& app){
    return !app.empty() && identity(process,app=="spotify")==app;
}
inline uint64_t birth(HANDLE h){
    FILETIME c,x,k,u;
    if(!GetProcessTimes(h,&c,&x,&k,&u))return 0;
    return (uint64_t(c.dwHighDateTime)<<32)|c.dwLowDateTime;
}
inline Tree snapshot(bool& seen,const std::string& app) {
    auto exe=wide(appName(app));
    Tree tree;
    auto snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    win(snap!=INVALID_HANDLE_VALUE,"Prozessliste");
    Handle holder(snap);
    PROCESSENTRY32W pe{}; pe.dwSize=sizeof(pe);
    win(Process32FirstW(snap,&pe),"Prozesse");
    std::vector<std::pair<Pid,Pid>> others;
    do {
        if(_wcsicmp(pe.szExeFile,exe.c_str())) {
            others.emplace_back(pe.th32ProcessID,pe.th32ParentProcessID);
            continue;
        }
        Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pe.th32ProcessID));
        bool valid=h.value && matches(h,app);
        seen|=valid;
        uint64_t t=valid ? birth(h):0;
        tree[pe.th32ProcessID]={pe.th32ParentProcessID,valid && t!=0,t?t:UINT64_MAX};
    } while(Process32NextW(snap,&pe));
    win(GetLastError()==ERROR_NO_MORE_FILES,"Prozessliste unvollständig");
    for(auto [id,parent]:others)
        if(tree.count(parent)) tree[id]={parent,false,UINT64_MAX};
    return tree;
}
struct Plan {
    Choice choice;
    std::string app,outputName;
    Pid root=0;
    uint64_t created=0;
    unsigned inHz=0,outHz=0;
    std::set<std::wstring> sessions;
    bool same(const Plan& p)const{
        return app==p.app && inHz==p.inHz && outHz==p.outHz && root==p.root && created==p.created &&
            choice.input==p.choice.input && choice.output==p.choice.output &&
            choice.defaults==p.choice.defaults;
    }
};
struct Observed : SessionRoute {
    std::set<std::wstring> sessions;
    Controls controls,idle;
};
struct SessionMoved : std::runtime_error {
    SessionMoved():std::runtime_error("Sitzungsliste während der Prüfung geändert"){}
};
template<class Visit,class Idle>void sessionsOn(IMMDevice* device,Visit visit,Idle idle){
    auto manager=activate<IAudioSessionManager2>(device);
    ComPtr<IAudioSessionEnumerator> items;
    check(manager->GetSessionEnumerator(items.GetAddressOf()),"Sitzungen lesen");
    int n=0;check(items->GetCount(&n),"Sitzungsanzahl");
    for(int i=0;i<n;++i) {
        ComPtr<IAudioSessionControl> base;
        auto item=items->GetSession(i,base.GetAddressOf());
        if(item==E_INVALIDARG || item==HRESULT_FROM_WIN32(ERROR_NOT_FOUND) ||
           (SUCCEEDED(item) && !base))throw SessionMoved{};
        check(item,"Sitzung");
        AudioSessionState state{};
        check(base->GetState(&state),"Sitzungszustand");
        if(state==AudioSessionStateInactive)idle(base);
        if(state!=AudioSessionStateActive)continue;
        ComPtr<IAudioSessionControl2> control;
        check(base.As(&control),"Sitzungstyp");
        DWORD id=0;
        HRESULT hr=control->GetProcessId(&id);
        check(hr,"Sitzungsprozess");
        visit(id,hr==S_OK,control);
    }
}
inline void catalog(std::vector<Option>& devices,std::vector<Option>& apps){
    ComPtr<IMMDeviceEnumerator> enumerator;
    check(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,
        IID_PPV_ARGS(enumerator.GetAddressOf())),"Geräte suchen");
    std::set<std::wstring> standard;
    for(auto role:{eConsole,eMultimedia,eCommunications})standard.insert(Device::current(enumerator.Get(),role));
    devices.clear();apps.clear();
    renderDevices(enumerator.Get(),[&](IMMDevice* device){
        Description d(device);
        devices.push_back({utf8(d.id),utf8(d.title),standard.count(d.id)!=0});
        sessionsOn(device,[&](DWORD id,bool unique,auto&){
            if(!unique || !id)return;
            Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,id));
            auto app=identity(process);
            if(!app.empty() && !lookup(apps,app))apps.push_back({app,appName(app)});
        },[](auto&){});
    });
    for(auto list:{&devices,&apps}){
        std::map<std::string,int> counts;
        for(auto& o:*list)++counts[o.label];
        for(auto& o:*list)if(counts[o.label]>1)o.label+=" · "+o.id;
        std::sort(list->begin(),list->end(),[](auto& a,auto& b){return a.label<b.label;});
    }
}
inline void inspect(IMMDevice* device,const Tree& tree,bool source,Observed& out){
    sessionsOn(device,[&](DWORD id,bool unique,auto& control){
        if(!out.observe(tree,id,source,unique,GetCurrentProcessId()))return;
        LPWSTR name=nullptr;
        check(control->GetSessionInstanceIdentifier(&name),"Sitzungskennung");
        std::unique_ptr<wchar_t,FreeCom> mem(name);
        require(name && *name,"Leere Sitzungskennung");
        out.sessions.insert(name);out.controls.emplace_back(control);
    },[&](auto& session){
        // Only used to lower the level before a new session starts playing.
        // An idle session never counts as evidence for the route.
        ComPtr<IAudioSessionControl2> control;
        DWORD id=0;
        if(!source || FAILED(session.As(&control)) || control->GetProcessId(&id)!=S_OK)return;
        auto process=tree.find(id);
        if(process!=tree.end() && process->second.selected)out.idle.emplace_back(session);
    });
}
inline Plan detect(Shared& shared,Phase& state,std::string& message,Controls& keep,Controls& idle,const Plan* prior,Routing& routing){
    auto selected=shared.selection();
    bool seen=false;
    auto tree=snapshot(seen,selected.app);
    auto none=[&](Phase p,const std::string& msg) {state=p;message=msg;return Plan{};};
    if(!seen)return none(Phase::waiting,"Warte auf Quell-App");
    Plan plan;plan.app=selected.app;
    Device d(wide(selected.input).c_str()),output(wide(selected.output).c_str());
    plan.choice=choose(output,d);
    plan.inHz=d.rate;plan.outHz=output.rate;
    plan.outputName=utf8(Description(output.device.Get()).title);
    Observed audio;
    renderDevices(d.enumerator.Get(),[&](IMMDevice* ep){
        LPWSTR id=nullptr;check(ep->GetId(&id),"Endpunkt-ID");
        std::unique_ptr<wchar_t,FreeCom> release(id);
        inspect(ep,tree,d.id==id,audio);
    });
    unchanged(output,d,plan.choice);
    if(audio.extras & ~routing.reportedSessions){
        journal.note("Additional sessions on source output","SignalEQ Unknown Separate SourceActive",
            {bool(audio.extras&SessionRoute::own),bool(audio.extras&SessionRoute::unidentified),
             bool(audio.extras&SessionRoute::independent),audio.onSource});
        routing.reportedSessions|=audio.extras;
    }
    if(audio.ambiguous)return none(Phase::route,"Audiositzung nicht eindeutig zuordenbar");
    if(!audio.wrong.empty()){
        if(audio.busyForAssignment())
            return none(Phase::route,"Quell-Ausgang belegt · keine neue App-Zuordnung");
        // First close any old pipeline. A policy write never grants capture.
        auto root=stableRoot(tree,audio.pids);
        if(!root)return none(Phase::route,"Keine eindeutige Prozessgruppe");
        if(!prior && selected.assign && !shared.testing && routing.claim(root,tree.at(root).born)){
            auto id=*audio.wrong.begin();
            Handle process(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,id));
            auto valid=[&]{
                return process.value && birth(process)==tree.at(id).born && matches(process,selected.app) &&
                    WaitForSingleObject(process,0)==WAIT_TIMEOUT && !shared.stop && !shared.suspended &&
                    !shared.retry && shared.selection()==selected;
            };
            try{
                require(valid(),"Quell-App gewechselt");
                assignOutput(id,d.id,valid);
                return none(Phase::route,"App-Ausgang zugewiesen · warte auf Bestätigung durch Windows");
            }catch(const std::exception& e){journal.note(e.what());}
        }
        return none(Phase::route,"Quell-App auf anderem Ausgang · App neu starten oder App-Zuordnung in Windows prüfen");
    }
    if(prior && prior->app==selected.app && covers(tree,prior->root,prior->created,audio.pids)){
        plan.root=prior->root;
    }else{
        if(audio.pids.empty())return none(Phase::paused,"Warte auf Wiedergabe");
        plan.root=stableRoot(tree,audio.pids);
        if(!plan.root)return none(Phase::route,"Keine eindeutige Prozessgruppe");
    }
    routing.claim(plan.root,tree.at(plan.root).born);
    plan.created=tree.at(plan.root).born; plan.sessions=audio.sessions;
    keep=std::move(audio.controls);idle=std::move(audio.idle);
    return plan;
}

// One owning thread per client. No COM session/device polling, UI calls,
// disk writes, journal locks or spectrum transforms in the three loops.
class Playback {
    Shared& shared;
    Plan plan;
    Watch watch;
    Permission& permission;
    Handle process,rawReady{event()},processedReady{event()};
    Pipe pipe;
    Metrics metrics;
    std::atomic<bool> quit{false},park{false};
    std::array<std::thread,3> threads;
    std::array<std::string,3> errors;
    RouteGrace grace;
    std::set<std::wstring> monitored;
    Attenuation source;
    std::atomic<bool> lowered{false};
    bool lowering=true;
    unsigned lowerErrors=0;
    uint64_t tripWindow=0,tripBase=0;
    uint64_t reported=0,oldDry=0,oldEmpty=0,oldResume=0,oldFlags=0;
    bool announced=false,wasPaused=false;
    bool allowed()const noexcept{
        return !quit && !shared.stop && shared.armed && !shared.suspended &&
            permission.valid(usecs()) && WaitForSingleObject(process,0)==WAIT_TIMEOUT;
    }
    // A failure leaves the source unchanged and the signal path as in 1.0.
    void keepOriginal(const char* reason){
        lowered=false;lowering=false;
        source.restore();
        journal.note("Source level unchanged, screen sharing may include the original");
        journal.note(reason);
    }
    void lowerSource(const Controls& active,const Controls& idle){
        if(!lowering)return;
        const auto now=usecs(),trips=metrics.sourceTrips.load();
        if(now-tripWindow>10000000){tripWindow=now;tripBase=trips;}
        if(trips-tripBase>=5)return keepOriginal("Source level not confirmed by capture");
        // Idle sessions are optional. They are checked again once they play.
        for(auto& session:idle)try{source.lower({session});}catch(const std::exception&){}
        try{
            const bool changed=source.lower(active);
            // Playing audio was still at its original level. Raise the capture
            // again only after another complete check.
            if(changed && metrics.started){lowered=false;SetEvent(watch.listener->signal);}
            else if(source.size())lowered=true;
        }catch(const std::exception& e){
            // A session may close during the check. The capture thread still
            // rejects audio at its original level until the next attempt.
            if(++lowerErrors>=3)keepOriginal(e.what());
            return;
        }
        lowerErrors=0;
    }
    void guard()const{if(!allowed())throw EndStream{};}
    void halt()noexcept{
        quit=true;
        SetEvent(rawReady);SetEvent(processedReady);SetEvent(watch.listener->signal);
    }
    void join()noexcept{
        halt();for(auto& t:threads)if(t.joinable())t.join();
    }
    void capture(){
        Apartment com;
        Device digital(plan.choice.input.c_str());
        require(digital.rate==pipe.rate,"Eingangsformat gewechselt");
        Staging pending(pipe.rate);
        Makeup makeup(pipe.rate);
        guard();
        Input input(digital,plan.root);
        AudioSchedule task(metrics.capMmc);
        auto last=usecs();
        bool wasIdle=false;
        for(;;){
            auto result=WaitForSingleObject(input.ready(),25);
            win(result!=WAIT_FAILED,"Eingangsereignis");
            guard();
            auto now=usecs();
            bool active=permission.active();
            if(!active || wasIdle){metrics.capture.clearGap();last=now;}
            wasIdle=!active;
            metrics.capture.tick(now,10000);
            auto count=pipe.raw.written();
            pending.expire(now);
            if(active)pending.release(pipe,now);
            input.drain([&](const void* block,unsigned n){
                guard();
                block=makeup.apply(block,n,lowered);
                if(makeup.trips!=metrics.sourceTrips){
                    metrics.sourceTrips=makeup.trips;
                    SetEvent(watch.listener->signal);
                }
                if(permission.active()){
                    pending.release(pipe,now);
                    if(pipe.raw.space()<n){++metrics.overflows;throw std::runtime_error("Eingang überfüllt");}
                    pipe.capture(block,n);
                }else pending.hold(block,n,now);
                ++metrics.packets;last=now;
            });
            if(input.glitches){
                metrics.flagged.fetch_add(input.glitches);
                // A timestamp flag alone does not invalidate finite PCM. Never
                // repeat a previous packet or assume a missing packet was valid.
                input.glitches=input.faultFlags=0;
            }
            metrics.sourceRaised=makeup.active();metrics.sourceFine=makeup.fine;
            metrics.held=pending.size();metrics.droppedUnverified=pending.dropped;
            if(pipe.raw.written()!=count)SetEvent(rawReady);
            // A valid but temporarily quiet session can stop sending packets
            // altogether. The next packet wakes DSP without a new activation.
            metrics.noPackets=active && now-last>=250000?now-last:0;
            metrics.capture.end();
        }
    }
    void processAudio(){
        _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
        Config cfg=shared.settings.latest();
        Processor filter(pipe.rate,cfg);
        AudioSchedule task(metrics.dspMmc);
        for(;;){
            win(WaitForSingleObject(rawReady,40)!=WAIT_FAILED,"DSP-Ereignis");
            guard();
            if(!pipe.raw.size()){if(!permission.active())metrics.dsp.clearGap();continue;}
            metrics.dsp.tick(usecs(),10000);
            while(pipe.raw.size()){
                guard();
                if(shared.settings.take(cfg))filter.target(cfg);
                if(!pipe.process(filter)){++metrics.overflows;throw std::runtime_error("Ausgang überfüllt");}
                if(filter.inputPeak>1.e-7)metrics.lastLoud=usecs();
                if(filter.overload && shared.visible)shared.overload=true;
                SetEvent(processedReady);
            }
            metrics.dsp.end();
        }
    }
    void render(){
        Apartment com;
        Device rear(plan.choice.output.c_str());
        require(rear.rate==plan.outHz,"Ausgangsformat gewechselt");
        Output output(rear,pipe.rate);
        RenderWorker worker(shared,pipe,metrics,output.size());
        AudioSchedule task(metrics.renderMmc);
        for(;;){
            auto result=WaitForSingleObject(worker.live()?output.ready():processedReady,worker.live()?12:40);
            win(result!=WAIT_FAILED,"Render-Ereignis");
            const bool idle=!permission.active() || metrics.noPackets.load()!=0;
            worker.service(output,idle,park,[&]{return allowed();});
        }
    }
    void run(unsigned index,void(Playback::*job)()) noexcept{
        try{(this->*job)();}
        catch(const EndStream&){
            if(!quit && !permission.revoked && !permission.valid(usecs()))
                errors[index]="Zeitlimit der Routenprüfung";
        }
        catch(const std::exception& e){errors[index]=e.what();}
        catch(...){errors[index]="Audioverarbeitung fehlgeschlagen";}
        if(!errors[index].empty()){
            uint64_t expected=0;
            metrics.failedUs.compare_exchange_strong(expected,usecs());
        }
        halt();
    }
public:
    Playback(Shared& data,const Plan& expected,const Controls& owners,const Controls& idle)
        :shared(data),plan(expected),watch(plan.choice),permission(watch.listener->permission),
         process(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,plan.root)),pipe(plan.inHz){
        require(process.value && birth(process)==plan.created && matches(process,plan.app),"Quellprozess gewechselt");
        require(!owners.empty(),"Keine aktive App-Sitzung");
        auto version=permission.ticket();
        watch.replace(owners);monitored=plan.sessions;
        Device d(plan.choice.input.c_str()),rear(plan.choice.output.c_str());
        watch.observe(d.device.Get());watch.observe(rear.device.Get());
        unchanged(rear,d,plan.choice);
        {
            // These are the exact rates checked again when opening both clients.
            // Nothing is shown as live until playback starts and PCM is observed.
            std::lock_guard<std::mutex> lock(shared.guard);
            require(shared.route.app==plan.app && wide(shared.route.input)==plan.choice.input &&
                    wide(shared.route.output)==plan.choice.output,"Geräteauswahl geändert");
            shared.status.output=plan.outputName;
            shared.status.rate=plan.inHz;shared.status.outHz=plan.outHz;
        }
        lowerSource(owners,idle);
        permission.confirm(version,true,usecs());
        try{
            threads[0]=std::thread(&Playback::run,this,0,&Playback::capture);
            threads[1]=std::thread(&Playback::run,this,1,&Playback::processAudio);
            threads[2]=std::thread(&Playback::run,this,2,&Playback::render);
        }catch(...){join();throw;}
    }
    const Plan& current()const{return plan;}
    uint64_t ticket()const{return permission.ticket();}
    void holdForScan(){permission.changed();}
    bool done()const{return quit || permission.revoked.load();}
    uint64_t failureTime()const{return metrics.failedUs.load();}
    std::string finish(){
        join();
        for(auto& text:errors)if(!text.empty())return text;
        return {};
    }
    void wait(){
        if(!quit)WaitForSingleObject(watch.listener->signal,park?200:permission.active()?160:85);
    }
    void refresh(const Plan& next,const Controls& sessions,const Controls& idle,uint64_t version,uint64_t begin){
        auto t=usecs();
        metrics.checks.tick(begin,park?200000:permission.active()?160000:85000);
        const bool active=!sessions.empty();
        if(active && next.sessions!=monitored){
            watch.replace(sessions);
            monitored=next.sessions;
            journal.note("New app session in verified process tree");
        }
        lowerSource(sessions,idle);
        permission.confirm(version,active,t);
        bool paused=!permission.active() || metrics.noPackets.load()!=0;
        park=!grace.hold(true,!paused,t/1000);
        if(paused!=wasPaused){
            journal.note(paused?"Session paused, draining buffer":"Session resumed");
            wasPaused=paused;
        }
        metrics.checks.end();
    }
    void report(bool final,uint64_t& failedAt){
        auto t=usecs();
        auto started=metrics.started.load();
        if(started && !announced){
            announced=true;
            journal.note("Playback started","Source_Hz Target_Hz Buffer_Frames MMCSS_Capture MMCSS_DSP MMCSS_Render",
                {plan.inHz,plan.outHz,metrics.renderCapacity,metrics.capMmc,metrics.dspMmc,metrics.renderMmc});
            if(failedAt && started>=failedAt){
                journal.note("Full restart","Duration_us",{started-failedAt});
                failedAt=0;
            }
        }
        if(!final){
            if(wasPaused)shared.publish(Phase::paused,"Wiedergabe pausiert");
            else if(started){
                auto last=metrics.lastLoud.load();
                bool live=Status::recent(t,last);
                shared.publish(live?Phase::running:Phase::quiet,
                    live?"Signal aktiv":"Kein Eingangssignal",last);
            }
        }
        if(final || (started && (t-reported>=30000000 || oldDry!=metrics.renderDry ||
            oldEmpty!=metrics.inputDry || oldResume!=metrics.rejoins || oldFlags!=metrics.flagged))){
            if(final)journal.note("Stream stopped");
            metrics.report(journal,pipe.raw.size(),pipe.ready.size());
            reported=t;oldDry=metrics.renderDry;oldEmpty=metrics.inputDry;
            oldResume=metrics.rejoins;oldFlags=metrics.flagged;
        }
    }
    ~Playback(){join();source.restore();}
};

inline void audioLoop(Shared& shared){
    try{
        Apartment com;
        std::unique_ptr<Playback> pipeline;
        uint64_t lastError=0,nextRetry=0,failedAt=0,restarts=0;
        unsigned failures=0;
        Routing routing;
        auto close=[&]{
            if(!pipeline)return std::string{};
            auto message=pipeline->finish();
            pipeline->report(true,failedAt);
            if(!message.empty() && !failedAt)failedAt=pipeline->failureTime();
            pipeline.reset();
            // Windows may have moved the lowered session to another output.
            restoreLeftovers();
            return message;
        };
        restoreLeftovers();
        while(!shared.stop){
            if(shared.retry.exchange(false)){
                close();failures=0;nextRetry=failedAt=0;routing={};
            }
            int delay=1000;
            try{
                Phase phase=Phase::disarmed;
                std::string message="Quell-App und Ausgänge in den Einstellungen wählen";
                Controls sessions,idle;
                Plan plan;
                auto begin=usecs();
                auto version=pipeline?pipeline->ticket():0;
                if(shared.armed && !shared.suspended){
                    auto scan=[&]{return detect(shared,phase,message,sessions,idle,pipeline?&pipeline->current():nullptr,routing);};
                    try{plan=scan();}
                    catch(const SessionMoved&){
                        // A track may end between GetCount and GetSession.
                        // Gate new packets and retry exactly once, with a
                        // fresh process snapshot and a full endpoint scan.
                        if(pipeline){pipeline->holdForScan();version=pipeline->ticket();}
                        journal.note("Session list changed, checking again");
                        plan=scan();
                    }catch(const std::runtime_error& e){
                        // Missing devices must recover without a manual retry.
                        phase=Phase::route;message=std::string("Geräte prüfen · ")+e.what();
                    }
                }
                if(shared.retry || shared.stop)continue;
                if(pipeline && !pipeline->current().same(plan)){
                    journal.note("Process, output or format changed");
                    close();failures=0;nextRetry=failedAt=0;
                }
                if(pipeline && pipeline->done()){
                    auto error=close();
                    if(!error.empty())throw std::runtime_error(error);
                    if(sessions.empty())plan.root=0;
                }
                if(!plan.root){
                    failures=0;nextRetry=failedAt=0;
                    shared.publish(phase,message);
                    if(phase==Phase::route)restoreLeftovers();
                    if(phase==Phase::paused)delay=180;
                }else if(pipeline){
                    pipeline->refresh(plan,sessions,idle,version,begin);
                    pipeline->report(false,failedAt);
                }else if(failures<3 && usecs()>=nextRetry && !sessions.empty()){
                    shared.publish(Phase::starting,"Eingangssignal wird geprüft");
                    pipeline=std::make_unique<Playback>(shared,plan,sessions,idle);
                    if(failedAt)journal.note("Restart","Count",{++restarts});
                }else if(failures<3)delay=100;
            }catch(const std::exception& e){
                close();
                auto t=usecs();
                if(!failedAt)failedAt=t;
                failures=t-lastError>30000000?1:std::min(failures+1,3u);
                lastError=t;nextRetry=t+(failures==1?300000:900000);
                delay=failures<3?100:1000;
                shared.publish(Phase::fault,std::string(e.what())+(failures>=3?" · Neu prüfen":""));
            }
            if(pipeline)pipeline->wait();
            else shared.wait((!shared.armed || shared.suspended)?0:delay);
        }
        close();
    }catch(const std::exception& e){shared.publish(Phase::fault,e.what());}
}
} // namespace eq
