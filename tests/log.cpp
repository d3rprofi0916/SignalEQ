#include "metrics.hpp"
#include <cassert>
#include <iostream>

using namespace eq;
static std::string read(const fs::path& file){
    std::ifstream in(file,std::ios::binary);
    assert(in.good());
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
int main(){
    for(auto selected:{Language::german,Language::english}){
        language=selected;
        auto folder=fs::path("Test-Logs")/std::to_string(ticksMs())/languageCode(selected);
        Journal log;
        log.start(folder);
        log.note("Warte auf Quell-App");
        log.note("Geräte prüfen · Geräte-ID (HRESULT 0x80004005) · Neu prüfen");
        log.note("Signal aktiv");
        Metrics{}.report(log,2,3);
        log.finish();
        auto contents=read(folder/"Diagnose.log");
        for(auto expected:{"=== SignalEQ " SIGNALEQ_VERSION " | local time | Start ===","Waiting for the source app","Check devices · Device ID (HRESULT 0x80004005) · Retry",
                           "Signal active","Buffer Raw=2 Ready=3","Underruns Render=0 Input=0"})
            assert(contents.find(expected)!=contents.npos);
        for(auto german:{"Warte auf","Geräte","prüfen","aktiv","Puffer","Eingang"})
            assert(contents.find(german)==contents.npos);
        assert(displayMessage("Signal aktiv")==(selected==Language::english?"Signal active":"Signal aktiv"));
        assert(displayMessage("Zeile 12: Hz fehlt")==(selected==Language::english?"Line 12: Missing Hz":"Zeile 12: Hz fehlt"));
    }
    auto dir=fs::path("Test-Umlaute-Ä")/std::to_string(ticksMs());
    assert(!fs::exists(dir));
    auto name=dir/"Diagnose.log";
    Journal j;
    j.start(dir);
    Metrics m;
    m.capture.tick(20000,10000);m.capture.tick(40000,10000);
    m.render.tick(100000,10000);m.render.tick(137000,10000);
    m.checks.work=43000;
    m.renderDry=1;m.inputDry=2;m.depth(4);m.depth(9600);m.depth(44);
    m.before(1920,9600,1920);m.before(0,11520,0);
    Recovery recovery(m);
    m.started=500;
    recovery.begin(1000,1920,9600,1920,49000);
    recovery.submitted(1100,0,1920,true);
    recovery.begin(1250,0,0,0,150);
    recovery.submitted(1350,60,30,true);
    recovery.submitted(1410,3840,0,false);
    recovery.begin(4000,0,11520,0,37000);
    recovery.submitted(4060,5760,0,false);
    recovery.begin(6000,0,0,0,2000);recovery.pause(6020);
    assert(m.rejoins==2 && !m.recovering);
    for(int ppm:{-500,-100,0,100,500}){
        m.rates.reset();
        m.rates.sample(5000,19200,11520,9600,0);
        m.rates.sample(59005000,19200,11520,9600,0);
        assert(!m.rates.duration());
        int frames=192000*60;
        int drift=int(int64_t(frames)*ppm/1000000);
        m.rates.sample(60005000,19200+frames+drift,1920+frames+15360,15360,0);
        assert(m.rates.duration()==60000 && m.rates.ppm()==ppm);
        m.rates.sample(61005000,19200+frames+drift,1920+frames+15360,15360,1);
        assert(!m.rates.duration());
    }
    m.rates.reset();
    m.rates.sample(10000,5000,6000,2000,0);
    m.rates.sample(60010000,5000+11521152,4000+11520000+1700,1700,0);
    m.report(j,1920,3840);
    std::array<std::thread,3> peers;
    for(unsigned a=0;a<peers.size();a++)peers[a]=std::thread([&,a]{
        for(unsigned b=0;b<50;++b)j.note("Test","Thread Event",{a,b});
    });
    for(auto& thread:peers)thread.join();
    j.finish();
    assert(!j.failed);
    auto text=read(name);
    for(const char* item:{"Render=1 Input=2","Min=4 Max=9600","Render=37000","Render=27000",
                          "Check=43000","Last_us=60 Maximum_us=410","=== End ===",
                          "ID=1 Since_start_us=500 Raw=1920 Ready=9600 Render=1920 Gap_us=49000",
                          "ID=1 Duration_us=410 Audio_Frames=3840 Silent_Frames=1950",
                          "ID=2 Duration_us=60 Audio_Frames=5760 Silent_Frames=0",
                          "Recovery ended on pause ID=3 Duration_us=20",
                          "Raw_max=1920 Ready_max=11520 Render_min=0 Render_max=1920",
                          "Difference_plus_ppm=100 Difference_minus_ppm=0"})
        assert(text.find(item)!=text.npos);
    assert(text.find("DROPPED")==text.npos);
    for(unsigned a=0;a<3;++a)for(unsigned b=0;b<50;++b)
        assert(text.find("Thread="+std::to_string(a)+" Event="+std::to_string(b)+"\r\n")!=text.npos);
    std::cout<<"Journal OK, concurrent events, underflow counters, recovery timing, shutdown\n";
    auto sub=dir/"rotate";
    for(unsigned n=0;n<3;++n){
        Journal r(600);r.start(sub);
        for(unsigned k=0;k<37;++k)r.note("Rotation","Test",{k});
        r.finish();assert(!r.failed);
        assert(fs::file_size(sub/"Diagnose-vorher.log")<=600);
        assert(fs::file_size(sub/"Diagnose.log")<=600);
        assert(read(sub/"Diagnose.log").find("=== End ===")!=text.npos);
    }
    std::cout<<"Rotation and reopen OK\n";
}
