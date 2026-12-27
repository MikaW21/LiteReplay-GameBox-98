#include "../src/retro_desktop.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool pass,const char* description){
    if(!pass)throw std::runtime_error(description);
    std::cout<<"PASS "<<description<<'\n';
}
int intensity(uint32_t pixel){
    return int(pixel&255)+int((pixel>>8)&255)+int((pixel>>16)&255);
}
void pixelsAndCache(){
    lr::CrtSurface output;
    lr::CrtDisplay crt;
    int builds=0;
    auto white=[&](HDC dc,int w,int h){
        RECT area{0,0,w,h};
        FillRect(dc,&area,GetSysColorBrush(COLOR_WINDOW));
        ++builds;
    };
    check(output.create(nullptr,800,600),"allocate desktop DIB");
    check(crt.paint(output.dc(),800,600,0,0,false,white),"first render builds CRT cache");
    GdiFlush();
    auto center=output.line(300)[399];
    check(intensity(center)>690,"bright phosphor retains highlights without integer overflow");
    check(intensity(center)>intensity(output.line(301)[399]),"adjacent scanlines differ in brightness");
    check(output.line(301)[399]!=output.line(301)[400],"pixel mask has distinct RGB phases");
    check(intensity(center)>intensity(output.line(0)[0])+70,"corner light falloff");
    auto expected=output.line(301)[400];
    lr::CrtSurface shortcut;
    check(shortcut.create(nullptr,115,78),"allocate shortcut DIB");
    check(crt.paint(shortcut.dc(),800,600,395,292,false,white),"draw partial desktop behind an icon");
    GdiFlush();
    check(shortcut.line(9)[5]==expected&&builds==1,"icon and wallpaper share the exact cached pixel");
    check(crt.paint(output.dc(),810,604,0,0,true,white)&&builds==1,"live resize stretches cache");
    check(crt.paint(output.dc(),810,604,0,0,false,white)&&builds==2,"resize completion regenerates pixel grid once");
    crt.clear();
    check(crt.paint(shortcut.dc(),1,1,0,0,false,white)&&builds==3,"minimum window size after clearing cache");
    for(auto size:{SIZE{1920,1080},SIZE{3840,2160}}){
        check(output.create(nullptr,size.cx,size.cy),"allocate high-resolution desktop");
        auto begin=std::chrono::steady_clock::now();
        check(crt.paint(output.dc(),size.cx,size.cy,0,0,false,white),"render at native resolution");
        GdiFlush();
        auto elapsed=std::chrono::steady_clock::now()-begin;
        std::cout<<"INFO "<<size.cx<<" x "<<size.cy<<" cold render "
            <<std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count()<<" ms\n";
    }
}
void toggle(){
    INITCOMMONCONTROLSEX common{sizeof(common),ICC_WIN95_CLASSES};
    InitCommonControlsEx(&common);
    auto path=std::filesystem::temp_directory_path()/(L"lr-crt-"+std::to_wstring(GetCurrentProcessId())+
        L"-"+std::to_wstring(GetTickCount64())+L".ini");
    HWND host=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,800,600,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    check(host!=nullptr,"create isolated desktop host");
    WritePrivateProfileStringW(L"Win98",L"CRTDisplay",L"1",path.c_str());
    {
        lr::RetroDesktop desktop;
        auto font=static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        desktop.init(host,font,[](int,bool){},[](int,int,int){},path.wstring());
        check(desktop.command(1591)&&!GetPrivateProfileIntW(L"Win98",L"CRTDisplay",1,path.c_str()),
            "saved on state loaded and desktop menu persists off");
        check(desktop.command(1591)&&GetPrivateProfileIntW(L"Win98",L"CRTDisplay",0,path.c_str()),
            "desktop menu persists on");
        DestroyWindow(host);
    }
    DeleteFileW(path.c_str());
}
}

int main(){
    try{pixelsAndCache();toggle();}
    catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
