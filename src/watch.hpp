#pragma once
#include "attenuation.hpp"
#include "gate.hpp"
#include "metrics.hpp"
#include <avrt.h>
namespace eq {
// Registration, unregistration and enumerations belong to the supervisor.
// Windows callbacks only invalidate a permission and/or signal an event.
class Listener final : public IAudioSessionEvents,public IMMNotificationClient,public IAudioSessionNotification {
    std::atomic<ULONG> references{1};
    const Choice devices;
    void change(){permission.changed();SetEvent(signal);}
    void lost(){permission.revoke();SetEvent(signal);}
    bool relevant(LPCWSTR id)const{return id && (devices.output==id || devices.input==id);}
public:
    Handle signal{event()};
    Permission permission;
    explicit Listener(const Choice& pair):devices(pair){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out)override{
        if(!out)return E_POINTER;
        *out=nullptr;
        if(id==__uuidof(IUnknown)||id==__uuidof(IAudioSessionEvents))
            *out=static_cast<IAudioSessionEvents*>(this);
        else if(id==__uuidof(IMMNotificationClient))*out=static_cast<IMMNotificationClient*>(this);
        else if(id==__uuidof(IAudioSessionNotification))*out=static_cast<IAudioSessionNotification*>(this);
        else return E_NOINTERFACE;
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef()override{return ++references;}
    ULONG STDMETHODCALLTYPE Release()override{auto n=--references;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE OnSessionCreated(IAudioSessionControl*)override{
        // A session of another application must not by itself interrupt audio.
        // Schedule an immediate scan. Never do a COM query on this callback.
        SetEvent(signal);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDisplayNameChanged(LPCWSTR,LPCGUID)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnIconPathChanged(LPCWSTR,LPCGUID)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnSimpleVolumeChanged(float,BOOL,LPCGUID)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnChannelVolumeChanged(DWORD,float[],DWORD,LPCGUID context)override{
        // Check the lowered source level at once if something else changed it.
        if(!context || !IsEqualGUID(*context,levelContext))SetEvent(signal);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnGroupingParamChanged(LPCGUID,LPCGUID)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnStateChanged(AudioSessionState)override{change();return S_OK;}
    HRESULT STDMETHODCALLTYPE OnSessionDisconnected(AudioSessionDisconnectReason)override{change();return S_OK;}
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR id,DWORD state)override{
        if(relevant(id) && state!=DEVICE_STATE_ACTIVE)lost();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR id)override{if(relevant(id))lost();return S_OK;}
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow f,ERole role,LPCWSTR id)override{
        if(f==eRender && unsigned(role)<3 && (!id || devices.defaults[role]!=id))lost();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR,const PROPERTYKEY)override{return S_OK;}
};
class Watch {
    ComPtr<IMMDeviceEnumerator> devices;
    Controls owners;
    std::vector<ComPtr<IAudioSessionManager2>> managers;
    bool registered=false;
    void clear(){
        for(auto& owner:owners)owner->UnregisterAudioSessionNotification(listener.Get());
        owners.clear();
    }
public:
    ComPtr<Listener> listener;
    explicit Watch(const Choice& endpoints){
        listener.Attach(new Listener(endpoints));
        check(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,
            IID_PPV_ARGS(devices.GetAddressOf())),"Benachrichtigungen");
        check(devices->RegisterEndpointNotificationCallback(listener.Get()),"Geräteüberwachung");
        registered=true;
    }
    Watch(const Watch&)=delete;
    void observe(IMMDevice* device){
        auto manager=activate<IAudioSessionManager2>(device);
        managers.reserve(2);
        check(manager->RegisterSessionNotification(listener.Get()),"Neue Sitzungen abonnieren");
        managers.emplace_back(manager);
        ComPtr<IAudioSessionEnumerator> current;
        check(manager->GetSessionEnumerator(current.GetAddressOf()),"Sitzungen beobachten");
        int count=0;check(current->GetCount(&count),"Sitzungsbenachrichtigungen starten");
    }
    void replace(const Controls& controls){
        clear();owners.reserve(controls.size());
        for(auto& owner:controls){
            check(owner->RegisterAudioSessionNotification(listener.Get()),"Sitzungsüberwachung");
            owners.emplace_back(owner);
            AudioSessionState state{};
            check(owner->GetState(&state),"Sitzungszustand beim Wechsel");
            if(state!=AudioSessionStateActive)listener->permission.changed();
        }
    }
    ~Watch(){
        clear();
        for(auto& m:managers)m->UnregisterSessionNotification(listener.Get());
        // IMMDeviceEnumerator does not retain the callback. Keep it alive if
        // a broken service refused to unregister it.
        if(registered && FAILED(devices->UnregisterEndpointNotificationCallback(listener.Get())))listener.Detach();
    }
};
class AudioSchedule {
    HANDLE task=nullptr;
public:
    explicit AudioSchedule(Counter& flag){
        DWORD id=0;task=AvSetMmThreadCharacteristicsW(L"Audio",&id);
        flag=task?1:0;
    }
    ~AudioSchedule(){if(task)AvRevertMmThreadCharacteristics(task);}
};
}
