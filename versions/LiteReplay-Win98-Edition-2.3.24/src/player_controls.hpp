// Part of the compact player. These preferences never change capture or export levels.
constexpr int PlayerVolume=2282,PlayerMute=2283,PlayerLevel=2284,
    PlayerLoop=2285,PlayerPin=2286,PlayerMotion=2287,PlayerKeys=2288,PlayerHeading=2289;
constexpr int PlayerBackFive=2290,PlayerForwardFive=2291;
constexpr int playerOptions[]={PlayerLoop,PlayerPin,PlayerMotion};
bool playerRepeat=false,playerPinned=false,playerMuted=false;
int playerVolume=100;

void savePlayerOption(const wchar_t* name,int value){
    if(!WritePrivateProfileStringW(L"PlayerLayout",name,std::to_wstring(value).c_str(),settings.c_str()))
        throw std::runtime_error("无法保存播放偏好 / Cannot save player preferences");
}

void readPlayerOptions(){
    const auto read=[](const wchar_t* name,int fallback){
        return int(GetPrivateProfileIntW(L"PlayerLayout",name,fallback,settings.c_str()));
    };
    playerVolume=std::clamp(read(L"Volume",100),0,100);
    playerMuted=read(L"Muted",0)!=0;
    playerRepeat=read(L"Repeat",0)!=0;
    playerMotion=read(L"Animate",1)!=0;
}

void refreshPreviewLevel(){
    const int level=playerMuted?0:playerVolume;
    compactPlayback.setPreviewVolume(level);
    stackTextAt(PlayerLevel,(std::to_wstring(level)+L"%").c_str());
    stackTextAt(PlayerMute,level?compactLabel(L"静音",L"Mute"):compactLabel(L"取消静音",L"Unmute"));
    InvalidateRect(stackItem(PlayerMute),nullptr,FALSE);
    InvalidateRect(stackItem(PlayerVolume),nullptr,FALSE);
}
void changePreviewLevel(int level,bool commit){
    playerVolume=std::clamp(level,0,100);
    const bool wasMuted=playerMuted;
    playerMuted=false;
    refreshPreviewLevel();
    if(wasMuted)savePlayerOption(L"Muted",0);
    if(commit)savePlayerOption(L"Volume",playerVolume);
}
void togglePreviewMute(){
    if(!playerVolume){
        SendMessageW(stackItem(PlayerVolume),TBM_SETPOS,TRUE,50);
        changePreviewLevel(50,true);
        return;
    }
    playerMuted=!playerMuted;
    refreshPreviewLevel();
    savePlayerOption(L"Muted",playerMuted);
}
bool optionEnabled(int id){
    return id==PlayerLoop?playerRepeat:id==PlayerPin?playerPinned:playerMotion;
}
void labelPlayerOptions(){
    stackTextAt(PlayerHeading,compactLabel(L"播放偏好",L"Playback preferences"));
    stackTextAt(PlayerKeys,compactLabel(L"J / L  前后 5 秒     K  播放     M  静音",L"J / L  ±5 s     K  Play     M  Mute"));
    stackTextAt(PlayerLoop,compactLabel(L"单片循环",L"Repeat video"));
    stackTextAt(PlayerPin,compactLabel(L"窗口置顶",L"Always on top"));
    stackTextAt(PlayerMotion,compactLabel(L"面板动画",L"Panel animations"));
    stackTextAt(PlayerVolume,compactLabel(L"主预览音量",L"Player volume"));
    refreshPreviewLevel();
}
void togglePlayerOption(int id){
    const bool on=!optionEnabled(id);
    if(id==PlayerPin){
        if(!SetWindowPos(compactWindow,on?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,
            SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE))throw std::runtime_error("无法切换置顶 / Cannot pin window");
        playerPinned=on;
    }else{
        savePlayerOption(id==PlayerLoop?L"Repeat":L"Animate",on);
        if(id==PlayerLoop)playerRepeat=on;
        else playerMotion=on;
    }
    InvalidateRect(stackItem(id),nullptr,FALSE);
    InvalidateRect(compactWindow,nullptr,FALSE);
}
void drawPlayerSwitch(const DRAWITEMSTRUCT& draw,bool hot){
    HDC dc=draw.hDC;const int saved=SaveDC(dc);
    RECT r=draw.rcItem;
    const bool on=optionEnabled(draw.CtlID);
    stackFill(dc,r,hot?RGB(39,56,70):RGB(23,33,44));
    stackFill(dc,{0,r.bottom-1,r.right,r.bottom},RGB(47,63,75));
    wchar_t label[96]{};GetWindowTextW(draw.hwndItem,label,96);
    SelectObject(dc,playerBody);SetTextColor(dc,hot?RGB(255,255,255):stackText);SetBkMode(dc,TRANSPARENT);
    RECT text{10,0,r.right-95,r.bottom};
    DrawTextW(dc,label,-1,&text,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
    const int y=r.bottom/2,x=r.right-46;
    RECT status{x-44,0,x-9,r.bottom};
    SetTextColor(dc,on?stackListText:RGB(154,177,192));
    DrawTextW(dc,on?compactLabel(L"开",L"On"):compactLabel(L"关",L"Off"),-1,&status,DT_SINGLELINE|DT_VCENTER|DT_RIGHT);
    chromeBevel(dc,{x,y-8,x+36,y+8},on?RGB(22,96,87):stackReadout,chromeEdge,stackTrim);
    const int k=x+(on?19:2);
    chromeBevel(dc,{k,y-6,k+15,y+6},on?stackListText:RGB(132,153,166),RGB(201,227,232),chromeEdge);
    for(int dx:{5,8})stackFill(dc,{k+dx,y-3,k+dx+1,y+3},on?RGB(39,130,114):RGB(65,84,97));
    if(draw.itemState&ODS_FOCUS){InflateRect(&r,-2,-2);DrawFocusRect(dc,&r);}
    RestoreDC(dc,saved);
}

void drawTransportIcon(HDC dc,int id,int x,int y,COLORREF ink){
    const int saved=SaveDC(dc);
    SelectObject(dc,GetStockObject(DC_PEN));SetDCPenColor(dc,ink);
    SelectObject(dc,GetStockObject(DC_BRUSH));SetDCBrushColor(dc,ink);
    if(id==PlayerMute){
        POINT speaker[]={{x-9,y-2},{x-6,y-2},{x-2,y-6},{x-2,y+6},{x-6,y+2},{x-9,y+2}};
        Polygon(dc,speaker,6);
        if(playerMuted||playerVolume==0){
            MoveToEx(dc,x+1,y-3,nullptr);LineTo(dc,x+8,y+4);
            MoveToEx(dc,x+1,y+3,nullptr);LineTo(dc,x+8,y-4);
        }else{
            Arc(dc,x-3,y-4,x+5,y+5,x+2,y+4,x+2,y-4);
            if(playerVolume>40)Arc(dc,x-6,y-7,x+9,y+8,x+4,y+7,x+4,y-7);
        }
    }else if(id==CompactStop)stackFill(dc,{x-4,y-4,x+5,y+5},ink);
    else if(id==CompactPlay&&compactPlayback.playing()){
        for(int i:{-4,1})stackFill(dc,{x+i,y-5,x+i+3,y+6},ink);
    }else{
        int d=id==CompactPrevious?-1:1;
        POINT triangle[]={{x-4*d,y-5},{x+4*d,y},{x-4*d,y+5}};
        Polygon(dc,triangle,3);
        if(id!=CompactPlay)stackFill(dc,{x+6*d-1,y-5,x+6*d+1,y+6},ink);
    }
    RestoreDC(dc,saved);
}

// Use the same endpoints to draw the fader and translate each click. The native
// channel rectangle on Windows already reserves some space for the thumb.
constexpr int volumeInset=7;
LRESULT CALLBACK previewVolumeProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    if(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK){
        SetFocus(h);SetCapture(h);
    }
    if(GetCapture()==h&&(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK||msg==WM_MOUSEMOVE||msg==WM_LBUTTONUP)){
        RECT bounds{};GetClientRect(h,&bounds);
        int span=std::max(1,int(bounds.right)-2*volumeInset);
        int value=std::clamp(MulDiv(GET_X_LPARAM(l)-volumeInset,100,span),0,100);
        if(SendMessageW(h,TBM_GETPOS,0,0)!=value){
            SendMessageW(h,TBM_SETPOS,TRUE,value);
            notifyAbsoluteTrackbar(h,TB_THUMBTRACK);
        }
        if(msg==WM_LBUTTONUP)ReleaseCapture();
        return 0;
    }
    if(msg==WM_CAPTURECHANGED){notifyAbsoluteTrackbar(h,TB_ENDTRACK);return 0;}
    if(msg==WM_MOUSEWHEEL){
        int value=int(SendMessageW(h,TBM_GETPOS,0,0))+GET_WHEEL_DELTA_WPARAM(w)*5/WHEEL_DELTA;
        SendMessageW(h,TBM_SETPOS,TRUE,std::clamp(value,0,100));
        notifyAbsoluteTrackbar(h,TB_ENDTRACK);return 0;
    }
    return DefSubclassProc(h,msg,w,l);
}

void drawPreviewVolume(const NMCUSTOMDRAW& draw,RECT r){
    HDC dc=draw.hdc;
    const int y=r.bottom/2,center=volumeInset+MulDiv(playerVolume,r.right-2*volumeInset,100);
    stackFill(dc,r,stackFace);
    chromeBevel(dc,{6,y-5,r.right-6,y+5},stackReadout,chromeEdge,stackTrim);
    for(int x=8;x<r.right-9;x+=4){
        bool filled=x<center&&!playerMuted;
        stackFill(dc,{x,y-3,x+3,y+3},filled?RGB(49,158,143):RGB(40,57,69));
        stackFill(dc,{x,y-3,x+3,y},filled?stackListText:RGB(56,75,89));
    }
    chromeBevel(dc,{center-5,y-8,center+6,y+9},RGB(132,159,177),chromeEdge,chromeEdge);
    chromeBevel(dc,{center-4,y-7,center+5,y+8},RGB(187,209,220),RGB(238,247,252),RGB(87,113,127));
    stackFill(dc,{center-3,y+1,center+4,y+7},RGB(154,176,190));
    for(int dx:{-2,1})stackFill(dc,{center+dx,y-4,center+dx+1,y+5},RGB(48,73,88));
    if(GetFocus()==draw.hdr.hwndFrom)DrawFocusRect(dc,&r);
}