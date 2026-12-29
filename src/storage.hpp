#pragma once
#include "engine.hpp"
#include "startup.hpp"
#include "data_paths.hpp"
#include <commdlg.h>

namespace eq {
inline std::wstring executable(){
    wchar_t file[32768];
    DWORD n=GetModuleFileNameW(nullptr,file,32768);
    win(n>0 && n<32768,"Programmpfad lesen");
    return {file,n};
}
inline std::string readText(const std::wstring& name,size_t maximum) {
    HANDLE h=CreateFileW(name.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,nullptr);
    win(h!=INVALID_HANDLE_VALUE,"Datei öffnen");
    Handle holder(h); LARGE_INTEGER size{};
    win(GetFileSizeEx(h,&size),"Dateigröße lesen");
    require(size.QuadPart>0 && size.QuadPart<=(LONGLONG)maximum,"Datei ist leer oder zu groß");
    std::string bytes(size_t(size.QuadPart),'\0');
    DWORD n=0;
    win(ReadFile(h,bytes.data(),DWORD(bytes.size()),&n,nullptr) && n==bytes.size(),"Datei lesen");
    (void)wide(bytes);
    return bytes;
}
inline void writeText(const std::wstring& name,const std::string& bytes){
    // Use a new adjacent file. An existing file or link with this name is never opened for writing.
    auto tmp=name+L".speq-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    win(h!=INVALID_HANDLE_VALUE,"Temporäre Datei erstellen");
    try {
        {
            Handle holder(h);DWORD n=0;
            win(WriteFile(h,bytes.data(),DWORD(bytes.size()),&n,nullptr) && n==bytes.size(),"Datei schreiben");
            win(FlushFileBuffers(h),"Datei sichern");
        }
        win(MoveFileExW(tmp.c_str(),name.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH),"Datei übernehmen");
    } catch(...) {DeleteFileW(tmp.c_str());throw;}
}
inline std::wstring selectFile(HWND owner,bool save){
    wchar_t path[32768]{};
    if(save)std::wcscpy(path,tr(L"Profil.txt",L"Profile.txt"));
    OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=owner;
    dialog.lpstrFilter=L"Equalizer APO (*.txt)\0*.txt\0\0";dialog.lpstrFile=path;
    dialog.nMaxFile=32768;dialog.lpstrDefExt=L"txt";
    dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_DONTADDTORECENT|
        (save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(save?GetSaveFileNameW(&dialog):GetOpenFileNameW(&dialog)){
        std::wstring result(path);
        if(save)require(result.size()>4 && lower(result.substr(result.size()-4))==L".txt","Bitte als .txt speichern");
        return result;
    }
    require(!CommDlgExtendedError(),"Dateiauswahl fehlgeschlagen");
    return {};
}
struct Storage {
    DataPaths data{envPath(L"LOCALAPPDATA")};
    std::wstring path=executable();
    static constexpr wchar_t key[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    static constexpr wchar_t value[]=L"SignalEQ",legacy[]=L"SpotifyEQ.Realtek";
    StartupValue startupEntry(const wchar_t* name) const {
        wchar_t data[32768]{};DWORD len=sizeof(data);
        auto r=RegGetValueW(HKEY_CURRENT_USER,key,name,RRF_RT_REG_SZ|RRF_NOEXPAND,nullptr,data,&len);
        if(r==ERROR_FILE_NOT_FOUND || r==ERROR_PATH_NOT_FOUND)return {};
        require(r==ERROR_SUCCESS && len>=sizeof(wchar_t) && len%sizeof(wchar_t)==0 &&
                (std::wcslen(data)+1)*sizeof(wchar_t)==len,"Autostart nicht eindeutig lesbar.");
        return std::wstring(data);
    }
    static bool sameCommand(const std::wstring& a,const std::wstring& b){
        return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_EQUAL;
    }
    StartupEntries entries() const {return {startupEntry(value),startupEntry(legacy)};}
    void writeStartup(const StartupValue& next,const StartupEntries& old)const{
        if(next){
            require(!startupPath(*next,false,true).empty() || !startupPath(*next,false,false).empty(),
                "SignalEQ.exe für den Windows-Start verwenden. Pfad eventuell zu lang.");
            auto r=RegSetKeyValueW(HKEY_CURRENT_USER,key,value,REG_SZ,next->c_str(),DWORD((next->size()+1)*sizeof(wchar_t)));
            require(r==ERROR_SUCCESS,"Autostart konnte nicht gespeichert werden");
            if(old.legacy){
                try{
                    require(entries()==StartupEntries{next,old.legacy} &&
                        RegDeleteKeyValueW(HKEY_CURRENT_USER,key,legacy)==ERROR_SUCCESS,"Alter Autostart konnte nicht entfernt werden");
                }catch(...){
                    if(startupEntry(value)==next)RegDeleteKeyValueW(HKEY_CURRENT_USER,key,value);
                    throw;
                }
            }
        }else if(old.current)
            require(RegDeleteKeyValueW(HKEY_CURRENT_USER,key,value)==ERROR_SUCCESS,"Autostart konnte nicht entfernt werden");
        require(entries()==StartupEntries{next,{}},"Autostart konnte nicht bestätigt werden");
    }
    template<class Confirm> StartupMode startup(bool test,bool unattended,Confirm confirm) const {
        return startupMode(test,unattended,path,[&]{return entries();},sameCommand,confirm,
            [&](const std::wstring& next,const StartupEntries& old){writeStartup(next,old);});
    }
    void autorun(bool enabled,bool tray=false) const {
        auto old=entries();
        require(!old.legacy && (!old.current || sameCommand(*old.current,startupCommand(path,true)) ||
            sameCommand(*old.current,startupCommand(path,false))),"Autostartpfad geändert. SignalEQ neu starten.");
        writeStartup(enabled?StartupValue{startupCommand(path,tray)}:StartupValue{},old);
    }
    void load(Book& book,Shared& shared,bool testing) const{
        const auto file=data.prepare(testing);
        if(GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES){
            auto ec=GetLastError();
            if(ec==ERROR_PATH_NOT_FOUND || ec==ERROR_FILE_NOT_FOUND)return;
        }
        auto bytes=readText(file.wstring(),2*1024*1024);
        auto n=bytes.find('\n');
        require(n!=bytes.npos,"Einstellungen unvollständig");
        auto route=Selection::parse(bytes.substr(0,n));
        book=Book::load(bytes.substr(n+1));shared.select(route);
    }
    void save(const Book& book,const Selection& route)const{
        win(CreateDirectoryW(data.dir.c_str(),nullptr) || GetLastError()==ERROR_ALREADY_EXISTS,"Profilordner anlegen");
        // Remember the first-run default before this becomes an existing profile.
        if(GetFileAttributesW(data.languageFile.c_str())==INVALID_FILE_ATTRIBUTES)saveLanguage(language);
        writeText(data.profile.wstring(),route.save()+"\n"+book.save());
    }
    void saveLanguage(Language choice)const{
        win(CreateDirectoryW(data.dir.c_str(),nullptr) || GetLastError()==ERROR_ALREADY_EXISTS,"Profilordner anlegen");
        writeText(data.languageFile.wstring(),languageCode(choice));
    }
    void remove() const {
        autorun(false);
        if(!DeleteFileW(data.profile.c_str())){
            DWORD err=GetLastError();
            require(err==ERROR_FILE_NOT_FOUND || err==ERROR_PATH_NOT_FOUND,"Profilarchiv konnte nicht entfernt werden");
        }
        if(!DeleteFileW(data.languageFile.c_str())){
            DWORD err=GetLastError();
            require(err==ERROR_FILE_NOT_FOUND || err==ERROR_PATH_NOT_FOUND,"Spracheinstellung konnte nicht entfernt werden");
        }
        auto logs=data.logs.wstring();
        auto flags=GetFileAttributesW(logs.c_str());
        if(flags!=INVALID_FILE_ATTRIBUTES && !(flags&FILE_ATTRIBUTE_REPARSE_POINT)){
            for(auto name:{L"\\Diagnose.log",L"\\Diagnose-vorher.log"}){
                if(!DeleteFileW((logs+name).c_str()))
                    require(GetLastError()==ERROR_FILE_NOT_FOUND,"Log konnte nicht entfernt werden");
            }
            RemoveDirectoryW(logs.c_str());
        }
        RemoveDirectoryW(data.dir.c_str()); // only if empty
    }
};
}
