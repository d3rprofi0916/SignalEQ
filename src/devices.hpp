#pragma once
#include "windows_audio.hpp"
#include "selection.hpp"
#include <propsys.h>
#include <cwctype>

namespace eq {
inline std::string utf8(const std::wstring& s) {
    if(s.empty()) return {};
    std::string out(WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr),'\0');
    WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),out.data(),int(out.size()),nullptr,nullptr);
    return out;
}
inline std::wstring wide(const std::string& s) {
    if(s.empty())return {};
    std::wstring out(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0),0);
    require(!out.empty(),"Text ist nicht UTF-8");
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),out.data(),int(out.size()));
    return out;
}
inline std::wstring envPath(const wchar_t* name) {
    wchar_t buffer[32768];
    auto n=GetEnvironmentVariableW(name,buffer,32768);
    return n && n<32768 ? std::wstring(buffer,n):L"";
}
struct Property {
    PROPVARIANT value{};
    Property(IPropertyStore* store,REFPROPERTYKEY key) { store->GetValue(key,&value); }
    Property(const Property&)=delete;
    ~Property() { PropVariantClear(&value); }
    std::wstring text() const {
        return value.vt==VT_LPWSTR && value.pwszVal ? value.pwszVal:L"";
    }
};
inline std::wstring lower(std::wstring v) {
    for (auto& ch:v) ch=std::towlower(ch);
    return v;
}
struct Description {
    std::wstring id,title;
    explicit Description(IMMDevice* ep) {
        LPWSTR name=nullptr;
        check(ep->GetId(&name),"Geraetekennung");
        std::unique_ptr<wchar_t,FreeCom> hold(name);
        id=name;
        ComPtr<IPropertyStore> store;
        check(ep->OpenPropertyStore(STGM_READ,store.GetAddressOf()),"Geraeteeigenschaften");
        constexpr PROPERTYKEY friendly={{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
        title=Property(store.Get(),friendly).text();
        if(title.empty())title=id;
    }
};
struct Choice {
    std::wstring output,input;
    std::array<std::wstring,3> defaults;
};
inline std::array<std::wstring,3> defaults(const Device& d) {
    return {d.current(eConsole),d.current(eMultimedia),d.current(eCommunications)};
}
inline void unchanged(const Device& output,const Device& input,const Choice& choice) {
    require(defaults(output)==choice.defaults,"Eine Standardrolle wurde extern geändert");
    for(auto dev:{&output,&input}) {
        DWORD state=0;
        check(dev->device->GetState(&state),"Gerät prüfen");
        require(state==DEVICE_STATE_ACTIVE,"Ausgang nicht mehr verfügbar");
    }
}
inline Choice choose(const Device& output,const Device& input){
    Choice choice{output.id,input.id,defaults(output)};
    require(choice.input!=choice.output,"Zwei verschiedene Ausgänge wählen.");
    for(auto& id:choice.defaults)require(id!=choice.input,"Quell-Ausgang ist Windows-Standardgerät.");
    unchanged(output,input,choice);
    return choice;
}
template<class Visit>void renderDevices(IMMDeviceEnumerator* enumerator,Visit visit){
    ComPtr<IMMDeviceCollection> devices;
    check(enumerator->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,devices.GetAddressOf()),"Geräteliste");
    UINT count=0;check(devices->GetCount(&count),"Gerätezahl");
    for(UINT i=0;i<count;++i) {
        ComPtr<IMMDevice> ep;
        check(devices->Item(i,ep.GetAddressOf()),"Audioendpunkt");
        visit(ep.Get());
    }
}
} // namespace eq
