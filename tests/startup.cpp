#include "startup.hpp"
#include <cassert>
#include <cstdio>

using namespace eq;
static const std::wstring oldPath=LR"(C:\Alte Kopie\Spotify-EQ.exe)";
static const std::wstring newPath=LR"(D:\Musik & Zubehör\SignalEQ.exe)";
static bool same(std::wstring a,std::wstring b){
    for(auto& c:a)c=asciiLower(c);
    for(auto& c:b)c=asciiLower(c);
    return a==b;
}
struct Fake {
    StartupEntries saved{{},startupCommand(oldPath,true)};
    bool allow=false,changed=false,discard=false;
    int reads=0,prompts=0,writes=0;
    StartupMode open(bool test=false,bool autoRun=false){
        return startupMode(test,autoRun,newPath,[&]{++reads;return saved;},same,
            [&](const std::wstring& from,const std::wstring& to){
                ++prompts;assert(!from.empty() && to==newPath);
                if(changed)saved.current=L"another command";
                return allow;
            },[&](const std::wstring& s,const StartupEntries& old){
                assert(old==saved);++writes;
                if(!discard)saved={s,{}};
            });
    }
    void rejected(){
        try{open();assert(false);}catch(const std::runtime_error&){}
    }
};
int main(){
    Fake f;
    assert(f.open(true)==StartupMode::testing && !f.reads);
    assert(f.open(false,true)==StartupMode::testing && !f.prompts && !f.writes);
    assert(f.open()==StartupMode::testing && f.prompts==1 && !f.writes && f.saved.legacy);
    f.allow=true;
    assert(f.open()==StartupMode::tray && !f.saved.legacy && f.saved.current==startupCommand(newPath,true));
    assert(f.open(false,true)==StartupMode::tray && f.prompts==2 && f.writes==1);
    f.saved.current=startupCommand(LR"(d:\Musik & Zubehör\SIGNALEQ.EXE)",false);
    assert(f.open()==StartupMode::window && f.prompts==2 && f.writes==1);
    f.saved.current=startupCommand(LR"(D:\Old\SignalEQ.exe)",false);
    assert(f.open(false,true)==StartupMode::testing);
    assert(f.open()==StartupMode::window && f.saved.current==startupCommand(newPath,false));
    f.saved={};
    assert(f.open()==StartupMode::off);
    Fake race;race.changed=race.allow=true;race.rejected();assert(!race.writes);
    Fake fail;fail.allow=fail.discard=true;fail.rejected();assert(fail.writes==1 && fail.saved.legacy);
    Fake both;both.saved.current=startupCommand(newPath,true);both.rejected();assert(!both.writes);
    for(auto s:{L"",L"cmd.exe",L"\"C:\\unrelated.exe\" --tray",L"\"Spotify-EQ.exe\" --tray",
                L"\"C:\\Spotify-EQ.exe\" --remove",L"\"C:\\Spotify-EQ.exe\" --tray --extra",
                L"\"C:\\music\" \"C:\\Spotify-EQ.exe\" --tray"}){
        Fake foreign;foreign.saved.legacy=s;foreign.allow=true;foreign.rejected();assert(!foreign.writes && !foreign.prompts);
        foreign.saved={s,{}};foreign.rejected();assert(!foreign.writes);
    }
    std::puts("Startup OK: legacy and directory migration, window/tray, consent, test, races and conflicts");
}
