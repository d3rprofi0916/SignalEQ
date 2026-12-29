#pragma once
#include "dsp.hpp"
#include <set>
#include <map>

namespace eq {
using Pid=uint32_t;
// Do not fight the user if the Windows app assignment changes externally.
struct Routing {
    Pid pid=0;
    uint64_t born=0;
    unsigned reportedSessions=0;
    bool claim(Pid candidate,uint64_t created){
        if(!candidate || !created || (pid==candidate && born==created))return false;
        pid=candidate;born=created;return true;
    }
};
struct Process { Pid parent; bool selected; uint64_t born; };
using Tree=std::map<Pid,Process>;
struct SessionRoute {
    std::set<Pid> pids,wrong;
    bool onSource=false,ambiguous=false;
    enum Extra : unsigned { own=1,unidentified=2,independent=4 };
    unsigned extras=0;

    // Process loopback does not capture the endpoint mix. Only an unambiguous
    // session belonging to the selected app can authorize capture.
    bool observe(const Tree& tree,Pid id,bool source,bool unique,Pid self){
        if(!id || id==self){
            if(source)extras|=id?own:unidentified;
            return false;
        }
        auto p=tree.find(id);
        if(p==tree.end() || !p->second.selected){
            if(source)extras|=unique?independent:unidentified;
            return false;
        }
        if(!unique){ambiguous=true;return false;}
        pids.insert(id);
        if(source)onSource=true;
        else wrong.insert(id);
        return source;
    }
    // Never redirect into an output already used by another process.
    // Once routed, an independent session must not tear down the app stream.
    bool busyForAssignment()const{return (extras&independent) && (!onSource || !wrong.empty());}
};
// Find the smallest connected app-only tree covering all renderers.
// If it includes an unrelated child, do not capture its audio.
inline Pid selectTree(const Tree& tree,const std::set<Pid>& renderers) {
    if(renderers.empty()) return 0;
    auto parent=[&](Pid id)->Pid {
        auto child=tree.find(id);
        if(child==tree.end()) return 0;
        auto p=tree.find(child->second.parent);
        if(p==tree.end() || p->first==id || p->second.born>child->second.born) return 0;
        return p->first;
    };
    Pid target=*renderers.begin();
    for(unsigned depth=0;target && depth<64;++depth,target=parent(target)) {
        auto root=tree.find(target);
        if(root==tree.end() || !root->second.selected) return 0;
        bool covers=true;
        for(auto id:renderers) {
            unsigned steps=0;
            while(id && id!=target && steps++<64) id=parent(id);
            if(id!=target) covers=false;
        }
        if(!covers) continue;
        for(auto& [id,proc]:tree) {
            if(proc.selected)continue;
            Pid p=id;
            for(int steps=0;p && steps<64;++steps) {
                if(p==target) return 0;
                p=parent(p);
            }
        }
        return target;
    }
    return 0;
}
// Prefer a verified common source ancestor so that a new source renderer
// can take over without resetting the current filter and both audio clients.
// Do not widen a tree to include any unrelated child.
inline Pid stableRoot(const Tree& tree,const std::set<Pid>& renderers){
    Pid root=selectTree(tree,renderers);
    for(int depth=0;root && depth<64;++depth){
        Pid parent=tree.at(root).parent;
        if(!parent || parent==root || selectTree(tree,{root,parent})!=parent)break;
        root=parent;
    }
    return root;
}
inline bool covers(const Tree& tree,Pid root,uint64_t created,std::set<Pid> active){
    auto p=tree.find(root);
    if(!root || p==tree.end() || p->second.born!=created || !p->second.selected)return false;
    active.insert(root);
    return selectTree(tree,active)==root;
}
} // namespace eq
