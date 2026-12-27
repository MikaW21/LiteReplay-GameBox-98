constexpr int chromeHeight=35,chromeGrip=5,chromeButtonWidth=28;
constexpr int chromeMinimize=2200,chromeMaximize=2201,chromeClose=2202;
constexpr COLORREF chromeEdge=RGB(9,15,22),chromeHighlight=RGB(87,107,123),
    chromeText=RGB(231,231,245),chromeMetal=RGB(238,177,88);

void chromeFill(HDC dc,const RECT& rect,COLORREF color){
    SetDCBrushColor(dc,color);
    FillRect(dc,&rect,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void chromeBevel(HDC dc,RECT rect,COLORREF face,COLORREF light,COLORREF shadow){
    chromeFill(dc,rect,face);
    chromeFill(dc,{rect.left,rect.top,rect.right,rect.top+1},light);
    chromeFill(dc,{rect.left,rect.top+1,rect.left+1,rect.bottom-1},light);
    chromeFill(dc,{rect.left,rect.bottom-1,rect.right,rect.bottom},shadow);
    chromeFill(dc,{rect.right-1,rect.top+1,rect.right,rect.bottom-1},shadow);
}

void chromeLayout(HWND h){
    RECT area{};GetClientRect(h,&area);
    int right=area.right-9;
    HWND next=GetDlgItem(h,chromeClose);
    for(int id:{chromeClose,chromeMaximize,chromeMinimize}){
        HWND button=GetDlgItem(h,id);
        if(!button)continue;
        right-=chromeButtonWidth;
        MoveWindow(button,right,8,chromeButtonWidth,20,TRUE);
        InvalidateRect(button,nullptr,FALSE);
        right-=4;
    }
    if(next){
        RECT title{0,0,area.right,chromeHeight};
        InvalidateRect(h,&title,FALSE);
        if(HWND maximize=GetDlgItem(h,chromeMaximize)){
            const wchar_t* name=IsZoomed(h)?compactLabel(L"还原",L"Restore"):compactLabel(L"最大化",L"Maximize");
            SetWindowTextW(maximize,name);
        }
    }
}

LRESULT CALLBACK chromeButtonProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    if(msg==WM_SETCURSOR&&GetDlgCtrlID(h)==CompactBrowse){SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;}
    if(msg==WM_MOUSEMOVE){
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,h,0};
        TrackMouseEvent(&track);
        InvalidateRect(h,nullptr,FALSE);
    }else if(msg==WM_MOUSELEAVE)InvalidateRect(h,nullptr,FALSE);
    return DefSubclassProc(h,msg,w,l);
}

void makeChrome(HWND window){
    const auto style=GetWindowLongPtrW(window,GWL_STYLE);
    const auto add=[&](int id,const wchar_t* text){
        HWND button=simple(window,L"BUTTON",text,id,0,0,1,1,BS_OWNERDRAW|WS_TABSTOP);
        SetWindowSubclass(button,chromeButtonProc,1,0);
    };
    if(style&WS_MINIMIZEBOX)add(chromeMinimize,compactLabel(L"最小化",L"Minimize"));
    if(style&WS_MAXIMIZEBOX)add(chromeMaximize,compactLabel(L"最大化",L"Maximize"));
    add(chromeClose,compactLabel(L"关闭",L"Close"));
    chromeLayout(window);
}

// Brass inlay with a dark rebate and two bevelled end caps. It stays inside
// the draggable caption, clear of the resize grip and window controls.
void drawCaptionInlay(HDC dc,int left,int right,bool active){
    if(right-left<28)return;
    chromeFill(dc,{left,14,right,21},chromeEdge);
    chromeFill(dc,{left+1,13,right-1,14},chromeEdge);
    chromeFill(dc,{left+1,21,right-1,22},chromeHighlight);
    chromeFill(dc,{left+2,15,right-2,16},active?RGB(255,231,165):RGB(180,165,133));
    chromeFill(dc,{left+2,16,right-2,18},active?chromeMetal:RGB(148,124,89));
    chromeFill(dc,{left+2,18,right-2,19},active?RGB(144,92,42):RGB(90,77,60));
    for(int x:{left+6,right-8}){
        chromeFill(dc,{x,15,x+1,19},chromeEdge);
        chromeFill(dc,{x+1,15,x+2,18},active?RGB(255,224,144):RGB(196,168,124));
    }
}

void chromePaint(HWND window,HDC dc){
    RECT area{};GetClientRect(window,&area);
    const RECT caption{1,1,area.right-1,chromeHeight};
    const bool active=GetActiveWindow()==window;
    chromeBevel(dc,caption,active?RGB(37,53,66):RGB(28,40,51),chromeHighlight,chromeEdge);
    for(int y=2;y<chromeHeight-1;++y){
        int shade=(active?23:13)*(chromeHeight-y)/chromeHeight+(y%2)*2;
        chromeFill(dc,{2,y,area.right-2,y+1},RGB(22+shade,35+shade,47+shade));
    }
    chromeFill(dc,{0,0,area.right,1},chromeEdge);
    chromeFill(dc,{0,1,1,area.bottom},chromeEdge);
    chromeFill(dc,{area.right-1,1,area.right,area.bottom},chromeEdge);
    chromeFill(dc,{0,area.bottom-1,area.right,area.bottom},chromeEdge);
    chromeFill(dc,{2,2,area.right-2,3},active?RGB(79,98,111):RGB(57,76,91));
    chromeFill(dc,{2,chromeHeight-2,area.right-2,chromeHeight-1},RGB(13,21,29));
    if(retroIcon)DrawIconEx(dc,11,10,retroIcon,16,16,0,nullptr,DI_NORMAL);
    int reserved=15;
    for(int id:{chromeClose,chromeMaximize,chromeMinimize})if(GetDlgItem(window,id))reserved+=chromeButtonWidth+4;
    wchar_t title[128]{};GetWindowTextW(window,title,int(std::size(title)));
    RECT label{36,5,area.right-reserved,30};
    SaveDC(dc);
    SelectObject(dc,playerHeading);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,chromeText);
    SIZE extent{};GetTextExtentPoint32W(dc,title,int(wcslen(title)),&extent);
    // Give short titles equal inlays. Auxiliary windows with long titles use
    // the entire safe width so no text can collide with their system buttons.
    const int space=(label.right-label.left-extent.cx)/2-12;
    if(space>=28){
        drawCaptionInlay(dc,label.left,label.left+space,active);
        drawCaptionInlay(dc,label.right-space,label.right,active);
    }
    constexpr UINT flags=DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS;
    RECT shadow=label;OffsetRect(&shadow,0,1);
    SetTextColor(dc,chromeEdge);DrawTextW(dc,title,-1,&shadow,flags);
    SetTextColor(dc,active?RGB(244,248,252):RGB(192,207,217));
    DrawTextW(dc,title,-1,&label,flags);
    RestoreDC(dc,-1);
}

bool chromeDrawButton(const DRAWITEMSTRUCT& draw){
    if(draw.CtlType!=ODT_BUTTON||draw.CtlID<chromeMinimize||draw.CtlID>chromeClose)return false;
    const bool close=draw.CtlID==chromeClose;
    const bool pressed=(draw.itemState&ODS_SELECTED)!=0;
    POINT cursor{};GetCursorPos(&cursor);
    RECT screen{};GetWindowRect(draw.hwndItem,&screen);
    const bool hot=PtInRect(&screen,cursor);
    auto dc=draw.hDC;
    const auto face=close?(pressed?RGB(94,54,65):hot?RGB(143,77,88):RGB(101,56,69)):
        pressed?RGB(36,52,64):hot?RGB(71,95,113):RGB(48,66,81);
    RECT rect=draw.rcItem;chromeFill(dc,rect,chromeEdge);InflateRect(&rect,-1,-1);
    const auto rim=close?RGB(191,115,118):hot?RGB(158,210,219):RGB(131,157,176);
    chromeBevel(dc,rect,face,pressed?chromeEdge:rim,pressed?chromeHighlight:chromeEdge);
    if(!pressed){
        const auto gloss=RGB(GetRValue(face)+16,GetGValue(face)+17,GetBValue(face)+19);
        chromeFill(dc,{rect.left+1,rect.top+1,rect.right-1,rect.top+7},gloss);
        chromeFill(dc,{rect.left+1,rect.bottom-2,rect.right-1,rect.bottom-1},close?RGB(65,35,44):RGB(29,43,56));
    }
    const int x=(rect.left+rect.right)/2+(pressed?1:0);
    const int y=(rect.top+rect.bottom)/2+(pressed?1:0);
    if(draw.CtlID==chromeMinimize)chromeFill(dc,{x-4,y+2,x+5,y+4},chromeText);
    else if(draw.CtlID==chromeMaximize){
        SetDCBrushColor(dc,chromeText);
        const auto brush=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
        if(IsZoomed(GetParent(draw.hwndItem))){
            const RECT rear{x-2,y-5,x+6,y+2};FrameRect(dc,&rear,brush);
            const RECT front{x-5,y-2,x+3,y+5};chromeFill(dc,front,face);SetDCBrushColor(dc,chromeText);FrameRect(dc,&front,brush);
        }else{
            const RECT square{x-5,y-4,x+5,y+5};FrameRect(dc,&square,brush);
            chromeFill(dc,{x-4,y-3,x+4,y-2},chromeText);
        }
    }else{
        const auto old=SelectObject(dc,GetStockObject(DC_PEN));
        SetDCPenColor(dc,hot?RGB(255,244,229):RGB(253,214,211));
        for(int offset:{-1,0}){
            MoveToEx(dc,x-4+offset,y-4,nullptr);LineTo(dc,x+5+offset,y+5);
            MoveToEx(dc,x+4+offset,y-4,nullptr);LineTo(dc,x-5+offset,y+5);
        }
        SelectObject(dc,old);
    }
    if(draw.itemState&ODS_FOCUS){InflateRect(&rect,-2,-2);DrawFocusRect(dc,&rect);}
    return true;
}

std::optional<LRESULT> chromeMessage(HWND h,UINT msg,WPARAM w,LPARAM l){
    switch(msg){
    case WM_NCCALCSIZE:
        if(IsZoomed(h)){
            RECT* rect=w?&reinterpret_cast<NCCALCSIZE_PARAMS*>(l)->rgrc[0]:reinterpret_cast<RECT*>(l);
            MONITORINFO monitor{sizeof(monitor)};
            if(GetMonitorInfoW(MonitorFromRect(rect,MONITOR_DEFAULTTONEAREST),&monitor))*rect=monitor.rcWork;
        }
        return 0;
    case WM_NCHITTEST:{
        POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(h,&point);
        RECT area{};GetClientRect(h,&area);
        if(!IsZoomed(h)&&(GetWindowLongPtrW(h,GWL_STYLE)&WS_THICKFRAME)){
            const bool left=point.x<chromeGrip,right=point.x>=area.right-chromeGrip;
            if(point.y<chromeGrip)return left?HTTOPLEFT:right?HTTOPRIGHT:HTTOP;
            if(point.y>=area.bottom-chromeGrip)return left?HTBOTTOMLEFT:right?HTBOTTOMRIGHT:HTBOTTOM;
            if(left||right)return left?HTLEFT:HTRIGHT;
        }
        if(point.y<chromeHeight){
            if(HWND child=ChildWindowFromPointEx(h,point,CWP_SKIPINVISIBLE)){
                const int id=GetDlgCtrlID(child);
                if(id>=chromeMinimize&&id<=chromeClose)return HTCLIENT;
            }
            return HTCAPTION;
        }
        return HTCLIENT;}
    case WM_NCACTIVATE:{
        RECT area{};GetClientRect(h,&area);area.bottom=chromeHeight;InvalidateRect(h,&area,FALSE);return TRUE;}
    case WM_SETTEXT:{
        const LRESULT result=DefWindowProcW(h,msg,w,l);
        RECT area{};GetClientRect(h,&area);area.bottom=chromeHeight;InvalidateRect(h,&area,FALSE);return result;}
    case WM_COMMAND:
        if(HIWORD(w)==BN_CLICKED){
            const int id=LOWORD(w);
            if(l&&id>=chromeMinimize&&id<=chromeClose&&GetDlgItem(h,id)==reinterpret_cast<HWND>(l)){
                const UINT action=id==chromeClose?SC_CLOSE:id==chromeMinimize?SC_MINIMIZE:
                    IsZoomed(h)?SC_RESTORE:SC_MAXIMIZE;
                SendMessageW(h,WM_SYSCOMMAND,action,0);
                return 0;
            }
        }
        break;
    }
    return {};
}
