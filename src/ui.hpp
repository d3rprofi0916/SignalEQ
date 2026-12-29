#pragma once
#include "shared.hpp"
#include "language.hpp"
#include <imgui.h>
#include <cstdio>
#include <map>
#include <cstring>

namespace eq {
namespace im = ImGui;
constexpr ImU32 color(unsigned rgb,unsigned a=255){
    return IM_COL32(rgb>>16,(rgb>>8)&255,rgb&255,a);
}
constexpr auto mint=color(0x62edc1),ink=color(0x101419),base=color(0x0d1014),
    panel=color(0x151a21),tile=color(0x202731),muted=color(0x9ca9ba),
    faint=color(0x718094),white=color(0xf1f5fb),line=color(0x2a333f),
    sky=color(0x83aaff),danger=color(0xff867f);
inline ImVec4 rgba(ImU32 x){return im::ColorConvertU32ToFloat4(x);}
template<class...Args> std::string fmt(const char* template_,Args...args) {
    char buffer[512];std::snprintf(buffer,sizeof buffer,template_,args...);return buffer;
}
enum class Action { none,load,save,arm,retry,refresh,minimize,languageChanged,autostart,checkRoute,folder,mark,exit };
struct Fonts {
    ImFont *main,*bold,*small,*title;
    void load(const char* regular,const char* semibold,float scale){
        auto atlas=im::GetIO().Fonts;
        auto font=[&](const char* path,float size){
            auto f=atlas->AddFontFromFileTTF(path,size*scale);
            return f?f:atlas->AddFontDefault();
        };
        main=font(regular,16);bold=font(semibold,16);small=font(regular,14);title=font(semibold,23);
        auto& s=im::GetStyle();
        im::StyleColorsDark();
        s.Colors[ImGuiCol_TitleBgActive]=rgba(tile);
        s.Colors[ImGuiCol_ModalWindowDimBg]=rgba(color(0x040608,185));
        s.Colors[ImGuiCol_TextDisabled]=rgba(muted);
        s.FrameRounding=6;s.PopupRounding=10;s.WindowRounding=12;s.GrabRounding=6;
        s.WindowPadding={14,14};s.FramePadding={10,7};s.ItemSpacing={8,7};s.ScrollbarSize=11;
        s.Colors[ImGuiCol_PopupBg]=rgba(panel);s.Colors[ImGuiCol_WindowBg]=rgba(panel);
        s.Colors[ImGuiCol_Text]=rgba(white);s.Colors[ImGuiCol_Border]=rgba(line);
        s.Colors[ImGuiCol_FrameBg]=rgba(tile);s.Colors[ImGuiCol_FrameBgHovered]=rgba(color(0x2b3541));
        s.Colors[ImGuiCol_FrameBgActive]=rgba(color(0x30414d));
        for(auto c:{ImGuiCol_Button,ImGuiCol_Header})s.Colors[c]=rgba(tile);
        for(auto c:{ImGuiCol_ButtonHovered,ImGuiCol_HeaderHovered})s.Colors[c]=rgba(color(0x304253));
        for(auto c:{ImGuiCol_ButtonActive,ImGuiCol_HeaderActive})s.Colors[c]=rgba(color(0x325951));
        s.Colors[ImGuiCol_CheckMark]=s.Colors[ImGuiCol_SliderGrab]=rgba(mint);
        s.Colors[ImGuiCol_SliderGrabActive]=rgba(white);
        s.ScaleAllSizes(scale);
    }
};
class Editor {
public:
    Book book;
    Fonts fonts{};
    History history;
    Status status;
    bool testing=false,armed=false,automatic=false,dirty=false,openSetup=false,openError=false;
    Selection current,draft;
    std::vector<Option> devices,apps;
    bool isolated=false,minimized=false,closeSetup=false;
    std::string error;
    std::string_view notices;
    Action action=Action::none;
    int selected=-1;
    float scale=1;
    bool needsSave=false;
    void notify(std::string text){error=std::move(text);openError=true;}
    void changed(){dirty=true;needsSave=true;}
    void switched(){selected=book.profile().shape.count?0:-1;history.reset();changed();scroll=true;}
    void toggleEQ(){history.remember(book.sound());book.enabled=!book.enabled;changed();}
    void importShape(const Shape& shape){
        std::string title="Import";
        for(int i=1;i<=128;++i){
            bool used=false;for(auto& p:book.items)if(upper(p.title)==upper(title))used=true;
            if(!used)break;
            title=fmt("Import %d",i+1);
        }
        book.add(title,shape);switched();
    }
private:
    ImDrawList* dl=nullptr;
    float width=0,height=0,range=18;
    bool scroll=false,historyAction=false;
    int dragging=-1,dialog=0;
    char title[100]{};
    float level[2]{-90,-90},hold=0;
    std::vector<float> bins;
    double lastFFT=-1;
    ImVec2 point(float x,float y)const{return {x*scale,y*scale};}
    void cursor(float x,float y){im::SetCursorScreenPos(point(x,y));}
    void rect(float x,float y,float w,float h,ImU32 col,float radius=0){
        dl->AddRectFilled(point(x,y),point(x+w,y+h),col,radius*scale);
    }
    void stroke(float x,float y,float x2,float y2,ImU32 col,float weight=1){
        dl->AddLine(point(x,y),point(x2,y2),col,weight*scale);
    }
    void text(float x,float y,const std::string& str,ImU32 col=white,ImFont* f=nullptr,float align=0) {
        if(!f)f=fonts.main;
        float offset=align*f->CalcTextSizeA(f->FontSize,1.e6f,0,str.c_str()).x;
        dl->AddText(f,f->FontSize,ImVec2(x*scale-offset,y*scale),col,str.c_str());
    }
    bool btn(const char* id,const char* label,float x,float y,float w,bool active=false,float h=31){
        cursor(x,y);
        im::PushID(id);
        im::PushStyleColor(ImGuiCol_Button,active?mint:tile);
        im::PushStyleColor(ImGuiCol_ButtonHovered,active?color(0x83ffda):color(0x324052));
        im::PushStyleColor(ImGuiCol_ButtonActive,active?color(0x34cda0):color(0x3c4656));
        im::PushStyleColor(ImGuiCol_Text,active?ink:white);
        bool hit=im::Button(label,point(w,h));
        im::PopStyleColor(4);im::PopID();return hit;
    }
    bool switcher(const char* id,bool& value,float x,float y){
        cursor(x,y);bool hit=im::InvisibleButton(id,point(36,20));
        if(hit)value=!value;
        rect(x,y,36,20,value?mint:color(0x445164),10);
        dl->AddCircleFilled(point(x+(value?26:10),y+10),7*scale,value?ink:white);
        return hit;
    }
    void request(int d){
        dialog=d;title[0]=0;
        if(d==2)std::snprintf(title,sizeof title,"%s",book.profile().title.c_str());
        im::OpenPopup("###profile");
    }
    void toolbar(){
        rect(0,0,width,72,panel);stroke(0,71,width,71,line);
        float lengths[]={12,22,32,18,26};
        for(int i=0;i<5;++i)rect(25+i*6,36-lengths[i]/2,3,lengths[i],mint,1.5f);
        text(69,23,testing?"SignalEQ · Test":"SignalEQ " SIGNALEQ_VERSION,testing?mint:white,fonts.title);
        float x=220, span=std::min(250.f,width-825);
        cursor(x,20);im::SetNextItemWidth(span*scale);
        if(im::BeginCombo("##profiles",book.profile().title.c_str())){
            for(int i=0;i<int(book.items.size());++i){
                im::PushID(i);
                bool hit=im::Selectable("##choose",i==book.current,0,point(span-22,22));
                auto p=im::GetItemRectMin();
                im::GetWindowDrawList()->AddText({p.x+4*scale,p.y+4*scale},white,book.items[i].title.c_str());
                if(hit){book.current=i;switched();}
                im::PopID();
            }
            im::EndCombo();
        }
        x+=span+8;
        if(btn("new",tr("Neu","New"),x,20,52))request(1);
        if(btn("manage",tr("Profil","Profile"),x+60,20,68))im::OpenPopup("Verwalten");
        if(im::BeginPopup("Verwalten")){
            if(im::MenuItem(tr("Umbenennen","Rename")))dialog=12;
            if(im::MenuItem(tr("Als Kopie speichern","Save a copy")))dialog=13;
            if(im::MenuItem(tr("Profil löschen","Delete profile"),nullptr,false,book.items.size()>1))dialog=14;
            im::Separator();
            if(im::MenuItem(tr("APO-Profil importieren ...","Import APO profile ...")))action=Action::load;
            if(im::MenuItem(tr("APO-Profil exportieren ...","Export APO profile ...")))action=Action::save;
            im::TextDisabled("%s",testing?tr("Im Test werden Änderungen nicht gespeichert.","Changes are not saved in test mode."):tr("Änderungen werden automatisch gespeichert.","Changes are saved automatically."));
            im::EndPopup();
        }
        if(dialog>=10)request(dialog-10);
        x=width-410;
        im::BeginDisabled(!history.undoable());
        bool undo=btn("undo",tr("Zurück","Undo"),x,20,76);
        im::EndDisabled();
        im::BeginDisabled(!history.redoable());
        bool redo=btn("redo",tr("Vor","Redo"),x+84,20,54);
        im::EndDisabled();
        auto& io=im::GetIO();
        if(!io.WantTextInput && !im::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId) && io.KeyCtrl){
            undo|=im::IsKeyPressed(ImGuiKey_Z,false);redo|=im::IsKeyPressed(ImGuiKey_Y,false);
        }
        if(undo||redo){if(undo)history.undo(book);else history.redo(book);historyAction=true;changed();}
        if(btn("settings",tr("Einstellungen","Settings"),width-262,20,128))openSetup=true;
        if(btn("power",book.enabled?tr("EQ an","EQ on"):tr("EQ aus","EQ off"),width-122,20,100,book.enabled))book.enabled=!book.enabled;
        im::SetItemTooltip("%s",tr("Vergleich mit dem Original. Die Weiterleitung bleibt aktiv.","Compare with the original sound. Routing stays active."));
    }
    void add(double hz=1000,double gain=0){
        auto& s=book.profile().shape;
        if(s.count>=capacity)return;
        selected=s.count++;s.band[selected]={Peak,hz,gain,1,true};scroll=true;
    }
    void graph(float x,float y,float w,float h){
        auto& s=book.profile().shape;
        rect(x,y,w,h,panel,13);
        text(x+20,y+17,tr("Frequenzgang","EQ response"),white,fonts.bold);
        stroke(x+163,y+25,x+183,y+25,mint,2.6f);text(x+190,y+17,tr("Gesamt","Overall"),muted,fonts.small);
        stroke(x+260,y+25,x+280,y+25,sky,2);text(x+287,y+17,tr("Auswahl","Selected"),muted,fonts.small);
        text(x+w-266,y+17,tr("Spektrum","Spectrum"),muted,fonts.small);
        if(switcher("spectrum",book.analyzer,x+w-195,y+15))changed();
        if(btn("range-", "-",x+w-140,y+11,31,false,28))range=std::max(6.f,range-6);
        text(x+w-86,y+17,fmt("±%.0f",range),muted,fonts.small,.5);
        if(btn("range+", "+",x+w-61,y+11,38,false,28))range=std::min(72.f,range+6);
        float X=x+56,Y=y+54,W=w-82,H=h-95;
        unsigned rate=status.rate;
        double low=10,high=std::min(24000.,rate*.499);
        for(int i=0;i<s.count;++i){
            low=std::min(low,s.band[i].hz);
            high=std::min(rate*.49999,std::max(high,s.band[i].hz*1.04));
        }
        double ratio=std::log(high/low);
        auto xx=[&](double hz){return X+float(W*std::log(hz/low)/ratio);};
        auto yy=[&](double d){return Y+H*(.5f-float(std::clamp(d/2/range,-.5,.5)));};
        rect(X,Y,W,H,ink,5);
        if(!bins.empty() && book.analyzer){
            float prev=Y+H;
            for(int i=0;i<=int(W);++i){
                float hz=float(low*std::exp(ratio*i/W));
                int pos=std::clamp(int(hz*fftSize/rate),1,int(bins.size()-1));
                float row=Y+H-H*std::clamp((bins[pos]+96.f)/96.f,0.f,1.f);
                stroke(X+i,row,X+i,Y+H,color(0x6293c7,42),1.1f);
                if(i)stroke(X+i-1,prev,X+i,row,color(0x81b3ee,120));
                prev=row;
            }
        }
        for(int octave=1;octave<100000;octave*=10)for(int k=1;k<=9;++k){
            double f=octave*k;if(f<low || f>high)continue;
            stroke(xx(f),Y,xx(f),Y+H,k==1?line:color(0x202731,144));
        }
        float last=-100;
        for(int f:{1,5,10,20,50,100,200,500,1000,2000,5000,10000,20000,50000}){
            float p=xx(f); if(f<low||f>high||p-last<35)continue;
            text(p,Y+H+10,f>=1000?fmt("%dk",f/1000):fmt("%d",f),muted,fonts.small,.5);last=p;
        }
        for(int i=-3;i<=3;++i){
            float p=yy(i*range/3);
            stroke(X,p,X+W,p,i==0?color(0x46525f):line);
            text(X-10,p-8,i==0?"0":fmt("%+.0f",i*range/3),muted,fonts.small,1);
        }
        text(X-10,Y+H+10,"dB",muted,fonts.small,1);
        cursor(X,Y);im::InvisibleButton("response",point(W,H));
        bool hover=im::IsItemHovered();
        auto& io=im::GetIO();
        float mx=io.MousePos.x/scale,my=io.MousePos.y/scale;
        double freq=low*std::exp(ratio*std::clamp((mx-X)/W,0.f,1.f));
        double gain=std::clamp(double(2*range*(.5f-(my-Y)/H)),-48.,48.);
        int closest=-1;float distance=16;
        for(int i=0;i<s.count;++i){
            auto b=s.band[i];
            float dist=std::hypot(xx(b.hz)-mx,yy(b.gainable()?b.gain:0)-my);
            if(dist<distance){closest=i;distance=dist;}
        }
        if(hover && im::IsMouseClicked(0)) {
            if(closest>=0){dragging=selected=closest;scroll=true;}
            else if(im::IsMouseDoubleClicked(0))add(freq,gain);
        }
        if(!im::IsMouseDown(0))dragging=-1;
        if(dragging>=0 && dragging<s.count && im::IsMouseDragging(0,1)){
            auto& b=s.band[dragging];b.hz=std::clamp(freq,1.,95000.);
            if(b.gainable()) b.gain=gain;
        }
        if(hover && closest>=0 && io.MouseWheel!=0){
            auto& b=s.band[closest];selected=closest;
            b.q=std::clamp(b.q*std::pow(1.09,double(io.MouseWheel)),.05,100.);
        }
        std::array<Coeff,capacity> filters;
        for(int i=0;i<s.count;++i){
            Band b=s.band[i];b.on=true;
            if(b.hz<rate*.5)try{filters[i]=Coeff::design(b,rate);}catch(const std::runtime_error&){}
        }
        std::vector<ImVec2> total,single;
        int n=std::max(200,int(W));
        dl->PushClipRect(point(X-1,Y-1),point(X+W+1,Y+H+1),true);
        for(int i=0;i<=n;++i){
            auto z=std::polar(1.,-2*pi*low*std::exp(ratio*i/n)/rate);
            double sum=book.enabled?s.pre:0;
            for(int j=0;j<s.count;++j){
                double d=filters[j].response(z);
                if(j==selected)single.push_back(point(X+W*i/n,yy(d)));
                if(book.enabled && !s.bypass && s.band[j].on)sum+=d;
            }
            total.push_back(point(X+W*i/n,yy(sum)));
        }
        if(!single.empty())dl->AddPolyline(single.data(),int(single.size()),sky,0,1.6f*scale);
        dl->AddPolyline(total.data(),int(total.size()),color(0x6eedcd,33),0,6*scale);
        dl->AddPolyline(total.data(),int(total.size()),book.enabled?mint:muted,0,2*scale);
        dl->PopClipRect();
        for(int i=0;i<s.count;++i){
            auto& b=s.band[i];
            if(b.hz>high)continue;
            ImVec2 center=point(xx(b.hz),yy(b.gainable()?b.gain:0));
            auto c=b.on?(i==selected?sky:mint):faint;
            dl->AddCircleFilled(center,(i==selected?8:6)*scale,ink);
            dl->AddCircle(center,(i==selected?7:5)*scale,c,0,2.5f*scale);
            if(i==selected)dl->AddCircleFilled(center,2.4f*scale,c);
        }
        if(hover && closest>=0){
            auto b=s.band[closest];im::SetTooltip(tr("%02d   %s   %.2f Hz   Q %.3f\nMausrad  ·  Q einstellen","%02d   %s   %.2f Hz   Q %.3f\nMouse wheel  ·  Adjust Q"),closest+1,names[b.type],b.hz,b.q);
        }
        if(!s.count){
            rect(X+W/2-158,Y+H*.5f-54,316,34,tile,8);
            text(X+W/2,Y+H*.5f-46,tr("Doppelklick fügt einen Filter hinzu","Double-click to add a filter"),muted,fonts.main,.5);
        }
    }
    struct Edit {char text[48]{};bool active=false;};
    std::map<ImGuiID,Edit> inputs;
    bool entry(const char* label,float x,float y,float w,double& value,double lo,double hi,int digits=3){
        cursor(x,y);im::SetNextItemWidth(w*scale);
        // Typed intermediate values must never reach the live audio thread.
        auto& e=inputs[im::GetID(label)];
        if(!e.active)std::snprintf(e.text,sizeof e.text,digits==2?"%.2f":"%.3f",value);
        bool enter=im::InputText(label,e.text,sizeof e.text,ImGuiInputTextFlags_CharsScientific |
            ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue);
        e.active=im::IsItemActive();
        if((enter || im::IsItemDeactivatedAfterEdit()) && !im::IsKeyPressed(ImGuiKey_Escape)){
            try{
                double v=number(e.text);
                if(v<lo || v>hi)notify(fmt(tr("Der Wert muss zwischen %g und %g liegen.","Enter a value between %g and %g."),lo,hi));
                else value=v;
            }catch(const std::runtime_error&){notify(tr("Bitte eine gültige Zahl eingeben.","Enter a valid number."));}
        }
        return im::IsItemActivated();
    }
    void filters(float x,float y,float w,float h){
        auto& s=book.profile().shape;
        rect(x,y,w,h,panel,13);
        text(x+20,y+18,fmt(tr("Filter    %d / %d","Filters    %d / %d"),s.count,capacity),white,fonts.bold);
        if(btn("all",s.bypass?tr("Filter anwenden","Enable filters"):tr("Alle umgehen","Bypass all"),x+w-322,y+11,144,s.bypass))s.bypass=!s.bypass;
        im::BeginDisabled(s.count>=capacity);
        if(btn("add",tr("+  Filter hinzufügen","+  Add filter"),x+w-168,y+11,150,true))add();
        im::EndDisabled();
        float types=x+120, hz=x+w*.402f,gain=x+w*.61f,q=x+w*.785f;
        for(auto pair:std::array<std::pair<float,const char*>,6>{{
                {x+20,tr("NR.","NO.")},{x+62,tr("AN","ON")},{types,tr("TYP","TYPE")},{hz,tr("FREQUENZ  /  Hz","FREQUENCY  /  Hz")},{gain,"GAIN  /  dB"},{q,tr("Q-FAKTOR","Q FACTOR")}}})
            text(pair.first,y+59,pair.second,muted,fonts.small);
        stroke(x+15,y+82,x+w-15,y+82,line);
        if(s.count==0) {
            text(x+w/2,y+86+(h-86)/2-12,tr("Keine Filter aktiv. Das Profil ist leer.","This profile has no filters."),muted,fonts.main,.5);
            return;
        }
        int remove=-1;
        im::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
        cursor(x+4,y+86);
        im::BeginChild("filters",point(w-8,h-94),0,ImGuiWindowFlags_AlwaysVerticalScrollbar);
        float start=y+88-im::GetScrollY()/scale;
        auto outer=dl;dl=im::GetWindowDrawList();
        for(int i=0;i<s.count;++i){
            im::PushID(i);
            auto& b=s.band[i];float row=start+44*i;
            if(selected==i)rect(x+9,row,w-32,42,color(0x1d3036),6);
            cursor(x+13,row+3);
            if(im::InvisibleButton("select",point(42,35)))selected=i;
            text(x+22,row+12,fmt("%02d",i+1),selected==i?mint:muted,fonts.bold);
            if(switcher("active",b.on,x+59,row+11))selected=i;
            cursor(types,row+5);im::SetNextItemWidth((hz-types-14)*scale);
            if(im::Combo("##type",&b.type,names,Kinds))selected=i;
            if(entry("##hz",hz,row+5,gain-hz-15,b.hz,1,95000,2))selected=i;
            if(b.hz>=status.rate*.5){
                stroke(hz,row+36,gain-15,row+36,danger);
                im::SetItemTooltip("%s",tr("Frequenz zu hoch für die aktive Abtastrate.","Frequency too high for the current sample rate."));
            }
            if(b.gainable()){
                if(entry("##db",gain,row+5,q-gain-15,b.gain,-48,48))selected=i;
            }else text(gain+12,row+12,"-",muted);
            if(entry("##q",q,row+5,x+w-q-78,b.q,.05,100))selected=i;
            if(btn("del","×",x+w-62,row+5,32))remove=i;
            im::SetItemTooltip("%s",tr("Filter entfernen","Remove filter"));
            if(scroll && selected==i)im::SetScrollHereY(.5f);
            im::PopID();
        }
        dl=outer;scroll=false;
        im::EndChild();im::PopStyleVar();
        if(remove>=0){
            for(int i=remove;i<s.count-1;++i)s.band[i]=s.band[i+1];
            --s.count;
            selected=std::min(selected-(selected>remove?1:0),s.count-1);
        }
    }
    void slider(const char* id,const char* name,float x,float y,float w,double& value,double lo,double hi){
        text(x,y+5,name,white,fonts.bold);
        entry(id,x+w-100,y-1,74,value,lo,hi,2);
        text(x+w-21,y+6,"dB",muted,fonts.small);
        im::PushID(id);
        cursor(x,y+37);im::InvisibleButton("slider",point(w,20));
        if(im::IsItemActive())value=std::clamp(lo+(im::GetIO().MousePos.x/scale-x)*(hi-lo)/w,lo,hi);
        if(im::IsItemHovered() && im::IsMouseDoubleClicked(0)) value=0;
        float z=x+float((value-lo)*w/(hi-lo)),zero=x+float(-lo*w/(hi-lo));
        rect(x,y+45,w,4,color(0x374151),2);rect(x,y+45,z-x,4,mint,2);
        stroke(zero,y+41,zero,y+53,muted);
        dl->AddCircleFilled(point(z,y+47),6*scale,white);
        im::PopID();
    }
    void side(float x,float y,float w,float h,Levels& levels){
        rect(x,y,w,h,panel,13);
        x+=19;y+=19;w-=38;
        text(x,y,tr("Ausgang","Output"),white,fonts.title);
        text(x,y+40,tr("PEGEL  /  dBFS","LEVEL  /  dBFS"),muted,fonts.small);
        hold=levels.overload?1.5f:std::max(0.f,hold-im::GetIO().DeltaTime);
        if(hold>0)text(x+w,y+39,book.limit?"LIMIT":"CLIP",danger,fonts.bold,1);
        for(int i=0;i<2;++i){
            float v=std::max(float(db(i?levels.r:levels.l)),level[i]-im::GetIO().DeltaTime*24);
            level[i]=std::clamp(v,-90.f,0.f);
            float yy=y+70+i*28;
            text(x,yy-3,i?"R":"L",muted,fonts.small);
            float track=w-73;
            for(int j=0;j<39;++j){
                float limit=(j+1)*60.f/39-60;
                ImU32 c=level[i]<limit?line:limit>=-1?danger:limit>=-6?color(0xffc267):mint;
                rect(x+19+track*j/39,yy,track/39-1,13,c,1);
            }
            text(x+w,yy-3,v<-89?"-":fmt("%.1f",v),white,fonts.small,1);
        }
        for(int t:{-60,-30,-12,0})text(x+19+(t+60)*(w-73)/60,y+123,fmt("%d",t),faint,fonts.small,.5);
        const float slack=std::clamp(h-532.f,0.f,120.f);
        stroke(x,y+147,x+w,y+147,line);
        float pre=y+160+slack*.14f,vol=y+227+slack*.24f;
        slider("##pre","Preamp",x,pre,w,book.profile().shape.pre,-60,30);
        slider("##vol",tr("Lautstärke","Volume"),x,vol,w,book.volume,-80,0);
        float limit=y+297+slack*.34f,mute=y+331+slack*.40f;
        text(x,limit+1,tr("Clipping-Schutz","Clip protection"));switcher("limit",book.limit,x+w-36,limit);
        text(x,mute+1,tr("Stumm","Mute"));switcher("mute",book.mute,x+w-36,mute);
        float at=y+383+slack*.50f;
        stroke(x,at-13,x+w,at-13,line);
        bool live=status.live(usecs());
        text(x,at,tr("SIGNALWEG","SIGNAL PATH"),muted,fonts.small);
        auto label=[&](float offset,const std::string& value){
            dl->PushClipRect(point(x,at+offset),point(x+w,at+offset+19),true);
            text(x,at+offset,value,white,fonts.bold);dl->PopClipRect();
        };
        label(20,tr("Eingang · ","Input · ")+(armed?appName(current.app):tr("Quell-App","Source app")));
        text(x,at+40,live?fmt("%u Hz · Float32 · Stereo",status.rate):tr("Kein Signal","No signal"),live?mint:muted,fonts.small);
        if(live){
            auto bits=status.pcmBitsPerSecond();
            auto pcm=fmt("PCM · %u",bits/1000);
            if(bits%1000)pcm+=fmt(tr(",%u",".%u"),(bits%1000)/100);
            text(x,at+58,pcm+" kbit/s",muted,fonts.small);
        }
        const float out=79+slack*.12f;
        label(out,tr("Ausgang · Windows-Mix","Output · Windows mix"));
        text(x,at+out+20,live?fmt("%u Hz · Float32 · Stereo",status.outHz):tr("Keine Wiedergabe","No playback"),muted,fonts.small);
        if(h>=586 && live){
            dl->PushClipRect(point(x,at+out+39),point(x+w,at+out+59),true);
            text(x,at+out+39,status.output,muted,fonts.small);dl->PopClipRect();
        }
        cursor(x,at);im::InvisibleButton("pathinfo",point(w,out+34));
        if(im::IsItemHovered()){
            im::BeginTooltip();
            im::TextUnformatted(tr("Eingang = erfasstes PCM nach Windows-Konvertierung.","Input shows the PCM captured after Windows conversion."));
            im::TextUnformatted(tr("Die Originalqualität des Titels ist unbekannt.","The original track quality is unknown."));
            if(live)im::Text(tr("Wiedergabeausgang · %s","Playback output · %s"),status.output.c_str());
            im::EndTooltip();
        }
    }
    void choice(const char* label,std::string& selected,const std::vector<Option>& options,bool source=false,
                const std::string& fallback=tr("Nicht verfügbar · Geräte prüfen","Unavailable · Check devices")){
        im::TextUnformatted(label);
        auto currentOption=lookup(options,selected);
        auto preview=currentOption?currentOption->label:selected.empty()?tr("Bitte auswählen","Select..."):fallback;
        im::SetNextItemWidth(540*scale);
        if(im::BeginCombo((std::string("##")+label).c_str(),preview.c_str())){
            if(options.empty())im::TextDisabled("%s",tr("Keine Einträge · Geräte prüfen","Nothing found · Check devices"));
            for(auto& o:options){
                im::PushID(o.id.c_str());
                bool blocked=source && o.standard;
                im::BeginDisabled(blocked);
                auto name=o.label+(o.standard?tr("  (Windows-Standard)","  (Windows default)"):"");
                if(im::Selectable(name.c_str(),selected==o.id)){
                    selected=o.id;
                    if(source)isolated=false;
                }
                if(im::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))im::SetTooltip("%s",o.id.c_str());
                if(o.id==selected)im::SetItemDefaultFocus();
                im::EndDisabled();
                im::PopID();
            }
            im::EndCombo();
        }
    }
    void popups(){
        if(openSetup && !openError && !im::IsPopupOpen("###notice")){
            draft=current;isolated=current.enabled;action=Action::refresh;
            im::OpenPopup("###settings");openSetup=false;
        }
        if(openError){im::OpenPopup("###notice");openError=false;}
        if(im::BeginPopupModal(tr("Einstellungen###settings","Settings###settings"),nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
            if(closeSetup){closeSetup=false;im::CloseCurrentPopup();}
            im::PushTextWrapPos(im::GetCursorPosX()+540*scale);
            if(testing)im::TextColored(rgba(mint),"%s",tr("Testmodus · Keine Speicherung oder Windows-Zuordnung","Test mode · No settings saved or Windows routing changes"));
            choice(tr("Quell-App","Source app"),draft.app,apps,false,appName(draft.app));
            im::TextDisabled("%s",tr("App fehlt? Während der Wiedergabe die Geräte erneut prüfen.","App missing? Play audio and click Check devices."));
            choice(tr("Quell-Ausgang  ·  Eingang des EQ","Source output  ·  EQ input"),draft.input,devices,true);
            im::TextDisabled("%s",tr("Nur einen ungenutzten Anschluss ohne hörbaren Empfänger wählen.","Choose an unused output with no audible receiver."));
            im::Checkbox(tr("Quell-Ausgang ist unhörbar und wird nicht gespiegelt","This output is inaudible and is not mirrored"),&isolated);
            choice(tr("Wiedergabeausgang  ·  Bearbeitetes Signal","Playback output  ·  Processed audio"),draft.output,devices);
            auto input=lookup(devices,draft.input);
            bool same=!draft.input.empty() && draft.input==draft.output;
            bool valid=!draft.app.empty() && isolated && input && !input->standard && !same && lookup(devices,draft.output);
            if(same)im::TextColored(rgba(danger),"%s",tr("Zwei verschiedene Ausgänge wählen.","Choose two different outputs."));
            else if(input && input->standard)im::TextColored(rgba(danger),"%s",tr("Quell-Ausgang ist ein Windows-Standardgerät.","The source output is a Windows default device."));
            else if(testing)im::TextDisabled("%s",tr("Die Quell-App muss bereits auf dem gewählten Quell-Ausgang spielen.","The app must already be playing on the selected source output."));
            else im::TextDisabled("%s",tr("Windows speichert die Ausgabe der gewählten App, auch nach einem Wechsel.","Windows remembers this output even if you switch apps."));
            if(im::Button(tr("Geräte prüfen","Check devices")))action=Action::checkRoute;
            im::SameLine();
            if(im::Button(tr("Logordner öffnen","Open log folder")))action=Action::folder;
            im::SameLine();
            if(im::Button(tr("Aussetzer markieren","Mark dropout")))action=Action::mark;

            if(journal.failed)im::TextColored(rgba(danger),"%s",tr("Schreiben ins Log fehlgeschlagen.","Could not write to the log."));
            im::Separator();
            // Language is independent of route validation and applies immediately.
            im::BeginGroup();
            im::BeginDisabled(testing);
            bool wasAuto=automatic,wasTray=minimized;
            if(im::Checkbox(tr("Mit Windows starten","Start with Windows"),&wasAuto))action=Action::autostart;
            im::BeginDisabled(!automatic);
            if(im::Checkbox(tr("Minimiert im Tray starten","Start minimized in the tray"),&wasTray))action=Action::minimize;
            im::EndDisabled();
            im::EndDisabled();
            im::EndGroup();
            im::SameLine(352*scale);
            im::BeginGroup();
            im::TextUnformatted(tr("Sprache","Language"));
            im::SetNextItemWidth(202*scale);
            const char* languages[]={"English","Deutsch"};
            int choiceIndex=language==Language::english?0:1;
            if(im::Combo("##language",&choiceIndex,languages,2)){
                language=choiceIndex==0?Language::english:Language::german;
                action=Action::languageChanged;
            }
            im::EndGroup();
            im::Separator();
            im::BeginDisabled(!valid);
            im::PushStyleColor(ImGuiCol_Button,mint);
            im::PushStyleColor(ImGuiCol_ButtonHovered,color(0x83ffda));
            im::PushStyleColor(ImGuiCol_ButtonActive,color(0x34cda0));
            im::PushStyleColor(ImGuiCol_Text,ink);
            if(im::Button(tr("Übernehmen","Apply")))action=Action::arm;
            im::PopStyleColor(4);
            im::EndDisabled();
            im::SameLine();
            if(im::Button(tr("Schließen","Close")) || (im::IsKeyPressed(ImGuiKey_Escape) && !im::IsPopupOpen("###licenses")))im::CloseCurrentPopup();
            im::SameLine();
            if(im::Button(tr("Programm beenden","Exit SignalEQ")))action=Action::exit;
            im::SameLine(448*scale);
            if(im::Button(tr("Lizenzen","Licenses"),point(106,0)))im::OpenPopup("###licenses");
            if(im::BeginPopupModal(tr("Lizenzen###licenses","Licenses###licenses"),nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
                im::BeginChild("notices",point(670,430),0,ImGuiWindowFlags_HorizontalScrollbar);
                if(!notices.empty())im::TextUnformatted(notices.data(),notices.data()+notices.size());
                im::EndChild();
                if(im::Button(tr("Schließen","Close")) || im::IsKeyPressed(ImGuiKey_Escape))im::CloseCurrentPopup();
                im::SameLine();
                if(im::Button(tr("Alle kopieren","Copy all")))im::SetClipboardText(std::string(notices).c_str());
                im::EndPopup();
            }
            im::PopTextWrapPos();
            im::EndPopup();
        }
        if(im::BeginPopupModal(tr("Profil###profile","Profile###profile"),nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
            im::TextUnformatted(dialog==1?tr("Leeres Profil erstellen","Create an empty profile"):dialog==2?tr("Profil umbenennen","Rename profile"):dialog==3?tr("Profil kopieren","Copy profile"):tr("Aktuelles Profil löschen?","Delete the current profile?"));
            bool apply=false;
            if(dialog!=4){
                if(im::IsWindowAppearing())im::SetKeyboardFocusHere();
                im::SetNextItemWidth(300*scale);
                apply=im::InputText("##title",title,sizeof title,ImGuiInputTextFlags_EnterReturnsTrue);
            }
            if(im::Button(dialog==4?tr("Löschen","Delete"):tr("Speichern","Save")) || apply){
                try {
                    if(dialog==4)book.erase();
                    else if(dialog==2)book.rename(title);
                    else book.add(title,dialog==1?Shape{}:book.profile().shape);
                    switched();
                } catch(const std::exception& e){notify(displayMessage(e.what()));}
                im::CloseCurrentPopup();
            }
            im::SameLine();if(im::Button(tr("Abbrechen","Cancel")) || im::IsKeyPressed(ImGuiKey_Escape))im::CloseCurrentPopup();
            im::EndPopup();
        }
        if(im::BeginPopupModal(tr("Hinweis###notice","Notice###notice"),nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
            im::PushTextWrapPos(im::GetCursorPosX()+480*scale);
            im::TextUnformatted(error.c_str());im::PopTextWrapPos();
            if(im::Button("OK"))im::CloseCurrentPopup();
            im::EndPopup();
        }
    }
public:
    void draw(Levels& levels){
        auto& io=im::GetIO();
        width=io.DisplaySize.x/scale;height=io.DisplaySize.y/scale;
        if(width<940 || height<640)return;
        if(!armed||!book.analyzer||status.phase!=Phase::running)bins.clear();
        else if(im::GetTime()-lastFFT>.05){bins=spectrum(levels);lastFFT=im::GetTime();}
        auto before=book.sound();int previous=book.current;
        historyAction=false;
        im::SetNextWindowPos({0,0});im::SetNextWindowSize(io.DisplaySize);
        im::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
        im::Begin("##studio",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
              ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBringToFrontOnFocus|ImGuiWindowFlags_NoScrollWithMouse);
        im::PopStyleVar();
        dl=im::GetWindowDrawList();rect(0,0,width,height,base);
        toolbar();
        const float sideW=270,mainW=width-sideW-60,top=90,bottom=height-58;
        const float gh=std::clamp((bottom-top)*.535f,260.f,520.f);
        if(selected>=book.profile().shape.count)selected=book.profile().shape.count-1;
        graph(21,top,mainW,gh);filters(21,top+gh+15,mainW,bottom-top-gh-15);
        side(width-sideW-21,top,sideW,bottom-top,levels);
        dl->AddCircleFilled(point(30,height-28),4*scale,status.phase==Phase::running?mint:
            status.phase==Phase::fault?danger:color(0xe5bc77));
        dl->PushClipRect(point(43,height-51),point(width-270,height-4),true);
        text(44,height-37,displayMessage(status.message),muted);dl->PopClipRect();
        if(btn("retry",armed?tr("Neu prüfen","Retry"):tr("Einstellungen","Settings"),width-137,height-44,116))
            {if(armed)action=Action::retry;else openSetup=true;}
        if(btn("open-log",journal.failed?tr("Logfehler","Log error"):tr("Logordner","Log folder"),width-261,height-44,114))
            action=Action::folder;
        popups();
        if(!historyAction && previous==book.current && !(before==book.sound())){
            history.remember(before,im::IsAnyItemActive());changed();
        }
        if(!im::IsAnyItemActive())history.finish();
        im::End();
    }
};
} // namespace eq
