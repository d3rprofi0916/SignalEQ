#pragma once
#include "dsp.hpp"
#include <sstream>
#include <cctype>
#include <iomanip>
#include <locale>
#include <deque>
#include <cstdlib>

namespace eq {
inline std::string trim(std::string s){
    auto start=s.find_first_not_of(" \t\r\n");
    if(start==s.npos)return {};
    return s.substr(start,s.find_last_not_of(" \t\r\n")-start+1);
}
inline std::string upper(std::string s){
    for(char& c:s) c=char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
inline double number(std::string s) {
    std::replace(s.begin(),s.end(),',','.');
    std::istringstream input(s); input.imbue(std::locale::classic());
    double x=0;
    require(bool(input>>x) && input.eof() && std::isfinite(x),"Ungueltige Zahl");
    return x;
}
inline std::string apo(const Shape& shape){
    shape.validate();
    std::ostringstream s; s.imbue(std::locale::classic());
    s<<std::setprecision(15)<<"Preamp: "<<shape.pre<<" dB\n";
    for(int i=0;i<shape.count;++i){
        auto b=shape.band[i];
        s<<"Filter "<<i+1<<": "<<(b.on?"ON ":"OFF ")<<codes[b.type]<<" Fc "<<b.hz<<" Hz";
        if(b.gainable()) s<<" Gain "<<b.gain<<" dB";
        s<<" Q "<<b.q<<"\n";
    }
    return s.str();
}
inline Shape parseApo(std::string text) {
    require(text.size()<=262144 && text.find('\0')==std::string::npos,"APO-Datei muss kleiner als 256 KiB und UTF-8 sein");
    if(text.rfind("\xef\xbb\xbf",0)==0) text.erase(0,3);
    std::istringstream lines(text);
    Shape shape;
    std::string line; int row=0; bool hadPre=false;
    try {
        while(std::getline(lines,line)) {
            ++row;
            line=upper(trim(line.substr(0,line.find('#'))));
            if(line.empty())continue;
            auto cut=line.find(':');
            require(cut!=line.npos,"Doppelpunkt fehlt");
            std::string key=trim(line.substr(0,cut));
            std::istringstream args(line.substr(cut+1));
            auto token=[&](){std::string t;args>>t;return t;};
            if(key=="PREAMP"){
                require(!hadPre,"Mehrere Preamp-Zeilen");
                hadPre=true; shape.pre=number(token());
                auto u=token();require((u.empty() || u=="DB") && token().empty(),"Preamp ungueltig");
                continue;
            }
            require(key.rfind("FILTER",0)==0 && trim(key.substr(6)).find_first_not_of("0123456789")==line.npos,
                    "Nur parametrische Filter und Preamp werden unterstuetzt");
            std::string state=token(), kind=token();
            if(state=="OFF" && (kind=="NONE" || kind.empty())) continue;
            require(state=="ON" || state=="OFF","ON/OFF fehlt");
            Band b; b.on=state=="ON"; b.q=std::sqrt(.5);
            if(kind=="LS") kind="LSC";
            if(kind=="HS") kind="HSC";
            if(kind=="LP") kind="LPQ";
            if(kind=="HP") kind="HPQ";
            if(kind=="PEQ") kind="PK";
            b.type=0;
            while(b.type<Kinds && kind!=codes[b.type])++b.type;
            require(b.type<Kinds,"Unbekannter Filtertyp");
            require(token()=="FC","Fc fehlt oder nicht unterstuetzte Flankensteilheit");
            b.hz=number(token());require(token()=="HZ","Hz fehlt");
            if(b.gainable()){
                require(token()=="GAIN","Gain fehlt");
                b.gain=number(token());require(token()=="DB","dB fehlt");
            }
            auto q=token();
            if(!q.empty()) { require(q=="Q","Nur Q als Breitenangabe unterstuetzt"); b.q=number(token()); }
            else require(b.type!=Peak,"Q fehlt");
            require(token().empty(),"Weitere Filterparameter");
            b.validate();
            require(shape.count<capacity,"Mehr als 64 Filter");
            shape.band[shape.count++]=b;
        }
        require(hadPre || shape.count,"Keine Filterdaten");
        shape.validate();
    } catch (const std::exception& e) {
        throw std::runtime_error("Zeile "+std::to_string(row)+": "+e.what());
    }
    return shape;
}

struct Profile {std::string title;Shape shape;};
struct Book {
    std::vector<Profile> items{{"Neutral",{}}};
    int current=0;
    bool enabled=true,limit=true,mute=false,analyzer=true;
    double volume=0;
    Profile& profile(){return items.at(current);}
    Config sound()const{return {items.at(current).shape,volume,enabled,limit,mute};}
    void nameCheck(const std::string& name,int except=-1)const{
        require(!trim(name).empty() && name.size()<=96,"Profilname fehlt oder zu lang");
        for(auto c:name) require(static_cast<unsigned char>(c)>=32,"Profilname enthaelt Steuerzeichen");
        for(int i=0;i<int(items.size());++i) if(i!=except)
            require(upper(name)!=upper(items[i].title),"Name ist schon vergeben");
    }
    void add(std::string title,const Shape& shape) {
        title=trim(title);
        nameCheck(title);
        require(items.size()<128,"Maximal 128 Profile");
        shape.validate();items.push_back({title,shape});current=int(items.size())-1;
    }
    void rename(std::string title){title=trim(title);nameCheck(title,current);profile().title=title;}
    void erase(){
        require(items.size()>1,"Mindestens ein Profil erforderlich");
        items.erase(items.begin()+current);current=std::min(current,int(items.size())-1);
    }
    std::string save()const{
        std::ostringstream s;s.imbue(std::locale::classic());
        s<<std::setprecision(17)<<"SPEQ1 "<<current<<" "<<enabled<<" "<<limit<<" "<<mute<<" "
            <<analyzer<<" "<<volume<<" "<<items.size()<<"\n";
        for(auto& p:items){
            const auto& sh=p.shape;
            s<<std::quoted(p.title)<<" "<<sh.pre<<" "<<sh.bypass<<" "<<sh.count<<"\n";
            for(int i=0;i<sh.count;++i){
                auto b=sh.band[i];
                s<<b.type<<" "<<b.hz<<" "<<b.gain<<" "<<b.q<<" "<<b.on<<"\n";
            }
        }
        return s.str();
    }
    static Book load(const std::string& input){
        Book book;
        book.items.clear();
        std::istringstream s(input);s.imbue(std::locale::classic());
        int cur=0,n=0;std::string format;
        require(bool(s>>format>>cur>>book.enabled>>book.limit>>book.mute>>book.analyzer>>book.volume>>n)
            && format=="SPEQ1" && n>0 && n<=128 && cur>=0 && cur<n,"Profilarchiv ungueltig");
        for(int i=0;i<n;++i){
            Shape sh;std::string name;
            require(bool(s>>std::quoted(name)>>sh.pre>>sh.bypass>>sh.count) && sh.count>=0 && sh.count<=capacity,
                    "Profilkopf ungueltig");
            for(int k=0;k<sh.count;++k){
                auto& b=sh.band[k];
                require(bool(s>>b.type>>b.hz>>b.gain>>b.q>>b.on),"Filter unvollstaendig");
            }
            book.add(name,sh);
        }
        std::string extra;require(!(s>>extra),"Unbekannte Daten");
        book.current=cur;book.sound().validate();
        return book;
    }
};
class History {
    std::deque<Config> back,next;
    bool grouping=false;
    static void set(Book& b,const Config& c) {
        b.profile().shape=c.shape;b.volume=c.volume;b.enabled=c.enabled;b.mute=c.mute;b.limit=c.limit;
    }
public:
    bool undoable()const{return !back.empty();}
    bool redoable()const{return !next.empty();}
    void reset(){back.clear();next.clear();grouping=false;}
    void remember(const Config& before,bool continuous=false){
        if(!grouping){back.push_back(before);if(back.size()>100)back.pop_front();}
        grouping=continuous;next.clear();
    }
    void finish(){grouping=false;}
    void undo(Book& b){if(undoable()){next.push_back(b.sound()); set(b,back.back());back.pop_back();finish();}}
    void redo(Book& b){if(redoable()){back.push_back(b.sound());set(b,next.back());next.pop_back();finish();}}
};
} // namespace eq
