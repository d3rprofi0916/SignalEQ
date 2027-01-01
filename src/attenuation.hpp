#pragma once
#include "devices.hpp"
#include "journal.hpp"
#include "makeup.hpp"
#include <map>

namespace eq {
using Controls=std::vector<ComPtr<IAudioSessionControl>>;
// Marks our own changes in IAudioSessionEvents.
constexpr GUID levelContext={0x6f1f0c1b,0x52c7,0x4a53,{0x9a,0x0e,0x31,0x0b,0x8e,0x7d,0x44,0x21}};

inline std::vector<float> channelLevels(IChannelAudioVolume* volume){
    UINT32 n=0;check(volume->GetChannelCount(&n),"Kanalzahl der Quelle");
    require(n && n<=64,"Kanalzahl der Quelle");
    std::vector<float> levels(n);
    check(volume->GetAllVolumes(n,levels.data()),"Quellpegel lesen");
    return levels;
}
inline void setLevels(IChannelAudioVolume* volume,const std::vector<float>& levels){
    for(UINT32 i=0;i<levels.size();++i)
        check(volume->SetChannelVolume(i,levels[i],&levelContext),"Quellpegel setzen");
}
// The tolerance covers rounding inside Windows. It equals less than 0.1 dB.
inline bool sameLevels(const std::vector<float>& a,const std::vector<float>& b){
    if(a.size()!=b.size())return false;
    for(size_t i=0;i<a.size();++i)if(!(std::abs(a[i]-b[i])<=sourceScale*.01f))return false;
    return true;
}
// Windows may keep a session level after the app closes. A session at exactly
// our level is a leftover, for example after SignalEQ was terminated.
inline bool leftover(const std::vector<float>& levels){
    return sameLevels(levels,std::vector<float>(levels.size(),sourceScale));
}

// Channel levels are separate from the slider in the Windows volume mixer.
// The user's own volume and mute keep working as before.
class Attenuation {
    struct Item { ComPtr<IChannelAudioVolume> volume; std::vector<float> original,lowered; };
    std::map<std::wstring,Item> items;
public:
    Attenuation()=default;
    Attenuation(const Attenuation&)=delete;
    size_t size()const{return items.size();}
    // Returns true if a level had to be set.
    bool lower(const Controls& sessions){
        bool changed=false;
        for(auto& session:sessions){
            ComPtr<IAudioSessionControl2> control;
            check(session.As(&control),"Sitzungstyp");
            LPWSTR name=nullptr;
            check(control->GetSessionInstanceIdentifier(&name),"Sitzungskennung");
            std::unique_ptr<wchar_t,FreeCom> hold(name);
            require(name && *name,"Leere Sitzungskennung");
            auto found=items.find(name);
            if(found==items.end()){
                Item item;
                check(session.As(&item.volume),"Quellpegel");
                item.original=channelLevels(item.volume.Get());
                if(leftover(item.original))item.original.assign(item.original.size(),1.f);
                for(float v:item.original)item.lowered.push_back(v*sourceScale);
                found=items.emplace(name,std::move(item)).first;
            }
            auto& item=found->second;
            if(sameLevels(channelLevels(item.volume.Get()),item.lowered))continue;
            setLevels(item.volume.Get(),item.lowered);
            require(sameLevels(channelLevels(item.volume.Get()),item.lowered),"Quellpegel nicht übernommen");
            changed=true;
        }
        return changed;
    }
    // Do not overwrite a level that something else changed in the meantime.
    void restore()noexcept{
        for(auto& entry:items){
            auto& item=entry.second;
            try{
                if(sameLevels(channelLevels(item.volume.Get()),item.lowered))
                    setLevels(item.volume.Get(),item.original);
            }catch(...){} // the app or its output is gone
        }
        items.clear();
    }
    ~Attenuation(){restore();}
};
inline void restoreLeftovers()noexcept{
    try{
        ComPtr<IMMDeviceEnumerator> enumerator;
        check(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,
            IID_PPV_ARGS(enumerator.GetAddressOf())),"Geräte suchen");
        unsigned restored=0;
        renderDevices(enumerator.Get(),[&](IMMDevice* device){
            try{
                auto manager=activate<IAudioSessionManager2>(device);
                ComPtr<IAudioSessionEnumerator> items;
                check(manager->GetSessionEnumerator(items.GetAddressOf()),"Sitzungen lesen");
                int n=0;check(items->GetCount(&n),"Sitzungsanzahl");
                for(int i=0;i<n;++i)try{
                    ComPtr<IAudioSessionControl> session;
                    ComPtr<IChannelAudioVolume> volume;
                    if(FAILED(items->GetSession(i,session.GetAddressOf())) || !session || FAILED(session.As(&volume)))continue;
                    auto levels=channelLevels(volume.Get());
                    if(!leftover(levels))continue;
                    levels.assign(levels.size(),1.f);
                    setLevels(volume.Get(),levels);++restored;
                }catch(...){}
            }catch(...){}
        });
        if(restored)journal.note("Source level restored","Sessions",{restored});
    }catch(...){}
}
} // namespace eq
