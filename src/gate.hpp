#pragma once
#include "transport.hpp"

namespace eq {
// An inactive notification invalidates any validation that was already
// running. Only a later, complete supervisor scan may confirm the route.
struct Permission {
    std::atomic<uint64_t> generation{1},verified{0},confirmedAt{0};
    std::atomic<bool> revoked{false};
    uint64_t ticket()const{return generation.load();}
    void changed(){++generation;}
    void revoke(){revoked=true;}
    void confirm(uint64_t version,bool active,uint64_t now){
        confirmedAt=now;verified=active?version:0;
    }
    bool valid(uint64_t now)const{
        auto last=confirmedAt.load();
        return !revoked && last && (last>=now || now-last<=1000000);
    }
    bool active()const{return !revoked && verified.load()==generation.load();}
};

// Only the capture thread owns this small staging area. Do not lose the
// beginning of a track while a new active session is being inspected.
// There is no output for an unconfirmed route. Never carry old data across
// device switches or process identity changes (the entire Pipe is destroyed).
class Staging {
    std::vector<Frame> buf;
    unsigned used=0;
    uint64_t firstAt=0;
public:
    uint64_t dropped=0;
    explicit Staging(unsigned rate):buf(rate/4){}
    unsigned size()const{return used;}
    void expire(uint64_t now){
        if(used && now-firstAt>250000){dropped+=used;used=0;}
    }
    void hold(const void* ptr,unsigned n,uint64_t now){
        expire(now);
        if(!n)return;
        const auto* src=static_cast<const unsigned char*>(ptr);
        if(!used){
            if(!src)return;
            bool silent=true;
            for(unsigned i=0;i<n;++i){
                Frame f;std::memcpy(&f,src+sizeof(Frame)*i,sizeof(Frame));
                if(f.v[0]!=0 || f.v[1]!=0){silent=false;break;}
            }
            if(silent)return;
            firstAt=now;
        }
        if(n>buf.size()-used){dropped+=n+used;used=0;return;}
        if(src)std::memcpy(buf.data()+used,src,n*sizeof(Frame));
        else std::fill_n(buf.data()+used,n,Frame{});
        used+=n;
    }
    void release(Pipe& p,uint64_t now){
        expire(now);
        if(used){p.capture(buf.data(),used);used=0;}
    }
};

// During an in-flight session check prioritize draining verified audio.
// Keep up to 20 ms of safety at first, but do not insert a full endpoint
// buffer of zeros on every transient inactive notification.
struct PauseTail {
    bool pending=false;
    uint64_t since=0;
    void limit(Refill& b,bool inactive,uint64_t now,unsigned hz,unsigned padding){
        if(!inactive){pending=false;return;}
        if(!pending){pending=true;since=now;}
        if(!b.silence || now-since>=250000)return;
        unsigned data=b.count-b.silence;
        unsigned need=hz/50;
        b.silence=std::min(b.silence,need-std::min(need,padding+data));
        b.count=data+b.silence;
    }
};
}
