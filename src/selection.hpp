#pragma once
#include "profiles.hpp"

namespace eq {
// Persist stable endpoint IDs and app identity, never menu indexes or PIDs.
struct Selection {
    std::string app,input,output;
    bool enabled=false,assign=false;
    bool operator==(const Selection& s)const{
        return app==s.app && input==s.input && output==s.output && enabled==s.enabled && assign==s.assign;
    }
    void validate()const{
        require((!enabled || !app.empty()) && app.find_first_of("\r\n\0",0,3)==app.npos &&
            input.find_first_of("\r\n\0",0,3)==input.npos && output.find_first_of("\r\n\0",0,3)==output.npos,
            "Ungültige Quell-App oder Gerätekennung");
        if(!enabled)return;
        require(!input.empty() && !output.empty(),"Beide Ausgänge auswählen.");
        require(input!=output,"Quell- und Wiedergabeausgang müssen verschieden sein.");
    }
    static Selection parse(const std::string& line){
        Selection s;
        std::istringstream in(line);
        std::string tag,extra;
        // Route1 wrote the playback device first.
        in>>tag>>s.enabled>>std::quoted(s.output)>>std::quoted(s.input);
        if(tag=="Route2")in>>std::quoted(s.app)>>s.assign;
        else if(s.enabled)s.app="spotify"; // legacy routes implied this identity
        if(!s.enabled)s.app.clear();
        require((tag=="Route1" || tag=="Route2") && in && !(in>>extra),"Gerätezuordnung ungültig");
        s.validate();return s;
    }
    std::string save()const{
        validate();
        std::ostringstream line;
        line<<"Route2 "<<enabled<<" "<<std::quoted(output)<<" "<<std::quoted(input)<<" "<<std::quoted(app)<<" "<<assign;
        return line.str();
    }
};
struct Option {
    std::string id,label;
    bool standard=false;
};
inline std::string appName(const std::string& id){
    if(id=="spotify")return "Spotify.exe"; // legacy selection
    return id.substr(id.find_last_of("\\|")+1);
}
inline const Option* lookup(const std::vector<Option>& options,const std::string& id){
    for(auto& o:options)if(o.id==id)return &o;
    return nullptr;
}
inline void validateDevices(const Selection& route,const std::vector<Option>& devices){
    route.validate();
    auto input=lookup(devices,route.input);
    require(input && lookup(devices,route.output),"Ausgang nicht verfügbar. Geräte prüfen.");
    require(!input->standard,"Quell-Ausgang darf kein Windows-Standardgerät sein.");
}
}
