#pragma once
#include "ui_theme.hpp"
#include "crt_display.hpp"
#include <windowsx.h>
#include <functional>
#include <stdexcept>

namespace lr {
class RetroDesktop {
public:
    static constexpr int Count=9,About=7,Prompt=8;
    static constexpr int OpenBase=800,ShortcutBase=1500,TaskBase=1520,Start=1540,ShowDesktop=1541,
        CaptureTray=1542,OverlayTray=1543,ClockId=1544,DirectToggle=1596;
    static constexpr int ActionBase=2300,GameHistory=1730,QuickScreenshot=1731,RegionScreenshot=1732;
    static constexpr int DesktopIconCount=21;
    static constexpr UINT_PTR ClockTimer=81;
private:
    struct Pane {
        RetroDesktop* desktop{};
        int index{};
        HWND window{},body{},title{},minimize{},maximize{},close{};
        RECT normal{};
        POINT start{};
        RECT startBox{};
        bool open=false,hidden=false,maximized=false,sizing=false,dragging=false,positioned=false;
    };
    static constexpr int Bar=37,Caption=26,Border=4;
    static constexpr COLORREF wallpaper=RGB(0,112,112);
    HWND root_{},start_{},showDesk_{},capture_{},overlay_{},clock_{},taskTips_{};
    HFONT font_{},bold_{};
    HBITMAP background_{};
    mutable CrtDisplay display_;
    std::wstring settingsFile_;
    bool crt_=false,resizing_=false;
    static std::wstring assetPath(const wchar_t* name){
        wchar_t path[MAX_PATH]{};GetModuleFileNameW(nullptr,path,MAX_PATH);
        std::wstring folder(path);folder.resize(folder.find_last_of(L"\\/")+1);
        return folder+L"assets\\"+name;
    }
    void paintPlain(HDC dc,int width,int height,int offsetX,int offsetY)const{
        RECT target{-offsetX,-offsetY,width-offsetX,height-offsetY};
        BITMAP info{};
        if(!background_||!GetObjectW(background_,sizeof(info),&info)){
            lr_ui::fill(dc,target,wallpaper);return;
        }
        HDC source=CreateCompatibleDC(dc);
        if(!source){lr_ui::fill(dc,target,wallpaper);return;}
        auto previous=SelectObject(source,background_);
        const int cropW=std::clamp(int(double(info.bmHeight)*width/height),1,int(info.bmWidth));
        const int cropH=std::clamp(int(double(info.bmWidth)*height/width),1,int(info.bmHeight));
        int saved=SaveDC(dc);SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,-offsetX,-offsetY,nullptr);
        if(!StretchBlt(dc,-offsetX,-offsetY,width,height,source,(info.bmWidth-cropW)/2,(info.bmHeight-cropH)/2,
                       cropW,cropH,SRCCOPY))lr_ui::fill(dc,target,wallpaper);
        RestoreDC(dc,saved);SelectObject(source,previous);DeleteDC(source);
    }
    void paintBackground(HDC dc,int offsetX=0,int offsetY=0)const{
        auto r=area();
        if(crt_&&display_.paint(dc,r.right,r.bottom,offsetX,offsetY,resizing_,
            [this](HDC surface,int w,int h){paintPlain(surface,w,h,0,0);}))return;
        paintPlain(dc,r.right,r.bottom,offsetX,offsetY);
    }
    void modulateChrome(HDC dc,RECT box,HWND item)const{
        if(!crt_)return;
        POINT origin{box.left,box.top};
        MapWindowPoints(item,root_,&origin,1);
        display_.chrome(dc,box,origin.y,area().bottom);
    }
    std::array<Pane,Count> panes_{};
    struct Action { int command; const wchar_t* zh; const wchar_t* en; };
    // The order also selects the matching 16/32 px ICO (starting at 9.ico).
    static constexpr std::array<Action,DesktopIconCount-Count> actions_{{
        {1592,L"游戏资料库",L"Game Library"},
        {GameHistory,L"会话记录",L"Game Sessions"},
        {1593,L"磁盘空间",L"Disk Space"},
        {DirectToggle,L"直接录屏",L"Record Screen"},
        {QuickScreenshot,L"全屏截图",L"Screenshot"},
        {RegionScreenshot,L"区域截图",L"Region Capture"},
        {OverlayTray,L"性能覆盖层",L"Performance HUD"},
        {106,L"游戏悬浮窗与提示音",L"Game Overlay & Sounds"},
        {101,L"保存回放",L"Save Replay"},
        {103,L"录像文件夹",L"Recordings Folder"},
        {100,L"开启回放",L"Start Replay"},
        {1591,L"CRT 显示效果",L"CRT Display"}
    }};
    std::array<HWND,DesktopIconCount> shortcut_{};
    std::array<HWND,Count> task_{};
    std::array<std::wstring,Count> names_;
    std::array<int,Count> order_{0,1,2,3,4,5,6,7,8};
    std::function<void(int,bool)> visibility_;
    std::function<void(int,int,int)> resize_;
    int active_=-1;
    bool english_=false,recording_=false,overlayOn_=false,promptUnlocked_=false;
    std::wstring directLabel_;
    bool directEnabled_=true;
    const wchar_t* lang(const wchar_t* zh,const wchar_t* en)const{return english_?en:zh;}
    const wchar_t* captureLabel()const{
        return recording_?lang(L"■ 停止回放",L"■ Stop replay"):lang(L"● 开始回放",L"● Start replay");
    }
    const wchar_t* shortcutLabel(int i)const{
        if(i<Count)return names_[i].c_str();
        const auto& action=actions_[i-Count];
        if(action.command==DirectToggle&&!directLabel_.empty())return directLabel_.c_str();
        if(action.command==100&&recording_)return lang(L"停止回放",L"Stop Replay");
        if(action.command==OverlayTray&&overlayOn_)return lang(L"隐藏性能覆盖层",L"Hide Performance HUD");
        return lang(action.zh,action.en);
    }
    static HWND child(HWND parent,const wchar_t* type,const wchar_t* text,int id,DWORD style,HFONT font){
        HWND h=CreateWindowExW(0,type,text,WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|style,0,0,1,1,parent,
            reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
        if(!h)throw std::runtime_error("Cannot create desktop control");
        SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
        return h;
    }
    RECT area()const{
        RECT r{};GetClientRect(root_,&r);r.bottom=std::max(1L,r.bottom-Bar);
        r.right=std::max(1L,r.right);return r;
    }
    RECT bounds(Pane& p)const{
        auto r=area();
        if(p.maximized)return {0,0,r.right,r.bottom};
        int w=std::clamp(int(p.normal.right-p.normal.left),std::min(390,int(r.right)),int(r.right));
        int h=std::clamp(int(p.normal.bottom-p.normal.top),std::min(210,int(r.bottom)),int(r.bottom));
        int x=std::clamp(int(p.normal.left),0,int(r.right)-w);
        int y=std::clamp(int(p.normal.top),0,int(r.bottom)-h);
        return {x,y,x+w,y+h};
    }
    void place(Pane& p){
        auto box=bounds(p);
        SetWindowPos(p.window,nullptr,box.left,box.top,box.right-box.left,box.bottom-box.top,
            SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
    }
    void reflow(Pane& p){
        RECT client{};GetClientRect(p.window,&client);
        const int w=client.right;
        MoveWindow(p.title,4,4,std::max(1,w-8),Caption,TRUE);
        const int buttonWidth=24;
        const int x=w-4;
        MoveWindow(p.minimize,x-buttonWidth*3-8,7,buttonWidth,20,TRUE);
        MoveWindow(p.maximize,x-buttonWidth*2-7,7,buttonWidth,20,TRUE);
        MoveWindow(p.close,x-buttonWidth-4,7,buttonWidth,20,TRUE);
        if(!p.body)return;
        int height=std::max(1,int(client.bottom)-Caption-Border-10);
        int width=std::max(1,w-Border*2);
        MoveWindow(p.body,Border,Caption+Border,width,height,TRUE);
        resize_(p.index,width,height);
    }
    void refreshCaption(Pane& p){
        SetWindowTextW(p.title,names_[p.index].c_str());
        SetWindowTextW(p.window,names_[p.index].c_str());
        SetWindowTextW(p.minimize,lang(L"最小化",L"Minimize"));
        SetWindowTextW(p.maximize,p.maximized?lang(L"还原",L"Restore"):lang(L"最大化",L"Maximize"));
        SetWindowTextW(p.close,lang(L"关闭",L"Close"));
        InvalidateRect(p.title,nullptr,TRUE);
        InvalidateRect(p.maximize,nullptr,FALSE);
    }
    void activate(int i){
        if(!visible(i))return; SetWindowPos(panes_[i].window,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); if(active_==i)return;
        int previous=active_;active_=i;
        auto it=std::find(order_.begin(),order_.end(),i);
        std::rotate(it,it+1,order_.end());
        SetWindowPos(panes_[i].window,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        if(previous>=0){refreshCaption(panes_[previous]);InvalidateRect(task_[previous],nullptr,FALSE);}
        refreshCaption(panes_[i]);InvalidateRect(task_[i],nullptr,FALSE);
    }
    void hide(int index,bool close){
        auto& p=panes_[index];
        const bool wasVisible=visible(index);
        if(close){p.open=false;p.hidden=false;}
        else if(p.open)p.hidden=true;
        if(wasVisible){
            ShowWindow(p.window,SW_HIDE);
            if(active_==index){
                active_=-1;
                for(auto i=order_.rbegin();i!=order_.rend();++i)if(visible(*i)){activate(*i);break;}
            }
            visibility_(index,false);
        }
        layoutBar();
    }
    void maximize(Pane& p){
        p.maximized=!p.maximized;
        place(p);refreshCaption(p);
    }
    static LRESULT CALLBACK frameProc(HWND h,UINT msg,WPARAM w,LPARAM l){
        auto p=reinterpret_cast<Pane*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(msg==WM_NCCREATE){
            p=static_cast<Pane*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(p));
        }
        if(!p)return DefWindowProcW(h,msg,w,l);
        auto& self=*p->desktop;
        switch(msg){
        case WM_ERASEBKGND:{
            RECT r{};GetClientRect(h,&r);auto dc=reinterpret_cast<HDC>(w);
            FillRect(dc,&r,lr_ui::paintBrushes().canvas);lr_ui::bevel(dc,r,false);
            if(!p->maximized){
                for(int i=3;i<=7;i+=2)
                    lr_ui::fill(dc,{r.right-i-2,r.bottom-6,r.right-i,r.bottom-4},RGB(95,95,95));
            }
            return 1;}
        case WM_SIZE:if(p->title)self.reflow(*p);return 0;
        case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:return lr_ui::color(h,msg,w,l);
        case WM_DRAWITEM:
            if(w>=1&&w<=3){
                auto& info=*reinterpret_cast<DRAWITEMSTRUCT*>(l);
                RECT r=info.rcItem;
                UINT state=w==1?DFCS_CAPTIONMIN:w==3?DFCS_CAPTIONCLOSE:
                    p->maximized?DFCS_CAPTIONRESTORE:DFCS_CAPTIONMAX;
                if(info.itemState&ODS_SELECTED)state|=DFCS_PUSHED;
                DrawFrameControl(info.hDC,&r,DFC_CAPTION,state);
                if(info.itemState&ODS_FOCUS){InflateRect(&r,-4,-4);DrawFocusRect(info.hDC,&r);}
                return TRUE;
            }
            if(w==4){
                auto& info=*reinterpret_cast<DRAWITEMSTRUCT*>(l);RECT r=info.rcItem;
                const bool selected=self.active_==p->index;
                if(selected)lr_ui::classicCaption(info.hDC,r);
                else lr_ui::fill(info.hDC,r,RGB(95,99,109));
                self.modulateChrome(info.hDC,r,info.hwndItem);
                pixelIcon(info.hDC,p->index,r.left+5,r.top+5,1);
                r.left+=25;r.right-=90;
                lr_ui::label(info.hDC,info.hwndItem,r,RGB(255,255,255),self.names_[p->index].c_str(),DT_LEFT|DT_NOPREFIX);
                return TRUE;
            }
            break;
        case WM_COMMAND:
            if(LOWORD(w)==1||LOWORD(w)==3){
                PostMessageW(self.root_,WM_COMMAND,1600+p->index+(LOWORD(w)==3?Count:0),0);return 0;
            }
            if(LOWORD(w)==2){self.maximize(*p);return 0;}
            break;
        case WM_LBUTTONDOWN:{
            self.activate(p->index);
            RECT r{};GetClientRect(h,&r);
            int x=GET_X_LPARAM(l),y=GET_Y_LPARAM(l);
            p->sizing=!p->maximized&&x>=r.right-12&&y>=r.bottom-12;
            if(p->sizing){p->start={x,y};ClientToScreen(h,&p->start);p->startBox=self.bounds(*p);SetCapture(h);}
            return 0;}
        case WM_SETCURSOR:{
            POINT pt{};GetCursorPos(&pt);ScreenToClient(h,&pt);
            RECT r{};GetClientRect(h,&r);
            if(!p->maximized&&pt.x>=r.right-12&&pt.y>=r.bottom-12){SetCursor(LoadCursorW(nullptr,IDC_SIZENWSE));return TRUE;}
            break;}
        case WM_MOUSEMOVE:
            if(p->sizing&&GetCapture()==h){
                POINT pt{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ClientToScreen(h,&pt);
                p->normal=p->startBox;
                p->normal.right+=pt.x-p->start.x;
                p->normal.bottom+=pt.y-p->start.y;
                auto area=self.area();
                p->normal.right=std::clamp(p->normal.right,std::min(area.right,p->normal.left+390),area.right);
                p->normal.bottom=std::clamp(p->normal.bottom,std::min(area.bottom,p->normal.top+210),area.bottom);
                self.place(*p);
            }
            return 0;
        case WM_LBUTTONUP:if(p->sizing){p->sizing=false;ReleaseCapture();}return 0;
        case WM_CAPTURECHANGED:p->sizing=false;return 0;
        }
        return DefWindowProcW(h,msg,w,l);
    }
    static LRESULT CALLBACK titleProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
        auto& p=*reinterpret_cast<Pane*>(data);auto& desktop=*p.desktop;
        switch(msg){
        case WM_LBUTTONDOWN:
            desktop.activate(p.index);
            if(!p.maximized){
                p.start={GET_X_LPARAM(l),GET_Y_LPARAM(l)};ClientToScreen(h,&p.start);
                p.startBox=desktop.bounds(p);SetCapture(h);p.dragging=GetCapture()==h;
            }
            return 0;
        case WM_CONTEXTMENU:
            desktop.contextMenu(h,l);return 0;
        case WM_LBUTTONDBLCLK:
            p.dragging=false;if(GetCapture()==h)ReleaseCapture();desktop.maximize(p);return 0;
        case WM_MOUSEMOVE:
            if(p.dragging&&GetCapture()==h){
                POINT pt{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ClientToScreen(h,&pt);p.normal=p.startBox;
                OffsetRect(&p.normal,pt.x-p.start.x,pt.y-p.start.y);
                p.normal=desktop.bounds(p);desktop.place(p);
            }
            return 0;
        case WM_LBUTTONUP:if(p.dragging){p.dragging=false;ReleaseCapture();}return 0;
        case WM_CAPTURECHANGED:p.dragging=false;return 0;
        case WM_NCDESTROY:RemoveWindowSubclass(h,titleProc,1);break;
        }
        return DefSubclassProc(h,msg,w,l);
    }
    struct BarLayout { int start,desktop,capture,hud,clock; };
    BarLayout barWidths(int width)const{
        if(width<700)return {61,40,81,43,53};
        if(width<980)return {70,74,94,53,62};
        return {94,88,114,72,85};
    }
    void layoutBar(){
        auto r=area();const int y=r.bottom;
        auto sizes=barWidths(r.right);
        const int trayX=int(r.right)-sizes.hud-sizes.clock-9;
        int x=5;
        auto button=[&](HWND item,int width){
            MoveWindow(item,x,y+5,width,27,TRUE);x+=width+4;
        };
        button(start_,sizes.start);button(showDesk_,sizes.desktop);button(capture_,sizes.capture);
        MoveWindow(overlay_,trayX,y+7,sizes.hud,23,TRUE);
        MoveWindow(clock_,trayX+sizes.hud+3,y+8,sizes.clock,21,TRUE);
        int count=0;for(const auto& p:panes_)if(p.open)++count;
        int available=std::max(0,trayX-4-x);
        for(int i=0;i<Count;++i){
            if(panes_[i].open){
                int width=std::min(158,available/count);
                MoveWindow(task_[i],x,y+5,std::max(1,width-2),27,TRUE);
                available-=width;--count;x+=width;
            }
            ShowWindow(task_[i],panes_[i].open?SW_SHOWNA:SW_HIDE);
        }
        InvalidateRect(root_,nullptr,TRUE);
    }
    void tip(HWND control,UINT message){
        if(!taskTips_||!control)return;
        TOOLINFOW info{TTTOOLINFOW_V2_SIZE};
        info.uFlags=TTF_IDISHWND|TTF_SUBCLASS;
        info.hwnd=root_;
        info.uId=reinterpret_cast<UINT_PTR>(control);
        info.lpszText=LPSTR_TEXTCALLBACKW;
        SendMessageW(taskTips_,message,0,reinterpret_cast<LPARAM>(&info));
    }
    void menu(){
        HMENU menu=CreatePopupMenu();if(!menu)return;
        AppendMenuW(menu,MF_STRING,1592,lang(L"游戏资料库",L"Game Library"));
        AppendMenuW(menu,MF_STRING|(directEnabled_?MF_ENABLED:MF_GRAYED),DirectToggle,directLabel_.c_str());
        HMENU programs=CreatePopupMenu();
        if(!programs){DestroyMenu(menu);return;}
        AppendMenuW(menu,MF_OWNERDRAW,OpenBase,reinterpret_cast<LPCWSTR>(INT_PTR(1)));
        AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(programs),lang(L"程序",L"Programs"));
        for(int i:{1,3,2,5,4})
            AppendMenuW(programs,MF_OWNERDRAW,OpenBase+i,reinterpret_cast<LPCWSTR>(INT_PTR(i+1)));
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        for(int i:{6,7})
            AppendMenuW(menu,MF_OWNERDRAW,OpenBase+i,reinterpret_cast<LPCWSTR>(INT_PTR(i+1)));
        AppendMenuW(menu,MF_STRING|(crt_?MF_CHECKED:MF_UNCHECKED),1591,lang(L"CRT 显示效果",L"CRT display effect")); AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(menu,MF_OWNERDRAW,1590,reinterpret_cast<LPCWSTR>(INT_PTR(20)));
        RECT r{};GetWindowRect(start_,&r);
        UINT choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_LEFTALIGN|TPM_BOTTOMALIGN|TPM_RIGHTBUTTON,
            r.left,r.top,0,root_,nullptr);
        DestroyMenu(menu);
        if(choice)SendMessageW(root_,WM_COMMAND,choice,0);
    }
public:
    ~RetroDesktop(){if(bold_)DeleteObject(bold_);if(background_)DeleteObject(background_);}
    static void pixelIcon(HDC dc,int id,int x,int y,int scale){
        struct IconFrames {
            std::array<std::array<HICON,DesktopIconCount>,2> frames{};
            IconFrames(){
                for(int index=0;index<DesktopIconCount;++index){
                    auto path=assetPath((std::to_wstring(index)+L".ico").c_str());
                    for(int frame=0;frame<2;++frame){
                        const int pixels=frame?32:16;
                        frames[frame][index]=reinterpret_cast<HICON>(LoadImageW(nullptr,path.c_str(),IMAGE_ICON,
                            pixels,pixels,LR_LOADFROMFILE));
                    }
                }
            }
            ~IconFrames(){for(auto& row:frames)for(auto icon:row)if(icon)DestroyIcon(icon);}
        };
        static const IconFrames icons;
        if(id>=0&&id<DesktopIconCount){
            auto icon=icons.frames[scale==1?0:1][id];
            if(icon){DrawIconEx(dc,x,y,icon,16*scale,16*scale,0,nullptr,DI_NORMAL);return;}
        }
        int saved=SaveDC(dc);
        SetMapMode(dc,MM_ANISOTROPIC);SetWindowOrgEx(dc,0,0,nullptr);
        SetViewportOrgEx(dc,x,y,nullptr);SetWindowExtEx(dc,32,32,nullptr);SetViewportExtEx(dc,16*scale,16*scale,nullptr);
        constexpr COLORREF colors[]={RGB(30,151,166),RGB(220,70,64),RGB(103,101,194),RGB(224,165,49),RGB(46,139,199),RGB(44,159,109),RGB(111,126,147),RGB(63,126,207),RGB(79,145,116)};
        auto brush=CreateSolidBrush(colors[std::clamp(id,0,8)]);auto pen=CreatePen(PS_SOLID,1,RGB(235,245,255));
        SelectObject(dc,brush);SelectObject(dc,pen);RoundRect(dc,2,2,30,30,8,8);
        auto line=[&](int a,int b,int c,int d){MoveToEx(dc,a,b,nullptr);LineTo(dc,c,d);};
        SelectObject(dc,GetStockObject(NULL_BRUSH));
        if(id==1){SelectObject(dc,GetStockObject(WHITE_BRUSH));Ellipse(dc,10,10,22,22);}
        else if(id==2){POINT v[]={{12,8},{24,16},{12,24}};SelectObject(dc,GetStockObject(WHITE_BRUSH));Polygon(dc,v,3);}
        else if(id==3){Rectangle(dc,6,12,26,24);line(6,12,6,8);line(6,8,15,8);line(15,8,18,12);}
        else if(id==5){line(8,24,8,16);line(16,24,16,8);line(24,24,24,12);}
        else if(id==4||id==6){for(int j=8;j<=24;j+=8){line(j,8,j,24);line(j-3,j==16?18:12,j+4,j==16?18:12);}}
        else if(id==7){Ellipse(dc,14,6,18,10);line(16,14,16,24);line(12,24,20,24);}
        else if(id==8){line(8,10,14,16);line(14,16,8,22);line(16,22,24,22);}
        else{RoundRect(dc,6,8,26,22,3,3);line(12,26,20,26);}
        RestoreDC(dc,saved);DeleteObject(brush);DeleteObject(pen);
    }
    void init(HWND root,HFONT font,std::function<void(int,bool)> visibility,std::function<void(int,int,int)> resize,const std::wstring& settingsFile){
        settingsFile_=settingsFile;
        crt_=GetPrivateProfileIntW(L"Win98",L"CRTDisplay",0,settingsFile_.c_str())!=0;
        background_=reinterpret_cast<HBITMAP>(LoadImageW(nullptr,assetPath(L"wallpaper.bmp").c_str(),
            IMAGE_BITMAP,0,0,LR_LOADFROMFILE|LR_CREATEDIBSECTION));
        root_=root;font_=font;visibility_=std::move(visibility);resize_=std::move(resize);
        bold_=lr_ui::makeFont(15,FW_BOLD,L"Tahoma");
        WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=frameProc;
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.lpszClassName=L"LiteReplayRetroFrame";
        if(!RegisterClassW(&cls))throw std::runtime_error("Cannot register desktop window frame");
        for(int i=0;i<Count;++i){
            auto& p=panes_[i];p.desktop=this;p.index=i;
            p.window=CreateWindowExW(WS_EX_CONTROLPARENT,cls.lpszClassName,L"",WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,
                0,0,1,1,root,nullptr,cls.hInstance,&p);
            if(!p.window)throw std::runtime_error("Cannot create desktop window frame");
            p.title=child(p.window,L"STATIC",L"",4,SS_OWNERDRAW|SS_NOTIFY|WS_CLIPSIBLINGS,bold_);
            SetWindowSubclass(p.title,titleProc,1,reinterpret_cast<DWORD_PTR>(&p));
            p.minimize=child(p.window,L"BUTTON",L"",1,BS_OWNERDRAW|WS_TABSTOP|WS_CLIPSIBLINGS,bold_);
            p.maximize=child(p.window,L"BUTTON",L"",2,BS_OWNERDRAW|WS_TABSTOP|WS_CLIPSIBLINGS,bold_);
            p.close=child(p.window,L"BUTTON",L"",3,BS_OWNERDRAW|WS_TABSTOP|WS_CLIPSIBLINGS,bold_);
            SetWindowPos(p.title,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);
            shortcut_[i]=child(root,L"BUTTON",L"",ShortcutBase+i,BS_OWNERDRAW|WS_TABSTOP,font_);
            task_[i]=child(root,L"BUTTON",L"",TaskBase+i,BS_OWNERDRAW|WS_TABSTOP,font_);
            ShowWindow(task_[i],SW_HIDE);
        }
        ShowWindow(shortcut_[Prompt],SW_HIDE);
        for(int i=Count;i<DesktopIconCount;++i)
            shortcut_[i]=child(root,L"BUTTON",L"",ActionBase+i-Count,BS_OWNERDRAW|WS_TABSTOP,font_);
        start_=child(root,L"BUTTON",L"",Start,BS_OWNERDRAW|WS_TABSTOP,bold_);
        showDesk_=child(root,L"BUTTON",L"",ShowDesktop,BS_OWNERDRAW|WS_TABSTOP,font_);
        capture_=child(root,L"BUTTON",L"REC",CaptureTray,BS_OWNERDRAW|WS_TABSTOP,bold_);
        overlay_=child(root,L"BUTTON",L"HUD",OverlayTray,BS_OWNERDRAW|WS_TABSTOP,bold_);
        clock_=child(root,L"STATIC",L"",ClockId,SS_CENTER|SS_CENTERIMAGE|SS_SUNKEN,font_);
        taskTips_=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
            CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,root,nullptr,cls.hInstance,nullptr);
        for(auto item:task_)tip(item,TTM_ADDTOOLW);
        for(auto item:shortcut_)tip(item,TTM_ADDTOOLW);
        for(auto item:{start_,showDesk_,capture_,overlay_})tip(item,TTM_ADDTOOLW);
        tick();
    }
    bool tooltip(NMHDR* header)const{
        if(!header||header->hwndFrom!=taskTips_||header->code!=TTN_GETDISPINFOW)return false;
        auto info=reinterpret_cast<NMTTDISPINFOW*>(header);
        GetWindowTextW(reinterpret_cast<HWND>(header->idFrom),info->szText,80);
        info->lpszText=info->szText;
        return true;
    }
    HWND frame(int i)const{return panes_[i].window;}
    void attach(int i,HWND body){panes_[i].body=body;}
    bool visible(int i)const{return panes_[i].open&&!panes_[i].hidden;}
    void localize(bool english,const std::array<std::wstring,Count>& names){
        english_=english;names_=names;
        SetWindowTextW(start_,lang(L"开始",L"Start"));
        SetWindowTextW(showDesk_,lang(L"显示桌面",L"Desktop"));
        SetWindowTextW(capture_,captureLabel());
        SetWindowTextW(overlay_,lang(L"性能覆盖层",L"Performance HUD"));
        for(int i=0;i<Count;++i){
            refreshCaption(panes_[i]);
            SetWindowTextW(task_[i],names_[i].c_str());
        }
        for(int i=0;i<DesktopIconCount;++i)SetWindowTextW(shortcut_[i],shortcutLabel(i));
        lr_ui::redraw(root_);
    }
    void show(int i){
        auto& p=panes_[i];
        const bool opening=!visible(i);
        if(!p.positioned){
            const int widths[]={720,690,1135,864,814,838,718,500,665};
            const int heights[]={555,785,748,684,783,775,681,442,470};
            const int offset=(i%5)*23;
            const auto r=area();
            int x=std::min(127+offset,std::max(0,int(r.right)-widths[i]));
            int y=std::min(28+offset,std::max(0,int(r.bottom)-heights[i]));
            p.normal={x,y,x+widths[i],y+heights[i]};p.positioned=true;
        }
        place(p);p.open=true;p.hidden=false;
        ShowWindow(p.window,SW_SHOWNA);
        activate(i);layoutBar();
        if(opening)visibility_(i,true);
        if(i!=Prompt&&IsWindowVisible(root_)&&!(GetFocus()==p.window||IsChild(p.window,GetFocus())))SetFocus(p.window);
    }
    void promptUnlocked(bool unlocked){
        if(unlocked==promptUnlocked_)return;
        promptUnlocked_=unlocked;
        ShowWindow(shortcut_[Prompt],unlocked?SW_SHOWNA:SW_HIDE);
        layout();
    }
    void interactiveResize(bool active){
        resizing_=active;
        if(!active&&root_&&crt_)lr_ui::redraw(root_);
    }
    void layout(){
        if(!start_||IsIconic(root_))return;
        auto r=area();
        constexpr int order[]={0,9,3,2,1,12,17,18,13,14,10,11,5,15,4,16,6,19,20,8,7};
        static_assert(std::size(order)==DesktopIconCount);
        const int total=DesktopIconCount-(promptUnlocked_?0:1);
        const int width=std::max(1,int(r.right)-12),height=std::max(1,int(r.bottom)-10);
        const int maxColumns=std::max(1,width/88);
        const int rows=std::max({1,height/80,(total+maxColumns-1)/maxColumns});
        const int columns=(total+rows-1)/rows;
        const int cellWidth=std::min(119,width/columns),cellHeight=std::min(80,height/rows);
        int n=0;
        for(int i:order){
            if(i==Prompt&&!promptUnlocked_)continue;
            MoveWindow(shortcut_[i],6+(n/rows)*cellWidth,5+(n%rows)*cellHeight,
                std::max(1,cellWidth-4),std::max(1,cellHeight-2),TRUE);++n;
        }
        for(auto& p:panes_)if(visible(p.index))place(p);
        layoutBar();
    }
    void activateFrom(HWND h){
        for(auto& p:panes_)if(visible(p.index)&&(h==p.window||IsChild(p.window,h))){activate(p.index);return;}
    }
    bool contextMenu(HWND target, LPARAM position){
        POINT pt{GET_X_LPARAM(position), GET_Y_LPARAM(position)};
        if(position == -1){
            RECT box{}; GetWindowRect(target,&box);
            pt={box.left+8,box.top+8};
        }
        for(auto& pane:panes_){
            if(target!=pane.title && target!=task_[pane.index])continue;
            HMENU menu=CreatePopupMenu();
            if(!menu)return true;
            AppendMenuW(menu,MF_STRING|((pane.hidden||pane.maximized)?0:MF_GRAYED),SC_RESTORE,lang(L"还原",L"Restore"));
            AppendMenuW(menu,MF_STRING|(pane.hidden?MF_GRAYED:0),SC_MINIMIZE,lang(L"最小化",L"Minimize"));
            AppendMenuW(menu,MF_STRING|(pane.maximized&&!pane.hidden?MF_GRAYED:0),SC_MAXIMIZE,lang(L"最大化",L"Maximize"));
            AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
            AppendMenuW(menu,MF_STRING,SC_CLOSE,lang(L"关闭",L"Close"));
            UINT choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,root_,nullptr);
            DestroyMenu(menu);
            switch(choice){
            case SC_RESTORE: if(pane.hidden)show(pane.index);else maximize(pane);break;
            case SC_MINIMIZE: hide(pane.index,false);break;
            case SC_MAXIMIZE: show(pane.index);if(!pane.maximized)maximize(pane);break;
            case SC_CLOSE: hide(pane.index,true);break;
            }
            return true;
        }
        if(target!=root_)return false;
        HMENU menu=CreatePopupMenu();
        if(!menu)return true;
        AppendMenuW(menu,MF_STRING,ShowDesktop,lang(L"显示桌面",L"Show desktop"));
        AppendMenuW(menu,MF_STRING,OpenBase+3,names_[3].c_str());
        AppendMenuW(menu,MF_STRING,OpenBase+6,names_[6].c_str());
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(menu,MF_STRING|(crt_?MF_CHECKED:0),1591,lang(L"CRT 显示效果",L"CRT display effect"));
        UINT choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,root_,nullptr);
        DestroyMenu(menu);
        if(choice)SendMessageW(root_,WM_COMMAND,choice,0);
        return true;
    }
    bool command(int id){
        if(id==1591){
            bool enabled=!crt_;
            if(!WritePrivateProfileStringW(L"Win98",L"CRTDisplay",enabled?L"1":L"0",settingsFile_.c_str()))
                throw std::runtime_error("Cannot save CRT display setting / 无法保存 CRT 显示设置");
            crt_=enabled;
            if(!enabled)display_.clear();
            lr_ui::redraw(root_);return true;
        }
        if(id==Start){menu();return true;}
        if(id==ShowDesktop){
            for(int i=0;i<Count;++i)if(visible(i))hide(i,false);
            SetFocus(showDesk_);return true;
        }
        if(id>=ShortcutBase&&id<ShortcutBase+Count){
            const int pane=id-ShortcutBase;
            if(pane!=Prompt||promptUnlocked_)show(pane);
            return true;
        }
        if(id>=ActionBase&&id<ActionBase+int(actions_.size())){
            int command=actions_[id-ActionBase].command;
            SendMessageW(root_,WM_COMMAND,command,0);return true;
        }
        if(id>=TaskBase&&id<TaskBase+Count){
            int i=id-TaskBase;
            if(visible(i)&&active_==i)hide(i,false);else show(i);
            return true;
        }
        if(id>=1600&&id<1600+Count*2){
            int n=id-1600;hide(n%Count,n>=Count);return true;
        }
        return false;
    }
    bool measure(MEASUREITEMSTRUCT& entry)const{
        if(entry.CtlType!=ODT_MENU||entry.itemData==0)return false;
        const int n=int(entry.itemData);
        if(n!=20&&(n<1||n>Count))return false;
        entry.itemWidth=225;entry.itemHeight=30;return true;
    }
    bool draw(DRAWITEMSTRUCT& d){
        RECT r=d.rcItem;auto dc=d.hDC;
        if(d.CtlType==ODT_MENU&&d.itemData){
            const int i=int(d.itemData)-1;
            if(i!=19&&(i<0||i>=Count))return false;
            const bool selected=(d.itemState&ODS_SELECTED)!=0;
            lr_ui::fill(dc,r,selected?RGB(0,0,128):RGB(192,192,192));
            lr_ui::fill(dc,{r.left,r.top,r.left+8,r.bottom},RGB(49,73,126));
            pixelIcon(dc,i==19?1:i,r.left+15,r.top+7,1);
            r.left+=39;
            auto old=SelectObject(dc,font_);
            SetTextColor(dc,selected?RGB(255,255,255):RGB(20,20,20));SetBkMode(dc,TRANSPARENT);
            DrawTextW(dc,i==19?lang(L"退出 LiteReplay",L"Exit LiteReplay"):names_[i].c_str(),-1,&r,DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
            SelectObject(dc,old);return true;
        }
        const int id=int(d.CtlID);
        const bool focus=(d.itemState&ODS_FOCUS)!=0,down=(d.itemState&ODS_SELECTED)!=0;
        const bool action=id>=ActionBase&&id<ActionBase+int(actions_.size());
        if(action||(id>=ShortcutBase&&id<ShortcutBase+Count)){
            const int i=action?Count+id-ActionBase:id-ShortcutBase;
            POINT origin{};MapWindowPoints(d.hwndItem,root_,&origin,1);paintBackground(dc,origin.x,origin.y);
            int iconX=r.left+(r.right-r.left-32)/2;
            pixelIcon(dc,i,iconX,r.top+3,2);
            modulateChrome(dc,{iconX,r.top+3,iconX+32,r.top+35},d.hwndItem);
            RECT text{r.left+2,r.top+38,r.right-2,r.bottom-2};
            int saved=SaveDC(dc);
            SelectObject(dc,font_);
            SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));
            const UINT format=DT_CENTER|DT_NOPREFIX|
                (text.bottom-text.top>=32?DT_WORDBREAK:DT_SINGLELINE|DT_END_ELLIPSIS);
            RECT measured=text;
            DrawTextW(dc,shortcutLabel(i),-1,&measured,format|DT_CALCRECT);
            text.bottom=std::min(text.bottom,measured.bottom);
            if(focus||down)lr_ui::fill(dc,text,RGB(0,0,128));
            DrawTextW(dc,shortcutLabel(i),-1,&text,format);
            if(focus)DrawFocusRect(dc,&text);
            RestoreDC(dc,saved);
            return true;
        }
        const bool task=id>=TaskBase&&id<TaskBase+Count;
        if(!task&&id!=ShowDesktop&&id!=Start&&id!=CaptureTray&&id!=OverlayTray)return false;
        const int index=task?id-TaskBase:0;
        const bool current=task&&active_==index;
        lr_ui::fill(dc,r,current?RGB(222,222,222):RGB(192,192,192));
        lr_ui::bevel(dc,r,current||down);
        modulateChrome(dc,r,d.hwndItem);
        if(id==CaptureTray||id==OverlayTray){
            const bool on=id==CaptureTray?recording_:overlayOn_;
            auto color=on?(id==CaptureTray?RGB(172,24,18):RGB(0,92,59)):RGB(88,88,88);
            InflateRect(&r,-3,-3);
            const wchar_t* label=id==CaptureTray?captureLabel():L"● HUD";
            if(id==CaptureTray&&r.right-r.left<90)
                label=recording_?lang(L"■ 停止",L"■ Stop"):lang(L"● 回放",L"● Replay");
            if(id==OverlayTray&&r.right-r.left<46)label=L"HUD";
            lr_ui::label(dc,d.hwndItem,r,color,label,DT_CENTER);
        }else if(id==ShowDesktop){
            if(r.right-r.left<56)pixelIcon(dc,0,r.left+(r.right-r.left-16)/2,r.top+5,1);
            else lr_ui::label(dc,d.hwndItem,r,RGB(15,15,15),lang(L"显示桌面",L"Desktop"),DT_CENTER);
            InflateRect(&r,-3,-3);
        }else if(task){
            const bool showName=(r.right-r.left)>=64;
            const int iconX=showName?r.left+5:r.left+(r.right-r.left-16)/2;
            pixelIcon(dc,index,iconX,r.top+(r.bottom-r.top-16)/2,1);
            if(showName){
                RECT title{r.left+24,r.top,r.right-4,r.bottom};
                lr_ui::label(dc,d.hwndItem,title,RGB(15,15,15),names_[index].c_str(),DT_LEFT|DT_NOPREFIX);
            }
            InflateRect(&r,-3,-3);
        }else{
            pixelIcon(dc,index,r.left+5,r.top+6,1);
            r.left+=24;r.right-=4;
            lr_ui::label(dc,d.hwndItem,r,RGB(15,15,15),lang(L"开始",L"Start"),DT_LEFT|DT_NOPREFIX);
        }
        if(focus&&!IsRectEmpty(&r))DrawFocusRect(dc,&r);
        return true;
    }
    void paint(HDC dc)const{
        auto r=area();
        paintBackground(dc);
        RECT bar{0,r.bottom,r.right,r.bottom+Bar};
        lr_ui::fill(dc,bar,RGB(192,192,192));lr_ui::bevel(dc,bar,false);
        auto sizes=barWidths(r.right);
        lr_ui::fill(dc,{6+sizes.start,r.bottom+6,7+sizes.start,r.bottom+31},RGB(110,110,110));
        RECT tray{r.right-sizes.hud-sizes.clock-11,r.bottom+4,r.right-4,r.bottom+33};
        lr_ui::bevel(dc,tray,true);
        modulateChrome(dc,bar,root_);
    }
    void directAction(const wchar_t* label,bool enabled){
        if(directLabel_==label&&directEnabled_==enabled)return;
        directLabel_=label;directEnabled_=enabled;
        auto item=shortcut_[12];SetWindowTextW(item,label);EnableWindow(item,enabled);
        InvalidateRect(item,nullptr,FALSE);
    }
    void indicators(bool capture,bool overlay){
        if(capture!=recording_){recording_=capture;SetWindowTextW(capture_,captureLabel());SetWindowTextW(shortcut_[19],shortcutLabel(19));InvalidateRect(capture_,nullptr,FALSE);}
        if(overlay!=overlayOn_){overlayOn_=overlay;SetWindowTextW(shortcut_[15],shortcutLabel(15));InvalidateRect(overlay_,nullptr,FALSE);}
    }
    void tick(){
        wchar_t time[32]{};
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT,TIME_NOSECONDS,nullptr,nullptr,time,32);
        SetWindowTextW(clock_,time);
    }
};
}
