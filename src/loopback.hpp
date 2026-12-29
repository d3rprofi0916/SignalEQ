#pragma once
#include "windows_audio.hpp"
#include <atomic>

#if __has_include(<audioclientactivationparams.h>)
#include <audioclientactivationparams.h>
#endif

namespace eq {
// Some MinGW versions omit this SDK header. Match the documented 3 x 32-bit ABI.
// https://learn.microsoft.com/windows/win32/api/audioclientactivationparams/
#ifndef VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK
constexpr wchar_t VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK[]=L"VAD\\Process_Loopback";
constexpr DWORD AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK=1;
constexpr DWORD PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE=0;
struct AUDIOCLIENT_ACTIVATION_PARAMS {
    DWORD ActivationType;
    struct { DWORD TargetProcessId, ProcessLoopbackMode; } ProcessLoopbackParams;
};
#endif
static_assert(sizeof(AUDIOCLIENT_ACTIVATION_PARAMS)==12);

class Activation final : public IActivateAudioInterfaceCompletionHandler, public IAgileObject {
    std::atomic<ULONG> refs{1};
    Handle done{event(true)};
    HRESULT result=E_PENDING;
    ComPtr<IAudioClient> client;
    AUDIOCLIENT_ACTIVATION_PARAMS data{};
    PROPVARIANT params{};
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (id==__uuidof(IUnknown) || id==__uuidof(IActivateAudioInterfaceCompletionHandler))
            *out=static_cast<IActivateAudioInterfaceCompletionHandler*>(this);
        else if (id==__uuidof(IAgileObject)) *out=static_cast<IAgileObject*>(this);
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override {
        auto n=--refs;
        if (!n) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation* op) override {
        HRESULT hr=E_UNEXPECTED;
        ComPtr<IUnknown> obj;
        result=op->GetActivateResult(&hr,obj.GetAddressOf());
        if (SUCCEEDED(result)) result=hr;
        if (SUCCEEDED(result)) result=obj ? obj.As(&client) : E_POINTER;
        SetEvent(done);
        return S_OK;
    }
    static ComPtr<IAudioClient> open(DWORD pid) {
        require(pid && pid!=GetCurrentProcessId(),"Prozessauswahl ungueltig");
        ComPtr<Activation> cb;
        cb.Attach(new Activation);
        cb->data.ActivationType=AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
        cb->data.ProcessLoopbackParams.TargetProcessId=pid;
        cb->data.ProcessLoopbackParams.ProcessLoopbackMode=PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
        cb->params.vt=VT_BLOB;
        cb->params.blob.cbSize=sizeof(cb->data);
        cb->params.blob.pBlobData=reinterpret_cast<BYTE*>(&cb->data);
        ComPtr<IActivateAudioInterfaceAsyncOperation> op;
        check(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK,
              __uuidof(IAudioClient),&cb->params,cb.Get(),op.GetAddressOf()),"Prozess-Loopback anfordern");
        require(WaitForSingleObject(cb->done,4000)==WAIT_OBJECT_0,"Timeout der Prozessaktivierung");
        check(cb->result,"Prozess-Loopback aktivieren");
        return cb->client;
    }
};

class Input {
    Handle signal{event()};
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> reader;

public:
    unsigned frames=0, silent=0, glitches=0, faultFlags=0;
    explicit Input(const Device& d, DWORD pid)
      : client(Activation::open(pid)) {
        DWORD flags=AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
        WAVEFORMATEX processFormat{WAVE_FORMAT_IEEE_FLOAT,2,d.rate,8*d.rate,8,32,0};
        flags |= AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM;
        check(client->Initialize(AUDCLNT_SHAREMODE_SHARED,flags,0,0,
              &processFormat,nullptr),
              "Prozess-Loopback initialisieren");
        check(client->SetEventHandle(signal),"Capture-Ereignis");
        reader=service<IAudioCaptureClient>(client.Get());
        check(client->Start(),"Capture-Start");
    }
    HANDLE ready() const { return signal; }
    void resetStats() { frames=silent=glitches=0; }
    template<class Receive> void drain(Receive receive) {
        for (int batch=0;batch<32;++batch) {
            BYTE* bytes=nullptr;
            UINT32 n=0;
            DWORD flags=0;
            HRESULT hr=reader->GetBuffer(&bytes,&n,&flags,nullptr,nullptr);
            if (hr==AUDCLNT_S_BUFFER_EMPTY) break;
            check(hr,"Capture-GetBuffer");
            const bool zero=(flags&AUDCLNT_BUFFERFLAGS_SILENT)!=0;
            frames+=n;
            if (zero) silent+=n;
            if (flags & (AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY | AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR))
                {++glitches;faultFlags|=flags;}
            try {
                require(zero || bytes!=nullptr,"Capture-Paket ohne Daten");
                receive(zero?nullptr:bytes,n);
            } catch (...) {
                reader->ReleaseBuffer(n);
                throw;
            }
            check(reader->ReleaseBuffer(n),"Capture-ReleaseBuffer");
            if (!n) break;
        }
    }
    ~Input() { client->Stop(); }
};

} // namespace eq
