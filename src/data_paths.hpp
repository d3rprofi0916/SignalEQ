#pragma once
#include "language.hpp"
#include <filesystem>
#include <fstream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif

namespace eq {
namespace fs=std::filesystem;
class DataPaths {
    fs::path legacy;
    static bool present(const fs::path& path,bool directory){
#ifdef _WIN32
        auto flags=GetFileAttributesW(path.c_str());
        if(flags==INVALID_FILE_ATTRIBUTES){
            auto error=GetLastError();
            if(error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND)return false;
            throw std::runtime_error("Lokale SignalEQ-Daten nicht lesbar.");
        }
        if(!(flags&FILE_ATTRIBUTE_REPARSE_POINT) && bool(flags&FILE_ATTRIBUTE_DIRECTORY)==directory)return true;
#else
        auto status=fs::symlink_status(path);
        if(!fs::exists(status))return false;
        if(directory?fs::is_directory(status):fs::is_regular_file(status))return true;
#endif
        throw std::runtime_error("Unerwarteter Dateityp oder Verknüpfung im lokalen Datenordner.");
    }
    void migrateFile(const fs::path& relative)const{
        auto from=legacy/relative,to=dir/relative;
        if(!present(from,false))return;
        if(present(to,false)){
            // Preserve both histories without replacing a current file or an earlier backup.
            auto backup=dir/"Altbestand";
            if(!present(backup,true))fs::create_directory(backup);
            to=backup/relative.filename();
            for(unsigned i=1;present(to,false);++i)
                to=backup/(std::to_string(i)+"-"+relative.filename().string());
        }
        if(!present(to.parent_path(),true))fs::create_directory(to.parent_path());
#ifdef _WIN32
        // Same-volume move. No overwrite, even if a destination appeared meanwhile.
        if(!MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Übernahme der lokalen Daten fehlgeschlagen. Alte Version schließen und erneut starten.");
#else
        fs::rename(from,to);
#endif
    }
public:
    const fs::path dir,profile,logs,languageFile;
    explicit DataPaths(const fs::path& local)
        :legacy(local/"SpotifyEQ"),dir(local/"SignalEQ"),profile(dir/"profile.speq"),logs(dir/"Diagnose"),
         languageFile(dir/"language.txt"){
        if(local.empty())throw std::runtime_error("Lokaler App-Ordner fehlt");
    }
    // Read before startup prompts, without moving profiles or creating files.
    Language loadLanguage()const{
        bool exists=present(dir,true);
        if(exists && present(languageFile,false)){
            std::ifstream in(languageFile,std::ios::binary);
            char code[3]{};
            in.read(code,sizeof code);
            std::string_view saved(code,in.gcount());
            if(saved=="en")return Language::english;
            if(saved=="de")return Language::german;
        }
        bool existing=(exists && present(profile,false)) ||
                      (present(legacy,true) && present(legacy/"profile.speq",false));
        return existing?Language::german:Language::english;
    }
    // A test run reads the old profile in place. Its log still goes to SignalEQ.
    fs::path prepare(bool testing)const{
        const bool hasDir=present(dir,true);
        present(logs,true);
        const bool hasProfile=present(profile,false);
        if(!present(legacy,true))return profile;
        if(testing){
            if(!hasProfile && present(legacy/"profile.speq",false))return legacy/"profile.speq";
            return profile;
        }
        if(!hasDir)fs::create_directory(dir);
        migrateFile("profile.speq");
        auto oldLogs=legacy/"Diagnose";
        std::error_code ignored;
        if(present(oldLogs,true)){
            migrateFile(fs::path("Diagnose")/"Diagnose.log");
            migrateFile(fs::path("Diagnose")/"Diagnose-vorher.log");
            fs::remove(oldLogs,ignored); // succeeds only for an empty directory
        }
        fs::remove(legacy,ignored);
        return profile;
    }
};
}
