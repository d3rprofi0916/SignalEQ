#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmreg.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <wrl/client.h>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include "dsp.hpp"

namespace eq {
using Microsoft::WRL::ComPtr;

inline void check(HRESULT hr, const char* operation) {
    if (FAILED(hr)) {
        char msg[256];
        std::snprintf(msg,sizeof msg,"%s (HRESULT 0x%08lX)",operation,(unsigned long)hr);
        throw std::runtime_error(msg);
    }
}
inline void win(BOOL ok, const char* operation) {
    if (!ok) {
        DWORD code=GetLastError();
        check(code ? HRESULT_FROM_WIN32(code) : E_FAIL,operation);
    }
}
struct Apartment {
    Apartment() { check(CoInitializeEx(nullptr,COINIT_MULTITHREADED),"CoInitializeEx"); }
    ~Apartment() { CoUninitialize(); }
};
struct Handle {
    HANDLE value;
    explicit Handle(HANDLE h=nullptr) : value(h) {}
    ~Handle() { if (value) CloseHandle(value); }
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    operator HANDLE() const { return value; }
};
inline HANDLE event(bool manual=false, bool inherit=false) {
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    auto h=CreateEventW(inherit ? &sa : nullptr,manual,FALSE,nullptr);
    win(h!=nullptr,"CreateEvent");
    return h;
}
template<class T> ComPtr<T> activate(IMMDevice* device) {
    ComPtr<T> obj;
    check(device->Activate(__uuidof(T),CLSCTX_ALL,nullptr,
          reinterpret_cast<void**>(obj.GetAddressOf())),"IMMDevice::Activate");
    return obj;
}
template<class T> ComPtr<T> service(IAudioClient* client) {
    ComPtr<T> obj;
    check(client->GetService(__uuidof(T),reinterpret_cast<void**>(obj.GetAddressOf())),
          "IAudioClient::GetService");
    return obj;
}
struct FreeCom { void operator()(void* p) const { CoTaskMemFree(p); } };
struct Device {
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> device;
    std::wstring id;
    std::unique_ptr<WAVEFORMATEX,FreeCom> format;
    unsigned rate;
    static std::wstring current(IMMDeviceEnumerator* enumerator,ERole role){
        ComPtr<IMMDevice> d;
        auto hr=enumerator->GetDefaultAudioEndpoint(eRender,role,d.GetAddressOf());
        if (hr==HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) return {};
        check(hr,"Standardausgang");
        LPWSTR name=nullptr;
        check(d->GetId(&name),"Geraete-ID");
        std::unique_ptr<wchar_t,FreeCom> holder(name);
        return name;
    }
    std::wstring current(ERole role)const{return current(enumerator.Get(),role);}
    explicit Device(const wchar_t* expected) {
        check(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,
              IID_PPV_ARGS(enumerator.GetAddressOf())),"MMDeviceEnumerator");
        id=expected;
        require(!id.empty(),"Kein Wiedergabeendpunkt");
        check(enumerator->GetDevice(id.c_str(),device.GetAddressOf()),"GetDevice");
        ComPtr<IMMEndpoint> endpoint;
        check(device.As(&endpoint),"Endpunkttyp");
        EDataFlow flow{};
        check(endpoint->GetDataFlow(&flow),"Geräterichtung");
        LPWSTR name=nullptr;
        check(device->GetId(&name),"Geräte-ID");
        std::unique_ptr<wchar_t,FreeCom> hold(name);
        require(flow==eRender && name && id==name,"Kein gültiger Wiedergabeausgang");
        auto client=activate<IAudioClient>(device.Get());
        WAVEFORMATEX* f=nullptr;
        check(client->GetMixFormat(&f),"GetMixFormat");
        format.reset(f);
        rate=f->nSamplesPerSec;
        bool isFloat=f->wFormatTag==WAVE_FORMAT_IEEE_FLOAT;
        if (f->wFormatTag==WAVE_FORMAT_EXTENSIBLE && f->cbSize>=22) {
            const GUID ieeeFloat={3,0,0x10,{0x80,0x00,0x00,0xaa,0x00,0x38,0x9b,0x71}};
            auto ext=reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(f);
            isFloat=IsEqualGUID(ext->SubFormat,ieeeFloat) && ext->Samples.wValidBitsPerSample==32;
        }
        require(isFloat && f->nChannels==2 && f->wBitsPerSample==32 &&
                f->nBlockAlign==sizeof(Frame) && f->nAvgBytesPerSec==rate*sizeof(Frame) &&
                supported(rate),"Der EQ braucht Stereo-Float32-Mix mit 44.1/48/96/192 kHz");
    }
};

class Output {
    Handle signal{event()};
    ComPtr<IAudioClient> client;
    ComPtr<IAudioRenderClient> writer;
    UINT32 capacity=0;
    bool started=false;
public:
    explicit Output(const Device& d, unsigned inputRate) : client(activate<IAudioClient>(d.device.Get())) {
        GUID key{};
        check(CoCreateGuid(&key),"Sitzungs-ID");
        DWORD flags=AUDCLNT_STREAMFLAGS_NOPERSIST | AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
        unsigned hz=inputRate ? inputRate:d.rate;
        WAVEFORMATEX input{WAVE_FORMAT_IEEE_FLOAT,2,hz,8*hz,8,32,0};
        if (hz!=d.rate) flags|=AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        check(client->Initialize(AUDCLNT_SHAREMODE_SHARED,flags,1000000,
            0,hz==d.rate ? d.format.get():&input,&key),"Render-Initialisierung");
        check(client->SetEventHandle(signal),"Render-Ereignis");
        check(client->GetBufferSize(&capacity),"Render-Puffer");
        require(capacity>0 && capacity<=hz/5,"Ungewoehnliche Render-Pufferlaenge");
        writer=service<IAudioRenderClient>(client.Get());
    }
    HANDLE ready() const { return signal; }
    UINT32 size() const { return capacity; }
    double streamLatency() const {
        REFERENCE_TIME value=0;
        return SUCCEEDED(client->GetStreamLatency(&value)) ? value/10000. : -1.;
    }
    UINT32 padding() const {
        UINT32 n=0;
        check(client->GetCurrentPadding(&n),"Render-Pufferstand");
        require(n<=capacity,"Render-Pufferstand fehlerhaft");
        return n;
    }
    template<class Guard> void submit(const Frame* src,UINT32 frames,Guard allowed){
        if(!frames)return;
        require(frames<=capacity,"Render-Laenge");
        BYTE* dst=nullptr;
        check(writer->GetBuffer(frames,&dst),"Render-GetBuffer");
        std::memcpy(dst,src,frames*sizeof(Frame));
        // A revocation racing DSP/write must not leak the pending block.
        const bool ok=allowed();
        check(writer->ReleaseBuffer(frames,ok?0:AUDCLNT_BUFFERFLAGS_SILENT),"Render-ReleaseBuffer");
        require(ok,"Freigabe erloschen");
    }
    void start() {
        check(client->Start(),"Render-Start");
        started=true;
    }
    void stop() {
        if (started) check(client->Stop(),"Render-Stop");
        started=false;
    }
    void park(){stop();check(client->Reset(),"Render-Pause");}
    ~Output() { if (started) client->Stop(); }
};
} // namespace eq
