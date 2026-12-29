#pragma once
#include "language.hpp"
#include "version.h"
#include <atomic>
#include <array>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <ctime>
#include <stdexcept>
#include <cstring>

namespace eq {
namespace fs=std::filesystem;
using Mono=std::chrono::steady_clock;
using Wall=std::chrono::system_clock;
inline uint64_t ticksMs() noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Mono::now().time_since_epoch()).count();
}

// One file writer. Producers only reserve a fixed-size slot, copy an internal
// event string and numbers, then publish. Never pass paths or audio data here.
class Journal {
    struct Event {
        std::atomic<bool> ready{false};
        Wall::time_point at{};
        uint64_t since=0;
        char note[224]{};
        char fields[144]{};
        std::array<uint64_t,8> values{};
    };
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    std::array<Event,256> events{};
    std::atomic<uint64_t> head{0},tail{0},dropped{0};
    std::atomic<bool> active{false};
    uint64_t origin=0;
    std::condition_variable changed;
    std::mutex sleeper;
    std::thread writer;
    fs::path current,previous;
    std::ofstream out;
    uint64_t size=0,limit;
    void append(const char* record){
        auto n=std::strlen(record);
        if(n+size>limit){
            out.close();
            fs::rename(current,previous);
            out.open(current,std::ios::binary|std::ios::trunc);
            size=0;
        }
        out.write(record,std::streamsize(n));size+=n;
        out.flush();
    }
    void write(Event& e){
        using namespace std::chrono;
        auto secondsPoint=time_point_cast<seconds>(e.at);
        auto ms=duration_cast<milliseconds>(e.at-secondsPoint).count();
        std::time_t now=Wall::to_time_t(secondsPoint);
        std::tm local{};
#ifdef _WIN32
        localtime_s(&local,&now);
#else
        localtime_r(&now,&local);
#endif
        char date[32]{};
        std::strftime(date,sizeof date,"%Y-%m-%d %H:%M:%S",&local);
        char prefix[112];
        std::snprintf(prefix,sizeof prefix,"%s.%03u  +%llums  ",date,unsigned(ms),
                      static_cast<unsigned long long>(e.since));
        std::string line=prefix;
        // Status and exception messages are localized here, off the audio threads.
        line+=englishMessage(e.note);
        const char* p=e.fields;
        for(auto number:e.values){
            if(!*p)break;
            auto stop=std::strchr(p,' ');
            line+=' ';line.append(p,stop?size_t(stop-p):std::strlen(p));
            line+='=';line+=std::to_string(number);
            if(!stop)break;
            p=stop+1;
        }
        auto lost=dropped.exchange(0);
        if(lost)line+=" DROPPED_LOG_ENTRIES="+std::to_string(lost);
        line+="\r\n";
        append(line.c_str());
    }
    void drain() noexcept {
        try{
            for(;;){
                auto i=tail.load(std::memory_order_relaxed);
                Event& e=events[i%events.size()];
                if(e.ready.load(std::memory_order_acquire)){
                    write(e);e.ready.store(false,std::memory_order_relaxed);
                    tail.store(i+1,std::memory_order_release);continue;
                }
                if(!active.load() && i==head.load())break;
                std::unique_lock<std::mutex> l(sleeper);
                changed.wait_for(l,std::chrono::milliseconds(400),[&]{return e.ready.load() || !active.load();});
            }
        }catch(...){failed=true;active=false;}
    }
    template<size_t N> static void copy(char (&dst)[N],const char* text)noexcept{
        size_t i=0;
        for(;i+1<N && text[i];++i)dst[i]=text[i]=='\r'||text[i]=='\n'?' ':text[i];
        dst[i]=0;
    }
public:
    std::atomic<bool> failed{false};
    explicit Journal(uint64_t bytes=512*1024):limit(bytes){}
    void start(const fs::path& dir){
        fs::create_directories(dir);
        current=dir/"Diagnose.log";previous=dir/"Diagnose-vorher.log";
        if(fs::is_symlink(current) || fs::is_symlink(previous))throw std::runtime_error("Log path is a symbolic link");
        size=fs::exists(current)?fs::file_size(current):0;
        out.exceptions(std::ios::failbit|std::ios::badbit);
        out.open(current,std::ios::binary|std::ios::app);
        origin=ticksMs();
        active=true;
        writer=std::thread([this]{drain();});
        note("=== SignalEQ " SIGNALEQ_VERSION " | local time | Start ===");
    }
    void note(const char* text,const char* fields="",std::array<uint64_t,8> data={})noexcept{
        if(!active.load(std::memory_order_relaxed))return;
        uint64_t i=head.load(std::memory_order_relaxed);
        for(;;){
            if(i-tail.load(std::memory_order_acquire)>=events.size()){++dropped;return;}
            if(head.compare_exchange_weak(i,i+1,std::memory_order_relaxed))break;
        }
        Event& e=events[i%events.size()];
        e.at=Wall::now();e.since=ticksMs()-origin;
        copy(e.note,text);copy(e.fields,fields);e.values=data;
        e.ready.store(true,std::memory_order_release);
        changed.notify_one();
    }
    // Called after all producers have stopped.
    void finish()noexcept{
        if(!writer.joinable())return;
        note("=== End ===");active=false;changed.notify_one();writer.join();
        try{out.close();}catch(...){failed=true;}
    }
    ~Journal(){finish();}
};
inline Journal journal;

}
