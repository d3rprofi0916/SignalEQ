#include "data_paths.hpp"
#include "journal.hpp"
#include "selection.hpp"
#include <cassert>
#include <iostream>

using namespace eq;
static void put(const fs::path& file,const std::string& data){
    fs::create_directories(file.parent_path());
    std::ofstream out(file,std::ios::binary);
    out<<data;
    assert(out.good());
}
static std::string get(const fs::path& file){
    std::ifstream in(file,std::ios::binary);
    assert(in.good());
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
int main(){
    auto root=fs::path("Test-AppData-Ä")/std::to_string(ticksMs());
    assert(!fs::exists(root));
    fs::create_directories(root);
    DataPaths data(root);
    auto old=root/"SpotifyEQ";
    assert(data.dir==root/"SignalEQ" && data.logs==data.dir/"Diagnose");
    assert(data.prepare(false)==data.profile && !fs::exists(old));
    assert(data.loadLanguage()==Language::english && !fs::exists(data.dir));
    Book book;
    book.volume=-15;
    book.add("Kopfhörer",{});
    book.profile().shape.pre=-5;
    Selection route{"exe:C:\\Musik\\Spotify.exe","digital","phones",true,true};
    auto archive=route.save()+"\n"+book.save();
    put(old/"profile.speq",archive);
    put(old/"Diagnose/Diagnose.log","alt");
    put(old/"Diagnose/Diagnose-vorher.log","vorher");
    assert(get(data.prepare(true))==archive && !fs::exists(data.dir));
    assert(data.loadLanguage()==Language::german && !fs::exists(data.dir));
    auto moved=get(data.prepare(false));
    assert(data.loadLanguage()==Language::german);
    for(auto choice:{Language::english,Language::german}){
        put(data.languageFile,languageCode(choice));
        assert(DataPaths(root).loadLanguage()==choice && get(data.profile)==archive);
    }
    put(data.languageFile,"en-invalid");
    assert(data.loadLanguage()==Language::german);
    put(data.languageFile,"en");
    assert(moved==archive && !fs::exists(old));
    auto n=moved.find('\n');
    assert(Selection::parse(moved.substr(0,n))==route);
    assert(Book::load(moved.substr(n+1)).save()==book.save());
    assert(get(data.logs/"Diagnose.log")=="alt" && get(data.logs/"Diagnose-vorher.log")=="vorher");
    assert(data.prepare(false)==data.profile);
    Journal log;
    log.start(data.logs);log.finish();
    assert(get(data.logs/"Diagnose.log").find("alt")==0 && !fs::exists(old));

    auto current=get(data.logs/"Diagnose.log");
    auto backup=data.dir/"Altbestand";
    put(backup/"profile.speq","ältere Sicherung");
    put(old/"profile.speq","anderes Profil");
    put(old/"Diagnose/Diagnose.log","altes Log");
    put(old/"Diagnose/eigene.txt","unverändert");
    assert(get(data.prepare(true))==archive && fs::exists(old/"profile.speq"));
    assert(get(data.prepare(false))==archive);
    assert(get(backup/"profile.speq")=="ältere Sicherung");
    assert(get(backup/"1-profile.speq")=="anderes Profil");
    assert(get(backup/"Diagnose.log")=="altes Log");
    assert(get(data.logs/"Diagnose.log")==current);
    assert(get(old/"Diagnose/eigene.txt")=="unverändert");
    assert(get(data.prepare(false))==archive && !fs::exists(backup/"2-profile.speq"));

    // A prior test session can already have created a new log directory.
    DataPaths partial(root/"partial");
    put(root/"partial/SpotifyEQ/profile.speq",archive);
    put(partial.logs/"Diagnose.log","Test");
    assert(get(partial.prepare(false))==archive && get(partial.logs/"Diagnose.log")=="Test");
    assert(!fs::exists(root/"partial/SpotifyEQ"));
#ifndef _WIN32
    fs::create_directory_symlink(fs::absolute(data.dir),root/"partial/SpotifyEQ");
    try{partial.prepare(false);assert(false);}catch(const std::runtime_error&){}
    assert(get(data.profile)==archive);
#endif
    std::cout<<"AppData OK: upgrade, profiles, routes, logs, test mode, conflicts, partial migration and repeat launch\n";
}
