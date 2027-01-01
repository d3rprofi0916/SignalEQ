// Windows program with simulated audio sessions. Opens no audio device.
#include "attenuation.hpp"
#include <cstdio>
#include <cstdlib>
using namespace eq;
#define expect(x) do{if(!(x)){std::printf("FAILED line %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)

struct Session final : IAudioSessionControl2,IChannelAudioVolume {
    ULONG refs=1;
    std::wstring name;
    std::vector<float> level;
    unsigned writes=0;
    bool gone=false,ignore=false,foreign=false;
    Session(const wchar_t* id,std::vector<float> v):name(id),level(std::move(v)){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out)override{
        if(id==__uuidof(IUnknown)||id==__uuidof(IAudioSessionControl)||id==__uuidof(IAudioSessionControl2))*out=static_cast<IAudioSessionControl2*>(this);
        else if(id==__uuidof(IChannelAudioVolume))*out=static_cast<IChannelAudioVolume*>(this);
        else{*out=nullptr;return E_NOINTERFACE;}
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef()override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release()override{return --refs;}
    HRESULT STDMETHODCALLTYPE GetSessionInstanceIdentifier(LPWSTR* out)override{
        if(gone)return E_FAIL;
        auto bytes=(name.size()+1)*sizeof(wchar_t);
        *out=static_cast<LPWSTR>(CoTaskMemAlloc(bytes));std::memcpy(*out,name.c_str(),bytes);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetChannelCount(UINT32* n)override{*n=UINT32(level.size());return gone?E_FAIL:S_OK;}
    HRESULT STDMETHODCALLTYPE SetChannelVolume(UINT32 i,float v,LPCGUID context)override{
        if(gone || i>=level.size())return E_FAIL;
        foreign|=!context || !IsEqualGUID(*context,levelContext);
        ++writes;if(!ignore)level[i]=v;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetChannelVolume(UINT32 i,float* v)override{*v=level[i];return S_OK;}
    HRESULT STDMETHODCALLTYPE SetAllVolumes(UINT32,const float*,LPCGUID)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetAllVolumes(UINT32 n,float* v)override{
        if(gone || n!=level.size())return E_FAIL;
        std::copy(level.begin(),level.end(),v);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetState(AudioSessionState*)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetDisplayName(LPWSTR*)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE SetDisplayName(LPCWSTR,LPCGUID)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetIconPath(LPWSTR*)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE SetIconPath(LPCWSTR,LPCGUID)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetGroupingParam(GUID*)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE SetGroupingParam(LPCGUID,LPCGUID)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE RegisterAudioSessionNotification(IAudioSessionEvents*)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE UnregisterAudioSessionNotification(IAudioSessionEvents*)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetSessionIdentifier(LPWSTR*)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetProcessId(DWORD*)override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE IsSystemSoundsSession()override{return S_FALSE;}
    HRESULT STDMETHODCALLTYPE SetDuckingPreference(BOOL)override{return E_NOTIMPL;}
};
static ComPtr<IAudioSessionControl> ref(Session& s){return ComPtr<IAudioSessionControl>(static_cast<IAudioSessionControl2*>(&s));}
using Level=std::vector<float>;
int main(){
    setvbuf(stdout,nullptr,_IONBF,0);
    const Level low{sourceScale,sourceScale};
    Session a(L"a",{1,1}),balance(L"b",{1,.5f}),left(L"c",low),broken(L"d",{1,1}),ended(L"e",{1,1}),changed(L"f",{1,1});
    {
        Attenuation x;
        expect(x.lower({ref(a),ref(balance)}) && a.level==low);
        expect(balance.level==(Level{sourceScale,sourceScale*.5f}));
        auto writes=a.writes;
        expect(!x.lower({ref(a),ref(balance)}) && a.writes==writes);   // later checks only read
        a.level={1,1};expect(x.lower({ref(a)}) && a.level==low);       // reset by another program
        a.level={sourceScale*1.005f,sourceScale};expect(!x.lower({ref(a)})); // rounding in Windows
        expect(!x.lower({ref(left)}));                                  // after a crash
        bool failed=false;broken.ignore=true;
        try{x.lower({ref(broken)});}catch(const std::exception&){failed=true;}
        expect(failed && broken.level==(Level{1,1}));
        x.lower({ref(ended),ref(changed)});ended.gone=true;changed.level={.3f,.3f};
        expect(x.size()==6);
    }
    expect(a.level==(Level{1,1}) && balance.level==(Level{1,.5f}) && left.level==(Level{1,1}));
    expect(changed.level==(Level{.3f,.3f}));                           // foreign change survives
    expect(!leftover({1,1}) && leftover(low) && !leftover({0,0}) && !leftover({sourceScale,1}));
    for(auto s:{&a,&balance,&left,&broken,&ended,&changed})expect(s->refs==1 && !s->foreign);
    std::puts("Session levels: lower, verify, restore, crash leftovers and failures OK");
}
