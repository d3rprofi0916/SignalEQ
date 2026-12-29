#include "storage.hpp"
#include "ui.hpp"
#include <backends/imgui_impl_win32.h>
#include <backends/imgui_impl_dx11.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <shellapi.h>
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);

namespace eq {
// Keep the window class and mutex compatible with older builds to prevent two renderers.
constexpr wchar_t windowClass[]=L"SpotifyEQ.Realtek.Win11";
constexpr wchar_t title[]=L"SignalEQ";
constexpr UINT trayEvent=WM_APP+21,bringForward=WM_APP+22;
struct Renderer {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11RenderTargetView> view;
    bool bound=false;
    UINT w=0,h=0;
    void release(){
        if(bound)ImGui_ImplDX11_Shutdown();
        bound=false;
        if(context)context->ClearState();
        view.Reset();swap.Reset();context.Reset();device.Reset();w=h=0;
    }
    void frame(HWND window){
        RECT rc{};win(GetClientRect(window,&rc),"Fenstergröße");
        UINT width=rc.right,height=rc.bottom;
        if(!bound){
            DXGI_SWAP_CHAIN_DESC sc{};
            sc.BufferCount=2;sc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
            sc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
            sc.OutputWindow=window;sc.SampleDesc.Count=1;sc.Windowed=TRUE;
            sc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
            for(auto type:{D3D_DRIVER_TYPE_HARDWARE,D3D_DRIVER_TYPE_WARP}){
                auto hr=D3D11CreateDeviceAndSwapChain(nullptr,type,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
                    &sc,swap.ReleaseAndGetAddressOf(),device.ReleaseAndGetAddressOf(),nullptr,
                    context.ReleaseAndGetAddressOf());
                if(SUCCEEDED(hr))break;
                if(type==D3D_DRIVER_TYPE_WARP)check(hr,"Direct3D 11");
            }
            ComPtr<IDXGIFactory> factory;
            if(SUCCEEDED(swap->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))
                factory->MakeWindowAssociation(window,DXGI_MWA_NO_ALT_ENTER);
            bound=ImGui_ImplDX11_Init(device.Get(),context.Get());
            require(bound,"Grafikoberfläche initialisieren");w=width;h=height;
        }
        if(w!=width || h!=height){
            context->OMSetRenderTargets(0,nullptr,nullptr);view.Reset();
            check(swap->ResizeBuffers(0,width,height,DXGI_FORMAT_UNKNOWN,0),"Grafikpuffer anpassen");
            w=width;h=height;
        }
        if(!view){
            ComPtr<ID3D11Texture2D> texture;
            check(swap->GetBuffer(0,IID_PPV_ARGS(texture.GetAddressOf())),"Grafikpuffer");
            check(device->CreateRenderTargetView(texture.Get(),nullptr,view.GetAddressOf()),"Zeichenfläche");
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        im::NewFrame();
    }
    void present(){
        im::Render();
        const float bg[]={.05f,.06f,.08f,1.f};
        context->OMSetRenderTargets(1,view.GetAddressOf(),nullptr);
        context->ClearRenderTargetView(view.Get(),bg);
        ImGui_ImplDX11_RenderDrawData(im::GetDrawData());
        auto r=swap->Present(1,0);
        if(r==DXGI_ERROR_DEVICE_REMOVED || r==DXGI_ERROR_DEVICE_RESET)release();
        else check(r,"Fenster darstellen");
    }
};
HICON icon(){
    BITMAPV5HEADER header{};header.bV5Size=sizeof(header);header.bV5Width=32;header.bV5Height=-32;
    header.bV5Planes=1;header.bV5BitCount=32;header.bV5Compression=BI_BITFIELDS;
    header.bV5RedMask=0xff0000;header.bV5GreenMask=0xff00;header.bV5BlueMask=0xff;header.bV5AlphaMask=0xff000000;
    void* bits=nullptr;
    auto image=CreateDIBSection(nullptr,reinterpret_cast<BITMAPINFO*>(&header),DIB_RGB_COLORS,&bits,nullptr,0);
    if(!image)return nullptr;
    const int height[]={5,9,13,7,10};
    for(int y=0;y<32;y++)for(int x=0;x<32;x++){
        int dx=std::max(0,std::abs(2*x-31)-17),dy=std::max(0,std::abs(2*y-31)-17);
        DWORD c=dx*dx+dy*dy<=196?0xff141a21:0;
        for(int i=0;i<5;i++)if(std::abs(x-5-5*i)<2 && std::abs(y-16)<height[i])c=0xff62edc1;
        static_cast<DWORD*>(bits)[32*y+x]=c;
    }
    BYTE black[128]{};auto mask=CreateBitmap(32,32,1,1,black);
    ICONINFO info{TRUE,0,0,mask,image};auto ico=CreateIconIndirect(&info);
    DeleteObject(image);DeleteObject(mask);return ico;
}
class App {
    Storage store;
    Editor editor;
    Shared shared;
    Levels levels;
    std::thread sound;
    Renderer gpu;
    HWND window=nullptr;
    HICON appIcon=nullptr;
    NOTIFYICONDATAW tray{};
    UINT taskbar=RegisterWindowMessageW(L"TaskbarCreated");
    LONG minWidth=0,minHeight=0;
    bool registered=false,exit=false,gui=false,saving=false;
    uint64_t saveAt=0;
    void save(){
        if(editor.testing || (!saving && !editor.needsSave))return;
        saving=editor.needsSave=false;
        try{store.save(editor.book,editor.current);}
        catch(const std::exception& e){warn(std::string(tr("Speichern fehlgeschlagen. ","Could not save settings. "))+displayMessage(e.what()));}
    }
    void warn(const std::string& text){
        editor.notify(text);
        if(!exit)show();
    }
    void sync(){
        if(editor.dirty){shared.configure(editor.book);editor.dirty=false;}
        if(editor.testing){editor.needsSave=false;return;}
        if(editor.needsSave){saveAt=GetTickCount64()+400;saving=true;editor.needsSave=false;}
        if(saving && (!shared.visible || GetTickCount64()>=saveAt))save();
    }
    void act(){
        Action a=editor.action;editor.action=Action::none;
        try{
            switch(a){
            case Action::none:break;
            case Action::exit:exit=true;break;
            case Action::languageChanged:
                if(editor.testing)SetWindowTextW(window,windowTitle());
                else store.saveLanguage(language);
                break;
            case Action::load:case Action::save:{
                bool out=a==Action::save;
                auto file=selectFile(window,out);
                if(file.empty())break;
                if(out)writeText(file,apo(editor.book.profile().shape));
                else editor.importShape(parseApo(readText(file,262144)));
                break;
            }
            case Action::folder:
                require(INT_PTR(ShellExecuteW(window,L"open",store.data.logs.c_str(),nullptr,nullptr,SW_SHOW))>32,
                    "Logordner konnte nicht geöffnet werden.");
                break;
            case Action::mark:
                journal.note("MARKER | Dropout reported");
                break;
            case Action::refresh:
            case Action::checkRoute:
            case Action::arm:{
                auto next=editor.draft;
                if(a!=Action::arm){
                    try{catalog(editor.devices,editor.apps);}
                    catch(const SessionMoved&){catalog(editor.devices,editor.apps);}
                    if(a==Action::refresh)break;
                    if(next.app.empty() || next.input.empty() || next.output.empty()){
                        MessageBoxW(window,tr(L"Liste aktualisiert. Quell-App und beide Ausgänge wählen.",L"List updated. Choose a source app and both outputs."),
                            tr(L"SignalEQ · Geräteprüfung",L"SignalEQ · Device check"),MB_ICONINFORMATION);break;
                    }
                }
                next.enabled=true;next.assign=!editor.testing;
                validateDevices(next,editor.devices);
                Device input(wide(next.input).c_str()),output(wide(next.output).c_str());
                auto pair=choose(output,input);
                Description src(input.device.Get()),dst(output.device.Get());
                bool seen=false;auto tree=snapshot(seen,next.app);
                Observed source;
                inspect(input.device.Get(),tree,true,source);
                require(!source.ambiguous,"Audiositzung der Quell-App nicht eindeutig zuordenbar.");
                require(!source.busyForAssignment(),"Quell-Ausgang bereits belegt. Freien Anschluss wählen.");
                unchanged(output,input,pair);
                if(a==Action::checkRoute){
                    auto line=[](const Description& device,unsigned rate){
                        return device.title+L"\n"+std::to_wstring(rate)+tr(L" Hz · Stereo Float32 (Windows-Mix)",L" Hz · Stereo Float32 (Windows mix)");
                    };
                    auto info=tr(L"Quell-Ausgang\n",L"Source output\n")+line(src,input.rate)+tr(L"\n\nWiedergabeausgang\n",L"\n\nPlayback output\n")+line(dst,output.rate)+L"\n\n"+
                        (input.rate==output.rate?tr(L"Gleiche Mischraten.",L"The mix rates match."):tr(L"Windows passt die Rate am Ausgang an.",L"Windows converts the sample rate at the output."))+
                        tr(L"\nDie Prüfung erkennt keine angeschlossenen Empfänger oder Spiegelung.",L"\nThis check cannot detect connected receivers or mirroring.");
                    MessageBoxW(window,info.c_str(),tr(L"SignalEQ · Geräteprüfung",L"SignalEQ · Device check"),MB_ICONINFORMATION);break;
                }
                require(editor.isolated,"Nur einen unhörbaren Quell-Ausgang verwenden.");
                if(!editor.testing)store.save(editor.book,next);
                editor.current=next;editor.armed=true;editor.closeSetup=true;
                shared.select(next);shared.interrupt();
                break;
            }
            case Action::retry:journal.note("Manual retry");shared.interrupt(); break;
            case Action::minimize:
            case Action::autostart:{
                if(editor.testing || (a==Action::minimize && !editor.automatic))break;
                bool enabled=a==Action::autostart?!editor.automatic:true;
                bool minimized=a==Action::minimize && !editor.minimized;
                store.autorun(enabled,minimized);
                editor.automatic=enabled;editor.minimized=minimized;
                break;
            }
            }
        }catch(const std::exception& e){
            if(a==Action::checkRoute || a==Action::arm || a==Action::refresh || a==Action::languageChanged)
                MessageBoxW(window,wide(displayMessage(e.what())).c_str(),tr(L"SignalEQ · Einstellungen",L"SignalEQ · Settings"),MB_ICONWARNING);
            else warn(displayMessage(e.what()));
        }
    }
    void addTray(){
        tray={};tray.cbSize=sizeof(tray);tray.hWnd=window;tray.uID=1;
        tray.uFlags=NIF_MESSAGE|NIF_TIP|NIF_ICON;tray.uCallbackMessage=trayEvent;
        tray.hIcon=appIcon;std::wcscpy(tray.szTip,editor.testing?L"SignalEQ · Test":L"SignalEQ");
        registered=Shell_NotifyIconW(NIM_ADD,&tray)!=FALSE;
        if(!registered)show();
    }
    void show(){
        if(!window)return;
        ShowWindow(window,IsIconic(window)?SW_RESTORE:SW_SHOW);
        SetForegroundWindow(window);shared.visible=true;
    }
    void hide(){
        if(!registered){editor.openSetup=true;show();return;}
        shared.visible=false;
        ShowWindow(window,SW_HIDE);
    }
    void menu(){
        HMENU top=CreatePopupMenu(),list=CreatePopupMenu();
        if(!top || !list){if(top)DestroyMenu(top);if(list)DestroyMenu(list);return;}
        auto mark=[](bool on){return UINT(MF_STRING|(on?MF_CHECKED:0));};
        AppendMenuW(top,MF_STRING,1,tr(L"SignalEQ öffnen",L"Open SignalEQ"));
        SetMenuDefaultItem(top,1,FALSE);
        AppendMenuW(top,MF_STRING|MF_GRAYED,0,wide(displayMessage(shared.read().message)).c_str());
        AppendMenuW(top,MF_SEPARATOR,0,nullptr);
        AppendMenuW(top,mark(editor.book.enabled),2,tr(L"EQ aktiv",L"EQ enabled"));
        for(int i=0;i<int(editor.book.items.size());++i){
            auto label=wide(editor.book.items[i].title);
            for(size_t p=0;(p=label.find(L'&',p))!=label.npos;p+=2)label.insert(p,L"&");
            AppendMenuW(list,mark(editor.book.current==i),100+i,label.c_str());
        }
        AppendMenuW(top,MF_POPUP,reinterpret_cast<UINT_PTR>(list),tr(L"Profile",L"Profiles"));
        if(!editor.testing)AppendMenuW(top,mark(editor.automatic),3,tr(L"Mit Windows starten",L"Start with Windows"));
        AppendMenuW(top,MF_STRING,6,tr(L"Aussetzer markieren",L"Mark dropout"));
        AppendMenuW(top,MF_STRING,7,tr(L"Logordner öffnen",L"Open log folder"));
        AppendMenuW(top,MF_STRING,4,tr(L"Einstellungen ...",L"Settings ..."));
        AppendMenuW(top,MF_SEPARATOR,0,nullptr);
        AppendMenuW(top,MF_STRING,5,tr(L"Beenden",L"Exit"));
        POINT pt{};GetCursorPos(&pt);SetForegroundWindow(window);
        int cmd=TrackPopupMenu(top,TPM_RIGHTBUTTON|TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,window,nullptr);
        DestroyMenu(top);PostMessageW(window,WM_NULL,0,0);
        if(cmd==1)show();
        if(cmd==2)editor.toggleEQ();
        if(cmd==3 && !editor.testing)editor.action=Action::autostart;
        if(cmd==6)editor.action=Action::mark;
        if(cmd==7)editor.action=Action::folder;
        if(cmd==4){editor.openSetup=true;show();}
        if(cmd==5)exit=true;
        if(cmd>=100 && cmd<100+int(editor.book.items.size())){
            editor.book.current=cmd-100;editor.switched();
        }
    }
    LRESULT receive(HWND h,UINT msg,WPARAM w,LPARAM l){
        if(taskbar && msg==taskbar && window){addTray();return 0;}
        switch(msg){
        case WM_GETMINMAXINFO:{
            auto& sz=reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize;
            sz={minWidth,minHeight};return 0;
        }
        case WM_SYSCOMMAND:
            if((w&0xfff0)==SC_MINIMIZE){hide();return 0;}
            if((w&0xfff0)==SC_KEYMENU)return 0;
            break;
        case WM_CLOSE:hide();return 0;
        case WM_QUERYENDSESSION:save();return TRUE;
        case WM_ENDSESSION:if(w){shared.interrupt(true);exit=true;}return 0;
        case WM_POWERBROADCAST:
            if(w==PBT_APMSUSPEND){journal.note("Standby");shared.suspended=true;shared.interrupt();save();}
            if(w==PBT_APMRESUMEAUTOMATIC || w==PBT_APMRESUMESUSPEND){journal.note("Resumed from sleep");shared.suspended=false;shared.interrupt();}
            return TRUE;
        case bringForward:show();return 0;
        case trayEvent:
            if(l==WM_LBUTTONUP)show();
            if(l==WM_RBUTTONUP)menu();
            return 0;
        }
        if(gui && ImGui_ImplWin32_WndProcHandler(h,msg,w,l))return TRUE;
        return DefWindowProcW(h,msg,w,l);
    }
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
        if(msg==WM_NCCREATE)SetWindowLongPtrW(h,GWLP_USERDATA,
             reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto self=reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(!self)return DefWindowProcW(h,msg,w,l);
        try{return self->receive(h,msg,w,l);}
        catch(...){self->exit=true;self->shared.interrupt(true);return 0;}
    }
    const wchar_t* windowTitle()const{
        return editor.testing?tr(L"SignalEQ · Test ohne Speichern",L"SignalEQ · Test mode (changes not saved)"):title;
    }
    void create(HINSTANCE instance){
        ImGui_ImplWin32_EnableDpiAwareness();
        appIcon=icon();
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=proc;wc.hInstance=instance;
        wc.hIcon=appIcon;wc.hIconSm=appIcon;wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
        wc.lpszClassName=windowClass;
        win(RegisterClassExW(&wc)!=0,"Fensterklasse");
        RECT area{};win(SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0),"Bildschirm");
        int aw=area.right-area.left,ah=area.bottom-area.top;
        RECT border{};AdjustWindowRectEx(&border,WS_OVERLAPPEDWINDOW,FALSE,0);
        int dx=border.right-border.left,dy=border.bottom-border.top;
        float k=editor.scale=std::min({GetDpiForSystem()/96.f,(aw-dx-8)/1030.f,(ah-dy-8)/690.f});
        require(k>.35f,"Bildschirm zu klein");
        minWidth=LONG(1010*k)+dx;minHeight=LONG(680*k)+dy;
        int w=std::min(aw-8,int(1240*k)+dx),h=std::min(ah-8,int(820*k)+dy);
        window=CreateWindowExW(0,windowClass,windowTitle(),WS_OVERLAPPEDWINDOW,
                area.left+(aw-w)/2,area.top+(ah-h)/2,w,h,nullptr,nullptr,instance,this);
        win(window!=nullptr,"Fenster erstellen");
        BOOL dark=TRUE;DwmSetWindowAttribute(window,20,&dark,sizeof(dark));
        im::CreateContext();
        auto& io=im::GetIO();io.IniFilename=io.LogFilename=nullptr;
        wchar_t root[MAX_PATH]{};win(GetWindowsDirectoryW(root,MAX_PATH)!=0,"Windows-Ordner");
        auto base=utf8(root)+"\\Fonts\\";
        editor.fonts.load((base+"segoeui.ttf").c_str(),(base+"seguisb.ttf").c_str(),k);
        gui=ImGui_ImplWin32_Init(window);
        require(gui,"Win32-Oberfläche");
    }
public:
    void run(HINSTANCE instance,bool trayMode,bool testing,bool unattended){
        editor.testing=testing;
        // The PE resource stays mapped for the lifetime of the program.
        auto notices=FindResourceW(instance,MAKEINTRESOURCEW(101),MAKEINTRESOURCEW(10));
        if(notices){
            auto bytes=static_cast<const char*>(LockResource(LoadResource(instance,notices)));
            if(bytes)editor.notices={bytes,SizeofResource(instance,notices)};
        }
        try{
            auto mode=store.startup(testing,unattended,[](const std::wstring& oldPath,const std::wstring& newPath){
                auto prompt=L"Autostart auf diesen Ordner umstellen?\n\nBisher\n"+oldPath+
                    L"\n\nNeu\n"+newPath+
                    L"\n\nMit Ja startet diese Kopie künftig bei der Anmeldung. "
                    L"Deine gespeicherten Profile bleiben erhalten.\n\n"
                    L"Mit Nein bleibt der bisherige Eintrag bestehen und diese Kopie läuft im Testmodus.";
                if(language==Language::english)
                    prompt=L"Use this folder for Windows startup?\n\nCurrent path\n"+oldPath+
                        L"\n\nNew path\n"+newPath+
                        L"\n\nChoose Yes to start this copy at sign-in and keep your profiles. "
                        L"Choose No to keep the current startup entry and run this copy in test mode.";
                return MessageBoxW(nullptr,prompt.c_str(),tr(L"SignalEQ · Autostart übernehmen",L"SignalEQ · Change startup path"),
                    MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES;
            });
            editor.minimized=mode==StartupMode::tray;
            editor.automatic=editor.minimized || mode==StartupMode::window;
            trayMode=trayMode && editor.minimized;
            testing=editor.testing=mode==StartupMode::testing;
            if(testing)trayMode=false;
        }
        catch(const std::exception& e){
            // A separately extracted update must not overwrite an existing
            // installation's settings while its startup path is in use.
            testing=editor.testing=true;
            editor.notify(displayMessage(e.what()));trayMode=false;
        }
        store.load(editor.book,shared,testing);
        editor.current=shared.selection();
        editor.armed=shared.armed.load();editor.openSetup=!editor.armed;
        editor.selected=editor.book.profile().shape.count?0:-1;
        try{journal.start(store.data.logs);}catch(...){journal.failed=true;}
        journal.note(testing?"Test mode, settings will not be saved":"Normal mode");
        shared.testing=editor.testing;
        create(instance);
        addTray();
        if(!trayMode)show();
        shared.configure(editor.book);
        sound=std::thread([this]{audioLoop(shared);});
        while(!exit){
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                if(msg.message==WM_QUIT){exit=true;break;}
                TranslateMessage(&msg);DispatchMessageW(&msg);
            }
            if(exit)break;
            if(shared.visible && !IsIconic(window)){
                editor.status=shared.read(&levels);
                gpu.frame(window);editor.draw(levels);gpu.present();
            }else if(gpu.bound)gpu.release();
            act();sync();if(exit)break;
            MsgWaitForMultipleObjectsEx(0,nullptr,shared.visible?25:INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }
        save();
    }
    ~App(){
        shared.interrupt(true);if(sound.joinable())sound.join();
        journal.finish();
        if(registered)Shell_NotifyIconW(NIM_DELETE,&tray);
        gpu.release();
        if(gui){gui=false;ImGui_ImplWin32_Shutdown();}
        if(im::GetCurrentContext())im::DestroyContext();
        if(window)DestroyWindow(window);
        if(appIcon)DestroyIcon(appIcon);
    }
};
struct Desktop {
    Desktop(){check(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED),"COM");}
    ~Desktop(){CoUninitialize();}
};
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR arg,int){
    using namespace eq;
    try{
        language=DataPaths(envPath(L"LOCALAPPDATA")).loadLanguage();
        Handle mutex(CreateMutexW(nullptr,FALSE,L"Local\\SpotifyEQ.Realtek.Win11"));
        DWORD state=GetLastError();
        win(mutex.value!=nullptr,"Programmsperre");
        bool remove=!_wcsicmp(arg,L"--remove");
        if(state==ERROR_ALREADY_EXISTS){
            if(remove || !_wcsicmp(arg,L"--test"))MessageBoxW(nullptr,tr(L"Zuerst im Tray auf Beenden klicken und dann erneut starten.",L"Choose Exit in the tray menu first, then try again."),title,MB_ICONINFORMATION);
            else if(auto window=FindWindowW(windowClass,nullptr))PostMessageW(window,bringForward,0,0);
            return 0;
        }
        Desktop desktop;
        if(remove){
            if(MessageBoxW(nullptr,tr(L"Vorher die Quell-App im Lautstärkemixer auf Standard zurückstellen.\n\n"
                L"Autostart, EQ-Profile, Spracheinstellung und beide lokalen Diagnoselogs für dieses Windows-Konto löschen?",
                L"First, set the source app back to Default in the Windows volume mixer.\n\n"
                L"Remove startup, EQ profiles, language settings and both local logs for this Windows account?"),
                title,MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES){
                Storage{}.remove();
                MessageBoxW(nullptr,tr(L"Einstellungen entfernt. Der entpackte Programmordner kann jetzt gelöscht werden.",L"Settings removed. You can now delete the extracted program folder."),title,MB_OK);
            }
            return 0;
        }
        auto app=std::make_unique<App>();bool tray=!_wcsicmp(arg,L"--tray");
        app->run(instance,tray,!_wcsicmp(arg,L"--test"),tray || !_wcsicmp(arg,L"--startup"));
        return 0;
    }catch(const std::exception& e){
        auto text=wide(displayMessage(e.what()))+tr(L"\n\nFür direkten Ton im Windows-Lautstärkemixer die Quell-App auf Standard stellen.",L"\n\nFor direct playback, set the source app to Default in the Windows volume mixer.");
        MessageBoxW(nullptr,text.c_str(),title,MB_ICONERROR);return 1;
    }
}
