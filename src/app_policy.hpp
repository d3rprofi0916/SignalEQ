#pragma once
#include "windows_audio.hpp"
#include <roapi.h>
#include <winstring.h>

namespace eq {
// Windows 11 (21H2+) internal per-app audio policy ABI. See EarTrumpet,
// IAudioPolicyConfigFactoryVariantFor21H2. No machine-wide setter or reset.
// Always verify the resulting route independently via the session manager.
struct AppPolicy : IInspectable {
#define RESERVED(n) virtual HRESULT STDMETHODCALLTYPE unused##n()=0
    RESERVED(0); RESERVED(1); RESERVED(2); RESERVED(3); RESERVED(4);
    RESERVED(5); RESERVED(6); RESERVED(7); RESERVED(8); RESERVED(9);
    RESERVED(10); RESERVED(11); RESERVED(12); RESERVED(13); RESERVED(14);
    RESERVED(15); RESERVED(16); RESERVED(17); RESERVED(18);
#undef RESERVED
    virtual HRESULT STDMETHODCALLTYPE set(UINT32,EDataFlow,ERole,HSTRING)=0;
    virtual HRESULT STDMETHODCALLTYPE get(UINT32,EDataFlow,ERole,HSTRING*)=0;
};
struct RuntimeString {
    HSTRING value=nullptr;
    RuntimeString()=default;
    RuntimeString(const RuntimeString&)=delete;
    explicit RuntimeString(const std::wstring& s){
        check(WindowsCreateString(s.c_str(),UINT32(s.size()),&value),"Windows-Text");
    }
    ~RuntimeString(){WindowsDeleteString(value);}
};
struct Runtime {
    Runtime(){check(RoInitialize(RO_INIT_MULTITHREADED),"Windows Runtime");}
    ~Runtime(){RoUninitialize();}
};
template<class Verify> void assignOutput(DWORD pid,const std::wstring& id,Verify valid){
    Runtime runtime;
    constexpr GUID iid={0xab3d4648,0xe242,0x459f,{0xb0,0x2f,0x54,0x1c,0x70,0x30,0x63,0x24}};
    RuntimeString name(L"Windows.Media.Internal.AudioPolicyConfig");
    ComPtr<AppPolicy> policy;
    check(RoGetActivationFactory(name.value,iid,reinterpret_cast<void**>(policy.GetAddressOf())),"App-Auswahl");
    RuntimeString target(L"\\\\?\\SWD#MMDEVAPI#"+id+L"#{e6327cad-dcec-4949-ae8a-991e976a79d2}");
    RuntimeString previous[2];
    constexpr ERole roles[]={eMultimedia,eConsole};
    for(int i=0;i<2;++i){
        HRESULT hr=policy->get(pid,eRender,roles[i],&previous[i].value);
        if(hr!=HRESULT_FROM_WIN32(ERROR_NOT_FOUND))check(hr,"App-Zuordnung lesen");
    }
    int applied=0;
    try{
        for(auto role:roles){
            require(valid(),"Quell-App gewechselt");
            check(policy->set(pid,eRender,role,target.value),"App-Ausgang setzen");
            ++applied;
        }
    }catch(...){
        while(applied && valid()){
            --applied;
            policy->set(pid,eRender,roles[applied],previous[applied].value);
        }
        throw;
    }
}
}
