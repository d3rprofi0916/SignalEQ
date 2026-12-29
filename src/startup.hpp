#pragma once
#include <optional>
#include <stdexcept>
#include <string>

namespace eq {
using StartupValue=std::optional<std::wstring>;
enum class StartupMode { off,window,tray,testing };
inline wchar_t asciiLower(wchar_t c){
    return c>=L'A' && c<=L'Z' ? wchar_t(c-L'A'+L'a'):c;
}
inline std::wstring startupCommand(const std::wstring& path,bool tray){
    return L"\""+path+(tray?L"\" --tray":L"\" --startup");
}
// Only recognize commands written by the corresponding version.
inline std::wstring startupPath(const std::wstring& cmd,bool legacy,bool tray){
    const std::wstring suffix=tray?L"\" --tray":L"\" --startup";
    const std::wstring name=legacy?L"\\spotify-eq.exe":L"\\signaleq.exe";
    if(cmd.size()<=suffix.size()+name.size()+1 || cmd.size()>=260 ||
        cmd.front()!=L'"' || cmd.compare(cmd.size()-suffix.size(),suffix.size(),suffix)!=0)return {};
    auto path=cmd.substr(1,cmd.size()-suffix.size()-1);
    auto drive=asciiLower(path[0]);
    if(!(drive>=L'a' && drive<=L'z' && path[1]==L':' && path[2]==L'\\') &&
       path.compare(0,2,L"\\\\")!=0)return {};
    for(auto c:path)if(c<L' ' || c==L'"' || c==L'|' || c==L'<' || c==L'>')return {};
    for(size_t i=0;i<name.size();++i)
        if(asciiLower(path[path.size()-name.size()+i])!=name[i])return {};
    return path;
}
struct StartupEntries{
    StartupValue current,legacy;
    bool operator==(const StartupEntries& v)const{return current==v.current && legacy==v.legacy;}
};
template<class Read,class Equal,class Confirm,class Write>
StartupMode startupMode(bool test,bool unattended,const std::wstring& path,
                        Read read,Equal equal,Confirm confirm,Write write){
    if(test)return StartupMode::testing;
    auto saved=read();
    if(!saved.current && !saved.legacy)return StartupMode::off;
    const bool old=bool(saved.legacy);
    auto& cmd=old?*saved.legacy:*saved.current;
    auto from=startupPath(cmd,old,true);
    bool tray=!from.empty();
    if(!tray && !old)from=startupPath(cmd,false,false);
    auto next=startupCommand(path,tray);
    if((old && saved.current) || from.empty() || startupPath(next,false,tray).empty())
        throw std::runtime_error("Autostart nicht eindeutig zuordenbar. Einträge bleiben erhalten. Testmodus aktiv.");
    auto mode=tray?StartupMode::tray:StartupMode::window;
    if(!old && equal(cmd,next))return mode;
    if(unattended || !confirm(from,path))return StartupMode::testing;
    if(!(read()==saved))throw std::runtime_error("Autostart wurde zwischenzeitlich geändert. SignalEQ neu öffnen.");
    write(next,saved);
    if(!(read()==StartupEntries{next,{}}))throw std::runtime_error("Neuer Autostartpfad konnte nicht bestätigt werden.");
    return mode;
}
}
