#pragma once
#include "dsp.hpp"
#include <cassert>
#include <cstring>

namespace legacy {
using eq::require;
using eq::Frame;
using UINT32=uint32_t;
using BYTE=unsigned char;
constexpr UINT32 AUDCLNT_BUFFERFLAGS_SILENT=2;
inline void check(int result,const char* label){require(result==0,label);}

// Only replace COM and the padding query. Exercise the original fill method,
// its exception cleanup, the original queue, and the original processor.
struct Writer {
    std::vector<BYTE> storage;
    bool silent=false;
    unsigned submitted=0;
    int GetBuffer(UINT32 n,BYTE** bytes){
        storage.resize(n*sizeof(Frame));*bytes=storage.data();return 0;
    }
    int ReleaseBuffer(UINT32 n,UINT32 flags){
        submitted=n;silent=bool(flags & AUDCLNT_BUFFERFLAGS_SILENT);return 0;
    }
};
struct Output {
    unsigned capacity,level;
    Writer* writer;
    bool started=true;
    unsigned padding(){return level;}
#include "render.inc"
};
inline void replay(unsigned cap,unsigned level,unsigned frames,unsigned expected,const char* why){
    Writer writer;
    Output old{cap,level,&writer};
    eq::Processor filter(192000,{});
    eq::Queue q(192000);
    for(unsigned i=0;i<frames;++i)q.push(Frame{{.0008f,-.0008f}});
    unsigned measured=0;
    bool failed=false;
    try{old.fill(measured,[&]{return filter.process(q.pop());});}
    catch(const std::runtime_error& e){failed=true;assert(std::strcmp(e.what(),why)==0);}
    assert(failed && measured==level && q.size()==expected);
    assert(level?(writer.submitted==cap-level && writer.silent):writer.storage.empty());
}
}
