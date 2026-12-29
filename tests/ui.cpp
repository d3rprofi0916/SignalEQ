#include "ui.hpp"
#include <imgui_internal.h>
#include <cassert>
#include <cstdio>
using namespace eq;

// Small test-only CPU rasterizer for off-screen inspection on the build host.
void capture(const char* path){
    auto* data=ImGui::GetDrawData();
    int w=int(data->DisplaySize.x),h=int(data->DisplaySize.y);
    std::vector<unsigned char> pixels(w*h*3);
    int tw,th;unsigned char* texture;
    ImGui::GetIO().Fonts->GetTexDataAsAlpha8(&texture,&tw,&th);
    for(auto list:data->CmdLists)for(auto& cmd:list->CmdBuffer){
        for(unsigned i=0;i<cmd.ElemCount;i+=3) {
            auto vert=[&](int n){return list->VtxBuffer[list->IdxBuffer[cmd.IdxOffset+i+n]+cmd.VtxOffset];};
            auto a=vert(0),b=vert(1),c=vert(2);
            auto p=a.pos,q=b.pos,r=c.pos;
            int x0=std::max({0,int(cmd.ClipRect.x),int(std::min({p.x,q.x,r.x}))});
            int x1=std::min({w,int(cmd.ClipRect.z),int(1+std::max({p.x,q.x,r.x}))});
            int y0=std::max({0,int(cmd.ClipRect.y),int(std::min({p.y,q.y,r.y}))});
            int y1=std::min({h,int(cmd.ClipRect.w),int(1+std::max({p.y,q.y,r.y}))});
            float area=(q.y-r.y)*(p.x-r.x)+(r.x-q.x)*(p.y-r.y);
            if(std::abs(area)<1.e-6)continue;
            for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
                float xx=x+.5f-r.x,yy=y+.5f-r.y;
                float u=((q.y-r.y)*xx+(r.x-q.x)*yy)/area;
                float v=((r.y-p.y)*xx+(p.x-r.x)*yy)/area;
                float z=1-u-v;
                if(u<0||v<0||z<0)continue;
                int tx=std::clamp(int((a.uv.x*u+b.uv.x*v+c.uv.x*z)*tw),0,tw-1);
                int ty=std::clamp(int((a.uv.y*u+b.uv.y*v+c.uv.y*z)*th),0,th-1);
                auto colorAt=[&](int s){return u*((a.col>>s)&255)+v*((b.col>>s)&255)+z*((c.col>>s)&255);};
                float alpha=texture[ty*tw+tx]*colorAt(24)/(255*255);
                for(int ch=0;ch<3;++ch){
                    auto& dst=pixels[3*(x+w*y)+ch];
                    dst=(unsigned char)std::clamp(dst*(1-alpha)+colorAt(ch*8)*alpha+.5f,0.f,255.f);
                }
            }
        }
    }
    FILE* file=std::fopen(path,"wb");assert(file);
    std::fprintf(file,"P6\n%d %d\n255\n",w,h);
    std::fwrite(pixels.data(),1,pixels.size(),file);std::fclose(file);
}

int main(){
    im::CreateContext();
    auto& io=im::GetIO();io.IniFilename=nullptr;io.DisplaySize={1240,820};io.DeltaTime=1.f/60;
    Editor editor;
    language=Language::german;
    editor.fonts.load("/usr/share/fonts/truetype/open-sans/OpenSans-Regular.ttf",
        "/usr/share/fonts/truetype/open-sans/OpenSans-Semibold.ttf",1);
    io.Fonts->Build();
    Levels l;
    auto frame=[&]{im::NewFrame();editor.draw(l);im::Render();};
    auto click=[&](int x,int y){io.AddMousePosEvent(x,y);frame();io.AddMouseButtonEvent(0,true);
        frame();io.AddMouseButtonEvent(0,false);frame();};
    frame();frame();capture("neutral.ppm");
    click(863,490);assert(editor.book.profile().shape.count==1);
    click(862,490);assert(editor.book.profile().shape.count==2);
    click(856,35);assert(editor.book.profile().shape.count==1);
    click(941,35);assert(editor.book.profile().shape.count==2);
    click(1160,35);assert(!editor.book.enabled);
    click(1160,35);assert(editor.book.enabled);
    click(516,573);
    io.AddInputCharactersUTF8("234,56");frame();frame();
    assert(editor.book.profile().shape.band[0].hz==1000);
    io.AddKeyEvent(ImGuiKey_Enter,true);frame();
    io.AddKeyEvent(ImGuiKey_Enter,false);frame();
    assert(editor.book.profile().shape.band[0].hz==234.56);
    click(684,489);assert(editor.book.profile().shape.bypass);
    click(684,489);assert(!editor.book.profile().shape.bypass);
    click(96,574);assert(!editor.book.profile().shape.band[0].on);
    click(884,575);assert(editor.book.profile().shape.count==1);
    io.AddMousePosEvent(567,276);frame();io.AddMouseButtonEvent(0,true);frame();
    io.AddMousePosEvent(657,310);frame();
    io.AddMouseButtonEvent(0,false);frame();
    auto moved=editor.book.profile().shape.band[0];
    assert(moved.hz>2000 && moved.hz<2600 && moved.gain<-4);
    io.AddMouseWheelEvent(0,1);frame();frame();
    assert(editor.book.profile().shape.band[0].q>moved.q);
    io.AddMousePosEvent(995,70);frame();
    editor.book.rename("Beispiel");
    auto& s=editor.book.profile().shape;
    s.count=5;
    s.band[0]={LowShelf,65.,4.5,.75,true};
    s.band[1]={Peak,210.,-3.1,1.2,true};
    s.band[2]={Peak,1150.,5.6,1.6,true};
    s.band[3]={Peak,3600.,-4.8,2.,true};
    s.band[4]={HighShelf,11000.,2.,.7,true};
    editor.selected=2;
    editor.armed=true;
    editor.status={Phase::paused,"Beispielprofil   ·   Keine Wiedergabe","USB-Kopfhörer",192000,192000,0};
    editor.current={"pkg:Test|Spotify.exe","input","output",true,true};
    editor.devices={{"input","Digitaler Ausgang"},{"output","USB-Kopfhörer",true}};
    editor.apps={{editor.current.app,appName(editor.current.app)}};
    frame();frame();capture("beispiel.ppm");
    editor.status={Phase::running,"Signal aktiv","USB-Kopfhörer",192000,48000,usecs()};
    frame();frame();capture("aktiv.ppm");
    io.DisplaySize={1010,680};editor.status.lastSignal=usecs();frame();frame();capture("kompakt.ppm");
    io.DisplaySize={1240,820};frame();frame();
    click(1011,791);assert(editor.action==Action::folder);
    editor.action=Action::none;
    editor.testing=false;
    editor.openSetup=true;
    frame();frame();capture("setup.ppm");assert(editor.action==Action::refresh);
    editor.action=Action::none;
    auto previous=editor.book.save();
    auto route=editor.current;
    editor.draft.output.clear(); // Changing language must work with Apply disabled.
    click(868,576);frame();frame();capture("languages.ppm");
    click(728,612);frame();frame();capture("settings-en.ppm");
    assert(language==Language::english && editor.action==Action::languageChanged);
    assert(editor.draft.output.empty() && editor.current==route && editor.book.save()==previous);
    editor.action=Action::none;
    click(868,576);frame();frame();capture("languages-en.ppm");
    click(728,636);frame();frame();
    assert(language==Language::german && editor.action==Action::languageChanged);
    assert(editor.draft.output.empty() && editor.current==route && editor.book.save()==previous);
    editor.draft=editor.current;
    editor.action=Action::none;
    click(380,506);assert(editor.action==Action::checkRoute);
    click(502,506);assert(editor.action==Action::folder);
    click(641,506);assert(editor.action==Action::mark);
    editor.action=Action::none;
    click(360,585);assert(editor.action==Action::none); // Tray disabled
    click(360,548);assert(editor.action==Action::autostart);
    editor.action=Action::none;editor.automatic=true;frame();
    click(360,585);assert(editor.action==Action::minimize);
    editor.action=Action::none;
    click(360,385);assert(!editor.isolated);
    click(382,630);assert(editor.action==Action::none);
    click(360,385);assert(editor.isolated);
    editor.draft.output=editor.draft.input;frame();
    click(382,630);assert(editor.action==Action::none);
    editor.draft.output=editor.current.output;frame();
    click(382,630);assert(editor.action==Action::arm);
    editor.closeSetup=true;frame();frame();
    assert(!im::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup));
    editor.openSetup=true;frame();frame();
    click(593,630);assert(editor.action==Action::exit);
    editor.action=Action::none;
    click(482,630);frame();
    assert(editor.action==Action::none && !im::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup));
    language=Language::english;
    editor.book.rename("Headphones");
    editor.devices={{"input","Digital Output"},{"output","USB Headphones",true}};
    editor.status={Phase::running,"Signal aktiv","USB Headphones",192000,48000,usecs()};
    frame();frame();capture("studio-en.ppm");
    editor.openSetup=true;
    frame();frame();capture("setup-en.ppm");
    editor.action=Action::none;
    std::string example;
    for(int i=0;i<1000;++i)example+="Third-party license notice\n";
    editor.notices=example;
    click(841,630);frame();frame();capture("licenses.ppm");
    assert(editor.action==Action::none && im::GetCurrentContext()->OpenPopupStack.Size==2);
    im::GetIO().AddKeyEvent(ImGuiKey_Escape,true);frame();
    im::GetIO().AddKeyEvent(ImGuiKey_Escape,false);frame();
    assert(im::GetCurrentContext()->OpenPopupStack.Size==1);
    click(380,506);assert(editor.action==Action::checkRoute);
    editor.action=Action::none;
    click(380,630);assert(editor.action==Action::arm);
    editor.closeSetup=true;frame();frame();
    assert(!im::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup));
    im::DestroyContext();
    std::puts("UI OK");
}
