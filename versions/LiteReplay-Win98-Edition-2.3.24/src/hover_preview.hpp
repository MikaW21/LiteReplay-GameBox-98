#pragma once
#include "hover_reader.hpp"
#include "absolute_trackbar.hpp"

namespace lr::hover {
enum class View {Player,Clip,Timeline};
inline std::wstring stamp(LONGLONG time){
    const auto ms=time/10000;
    wchar_t text[40]{};
    swprintf_s(text,L"%02lld:%02lld:%02lld.%03lld",ms/3600000,ms/60000%60,ms/1000%60,ms%1000);
    return text;
}

class Preview {
    HWND popup{},bar{};
    Worker worker;
    Result shown;
    HFONT digits{},small{};
    std::wstring source;
    LONGLONG target=-1,display=0,requestedAt=0,requestedLabel=0,frameLabel=0;
    ULONGLONG entered=0,submitted=0,delivered=0;
    bool running=false;
    View view=View::Player;
    int x=0,clip=0;
    bool pending=false,changed=false,failed=false,english=false;
    static constexpr COLORREF amber=RGB(255,194,95),mint=RGB(103,235,204),edge=RGB(8,15,21);
    static constexpr int width=220;
    static void fill(HDC dc,RECT r,COLORREF color){
        SetDCBrushColor(dc,color);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    void paint(HDC dest){
        RECT r{};GetClientRect(popup,&r);
        int w=r.right,h=r.bottom,foot=h-30;
        HDC dc=CreateCompatibleDC(dest);
        HBITMAP bmp=CreateCompatibleBitmap(dest,w,h);
        if(!dc||!bmp){if(dc)DeleteDC(dc);if(bmp)DeleteObject(bmp);return;}
        auto old=SelectObject(dc,bmp);
        fill(dc,r,edge);fill(dc,{1,1,w-1,h-1},RGB(100,129,145));
        fill(dc,{2,2,w-2,h-2},RGB(27,42,54));
        fill(dc,{3,3,w-3,foot},RGB(5,11,17));
        SetBkMode(dc,TRANSPARENT);
        RECT frame{5,5,w-5,foot-2};
        if(shown.picture)shown.picture->draw(dc,frame);
        else{
            SetTextColor(dc,RGB(177,200,212));SelectObject(dc,small);
            const auto text=failed?(english?L"No frame":L"暂无画面"):(english?L"Loading…":L"读取中…");
            DrawTextW(dc,text,-1,&frame,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
        }
        // Thin registration marks and a brushed timecode strip echo the player's faceplate.
        const auto color=view==View::Timeline?mint:amber;
        for(int a:{4,w-14}){
            fill(dc,{a,4,a+10,6},color);fill(dc,{a,foot-4,a+10,foot-2},color);
            int b=a==4?a:a+8;
            fill(dc,{b,5,b+2,13},color);fill(dc,{b,foot-11,b+2,foot-3},color);
        }
        fill(dc,{4,foot,w-4,foot+1},RGB(77,100,115));
        fill(dc,{w-131,foot+4,w-5,h-5},RGB(8,17,24));
        RECT label{10,foot+1,w-132,h-2};
        SelectObject(dc,small);SetTextColor(dc,mint);
        auto title=view==View::Player?std::wstring(english?L"PREVIEW":L"视频预览"):
            std::wstring(view==View::Clip?(english?L"CLIP ":L"片段 "):(english?L"V1 / ":L"轨道 / "))+std::to_wstring(clip+1);
        DrawTextW(dc,title.c_str(),-1,&label,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        RECT clock{w-131,foot+2,w-5,h-3};
        SelectObject(dc,digits);SetTextColor(dc,amber);
        DrawTextW(dc,stamp(shown.picture?frameLabel:display).c_str(),-1,&clock,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
        BitBlt(dest,0,0,w,h,dc,0,0,SRCCOPY);
        SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
    }
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
        if(msg==WM_NCCREATE)SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto* p=reinterpret_cast<Preview*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(!p)return DefWindowProcW(h,msg,w,l);
        switch(msg){
        case WM_NCHITTEST:return HTTRANSPARENT;
        case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps{};BeginPaint(h,&ps);p->paint(ps.hdc);EndPaint(h,&ps);return 0;}
        case WM_PRINTCLIENT:p->paint(reinterpret_cast<HDC>(w));return 0;
        case WM_TIMER:p->tick();return 0;
        case WM_NCDESTROY:p->running=false;p->popup=nullptr;p->bar=nullptr;p->worker.cancel();break;
        }
        return DefWindowProcW(h,msg,w,l);
    }
    bool ensure(HWND root){
        if(popup&&GetWindow(popup,GW_OWNER)!=root)DestroyWindow(popup);
        if(popup)return true;
        WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);
        wc.lpszClassName=L"LiteReplayHoverFrame";
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
        if(!digits)digits=CreateFontW(-16,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Consolas");
        if(!small)small=CreateFontW(-13,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        popup=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TRANSPARENT,
            wc.lpszClassName,L"",WS_POPUP,0,0,width,154,root,nullptr,wc.hInstance,this);
        return popup!=nullptr;
    }
    void present(){
        RECT line{},root{};GetWindowRect(bar,&line);GetWindowRect(GetAncestor(bar,GA_ROOT),&root);
        MONITORINFO info{sizeof(info)};
        if(!GetMonitorInfoW(MonitorFromWindow(bar,MONITOR_DEFAULTTONEAREST),&info))return;
        const RECT work=info.rcWork;
        int h=shown.picture&&shown.picture->displayAspect()<1.?200:154;
        LONG minX=std::max(work.left,root.left+5),maxX=std::min(work.right,root.right-5)-width;
        int left=std::clamp<LONG>(line.left+x-width/2,minX,std::max(minX,maxX));
        int top=line.top-h-5;
        if(top<work.top)top=std::min<int>(line.bottom+6,work.bottom-h);
        SetWindowTextW(popup,stamp(shown.picture?frameLabel:display).c_str());
        SetWindowPos(popup,HWND_TOP,left,top,width,h,SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOOWNERZORDER);
        InvalidateRect(popup,nullptr,FALSE);
    }
    void tick(){
        if(!bar||!IsWindowVisible(bar)||!IsWindowEnabled(bar)||IsIconic(GetAncestor(bar,GA_ROOT))){
            hide();return;
        }
        const auto now=GetTickCount64();
        if(auto ready=worker.take()){
            pending=false;
            const bool matched=target==requestedAt||
                (ready->picture&&target>=ready->start&&target<ready->end);
            // During a fast sweep keep the timecode paired with the decoded frame.
            // A jump to a different part of the clip never displays the previous scene.
            if(matched||std::abs(target-requestedAt)<6000000){
                shown=std::move(*ready);delivered=now;
                failed=matched&&!shown.picture;
                frameLabel=matched?display:requestedLabel;
            }
            changed=!matched;
        }
        if(changed&&(!pending||now-submitted>180)){
            requestedAt=target;requestedLabel=display;
            try{worker.submit(source,target);pending=true;submitted=now;}
            catch(...){shown={};failed=true;pending=false;}
            changed=false;
        }
        if(shown.picture&&pending&&((now-delivered>180&&now-submitted>100)||std::abs(frameLabel-display)>6000000))
            shown={};
        if(now-entered>=65&&(shown.picture||failed||now-entered>=210))present();
        if(!pending&&!changed&&IsWindowVisible(popup)){KillTimer(popup,1);running=false;}
    }
public:
    void hide(HWND from=nullptr){
        if(!bar||(from&&from!=bar))return;
        HWND old=bar;bar=nullptr;
        running=false;worker.cancel();target=-1;pending=changed=failed=false;shown={};source.clear();
        if(popup){KillTimer(popup,1);ShowWindow(popup,SW_HIDE);}
        if(IsWindow(old))InvalidateRect(old,nullptr,FALSE);
    }
    int hoverX(HWND h)const{return h==bar?x:-1;}
    void show(HWND h,int px,const std::wstring& path,LONGLONG at,LONGLONG label,View kind,int index,bool en){
        if(path.empty()||at<0||!IsWindowVisible(h)||!IsWindowEnabled(h)){hide(h);return;}
        if(bar!=h){
            hide();if(!ensure(GetAncestor(h,GA_ROOT)))return;
            bar=h;entered=GetTickCount64();
            TRACKMOUSEEVENT leave{sizeof(leave),TME_LEAVE,h,0};TrackMouseEvent(&leave);
        }
        if(x==px&&source==path&&target==at&&display==label&&view==kind&&clip==index)return;
        if(path!=source||index!=clip||kind!=view){worker.cancel();pending=false;shown={};source=path;}
        x=px;target=at;display=label;clip=index;view=kind;english=en;
        changed=!shown.picture||at<shown.start||at>=shown.end;failed=false;
        if(!changed){
            if(pending){worker.cancel();pending=false;}
            frameLabel=display;
        }
        InvalidateRect(h,nullptr,FALSE);
        if(!running){
            if(!SetTimer(popup,1,16,nullptr)){hide();return;}
            running=true;tick();
        }
    }
    void shutdown(){
        hide();worker.stop();
        if(popup)DestroyWindow(popup);
        if(digits)DeleteObject(digits);
        if(small)DeleteObject(small);
        digits=small=nullptr;
    }
};
inline Preview preview;

inline bool dismissEvent(UINT msg){
    return msg==WM_MOUSELEAVE||msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK||
        msg==WM_RBUTTONDOWN||msg==WM_CAPTURECHANGED||msg==WM_NCDESTROY||
        msg==WM_WINDOWPOSCHANGED||msg==WM_SHOWWINDOW||msg==WM_ENABLE||msg==WM_CANCELMODE;
}
inline void drawCursor(HDC dc,HWND h,const RECT& rect){
    int px=preview.hoverX(h);
    if(px<0)return;
    auto old=SetDCBrushColor(dc,RGB(108,243,211));
    auto brush=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    RECT marker{px,2,px+1,rect.bottom-1};FillRect(dc,&marker,brush);
    for(int i=0;i<3;++i){
        RECT cap{px-3+i,i,px+4-i,i+1};FillRect(dc,&cap,brush);
    }
    SetDCBrushColor(dc,old);
}
}