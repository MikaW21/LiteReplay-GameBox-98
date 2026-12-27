constexpr UINT_PTR replaySkinId=0x2310;
HWND replayDetailRail{};
constexpr int ReplayBrowseFolder=2241,ReplayVideoEstimate=2242;
HWND replayDetailBrowse{},replayDetailEstimate{};
std::vector<std::pair<HWND,RECT>> replayDetailPlacements;
int replayDetailMax=0,replayDetailExtent=0,replayRailGrab=-1;

// The rate covers encoded video only. Audio, keyframes and muxing can change actual sizes.
double replayVideoRatio=0;
void refreshReplayEstimate(){
    if(!replayDetailsActive||!replayDetailEstimate)return;
    BOOL valid=FALSE;
    const UINT seconds=GetDlgItemInt(compactWindow,StackDuration,&valid,FALSE);
    const auto read=[](int id,int low,int high){
        try{return number(id,low,high);}catch(const std::exception&){return 0;}
    };
    const int rate=read(Bitrate,2,100),limit=read(Memory,128,4096);
    std::wstring line;
    replayVideoRatio=0;
    if(!valid||seconds<30||seconds>600)line=compactLabel(L"时长范围  30–600 秒",L"Duration range  30–600 seconds");
    else if(!rate)line=compactLabel(L"码率范围  2–100 Mbps",L"Bitrate range  2–100 Mbps");
    else if(!limit)line=compactLabel(L"缓存范围  128–4096 MiB",L"Buffer range  128–4096 MiB");
    else{
        const double size=seconds*double(rate)*1000000/(8*1024*1024);
        replayVideoRatio=size/limit;
        line=std::to_wstring(seconds)+compactLabel(L" 秒视频约 ",L" s video ~ ")+
            std::to_wstring(int(std::ceil(size)))+L" / "+std::to_wstring(limit)+L" MiB";
        if(replayVideoRatio>1)line+=compactLabel(L"   超出上限",L"   Over limit");
    }
    SetWindowTextW(replayDetailEstimate,line.c_str());
    InvalidateRect(replayDetailEstimate,nullptr,FALSE);
}

LRESULT CALLBACK replayInfoProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR section){
    if(msg==WM_ERASEBKGND)return TRUE;
    if(msg!=WM_PAINT&&msg!=WM_PRINTCLIENT)return DefSubclassProc(h,msg,w,l);
    PAINTSTRUCT ps{};
    HDC dc=msg==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
    int saved=SaveDC(dc);
    RECT r{};GetClientRect(h,&r);chromeFill(dc,r,stackFace);
    wchar_t label[128]{};GetWindowTextW(h,label,int(std::size(label)));
    SetBkMode(dc,TRANSPARENT);
    if(section){
        RECT badge{0,3,24,r.bottom-3};
        chromeBevel(dc,badge,RGB(25,71,73),stackTrim,chromeEdge);
        SelectObject(dc,compactDigital);SetTextColor(dc,stackListText);
        wchar_t index[]={L'0',wchar_t(L'0'+section),0};
        DrawTextW(dc,index,-1,&badge,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
        r.left=32;
        SelectObject(dc,playerHeading);SetTextColor(dc,stackText);
        SIZE size{};GetTextExtentPoint32W(dc,label,int(wcslen(label)),&size);
        int y=r.bottom/2;
        if(size.cx+42<r.right)chromeFill(dc,{size.cx+42,y,r.right,y+1},stackTrim);
    }else{
        const bool warning=replayVideoRatio<=0||replayVideoRatio>1;
        COLORREF tint=warning?stackAccent:stackListText;
        SelectObject(dc,playerBody);SetTextColor(dc,tint);
        int y=r.bottom-5;
        chromeFill(dc,{0,y,r.right,y+3},stackReadout);
        if(replayVideoRatio>0)chromeFill(dc,{0,y,std::max(1,int(std::min(1.,replayVideoRatio)*r.right)),y+3},tint);
        r.bottom-=6;
    }
    DrawTextW(dc,label,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
    RestoreDC(dc,saved);
    if(msg==WM_PAINT)EndPaint(h,&ps);
    return 0;
}

void browseReplayFolder(){
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    auto fail=[](){
        MessageBoxW(compactWindow,compactLabel(L"无法选择文件夹，可直接输入保存路径。",L"Could not select a folder. Enter the path manually."),
            L"LiteReplay",MB_OK|MB_ICONWARNING);
    };
    DWORD options{};
    if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)))||
       FAILED(dialog->GetOptions(&options))||
       FAILED(dialog->SetOptions(options|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_NOCHANGEDIR)))return fail();
    dialog->SetTitle(compactLabel(L"选择回放保存目录",L"Choose replay folder"));
    Microsoft::WRL::ComPtr<IShellItem> folder;
    if(SUCCEEDED(SHCreateItemFromParsingName(text(Folder).c_str(),nullptr,IID_PPV_ARGS(&folder))))dialog->SetFolder(folder.Get());
    const auto hr=dialog->Show(compactWindow);
    if(hr==HRESULT_FROM_WIN32(ERROR_CANCELLED))return;
    Microsoft::WRL::ComPtr<IShellItem> selected;
    PWSTR path=nullptr;
    if(FAILED(hr)||FAILED(dialog->GetResult(&selected))||
       FAILED(selected->GetDisplayName(SIGDN_FILESYSPATH,&path)))return fail();
    SetWindowTextW(controls.at(Folder),path);CoTaskMemFree(path);
    SetFocus(controls.at(Folder));SendMessageW(controls.at(Folder),EM_SETSEL,-1,0);
}

void themeReplayPopup(HWND combo,bool dark){
    using SetTheme=HRESULT (WINAPI*)(HWND,LPCWSTR,LPCWSTR);
    const auto set=reinterpret_cast<SetTheme>(GetProcAddress(GetModuleHandleW(L"uxtheme.dll"),"SetWindowTheme"));
    COMBOBOXINFO info{sizeof(info)};
    if(set&&GetComboBoxInfo(combo,&info)&&info.hwndList)
        set(info.hwndList,dark?L"DarkMode_Explorer":nullptr,nullptr);
}

void scrollReplayDetails(int position){
    scrollPos[1]=std::clamp(position,0,replayDetailMax);
    for(const auto& [h,r]:replayDetailPlacements)
        MoveWindow(h,r.left,r.top-scrollPos[1],r.right-r.left,r.bottom-r.top,TRUE);
    if(replayDetailRail)InvalidateRect(replayDetailRail,nullptr,FALSE);
}

LRESULT CALLBACK replayDetailFocusProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    const auto result=DefSubclassProc(h,msg,w,l);
    if(!replayDetailsActive)return result;
    if(h==stackItem(StackDuration)){
        switch(msg){
        case WM_CHAR:case WM_SETTEXT:case WM_PASTE:case WM_CUT:case WM_CLEAR:case WM_UNDO:case WM_KEYUP:
            refreshReplayEstimate();break;
        }
    }else if(msg==WM_SETFOCUS){
        RECT bounds{};GetWindowRect(h,&bounds);
        MapWindowPoints(nullptr,pages[1],reinterpret_cast<POINT*>(&bounds),2);
        // Use the closed height of combos, never the full height of their popup lists.
        if(bounds.top<0)scrollReplayDetails(scrollPos[1]+bounds.top-24);
        else if(bounds.bottom>replayDetailExtent)scrollReplayDetails(scrollPos[1]+bounds.bottom-replayDetailExtent+5);
    }
    return result;
}

RECT replayRailThumb(HWND h){
    RECT r{};GetClientRect(h,&r);
    const int height=std::max(1,int(r.bottom)-4);
    const int content=std::max(1,replayDetailExtent+replayDetailMax);
    const int size=std::min(height,std::max(22,height*replayDetailExtent/content));
    const int position=replayDetailMax?(height-size)*scrollPos[1]/replayDetailMax:0;
    return {2,2+position,r.right-2,2+position+size};
}

LRESULT CALLBACK replayRailProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    switch(msg){
    case WM_PAINT:case WM_PRINTCLIENT:{
        PAINTSTRUCT ps{};
        HDC dc=msg==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
        RECT r{};GetClientRect(h,&r);
        chromeBevel(dc,r,stackReadout,chromeEdge,stackTrim);
        auto thumb=replayRailThumb(h);
        chromeBevel(dc,thumb,RGB(52,79,93),stackTrim,chromeEdge);
        const int middle=(thumb.top+thumb.bottom)/2;
        chromeFill(dc,{thumb.left+2,middle,thumb.right-2,middle+1},stackAccent);
        if(GetFocus()==h)DrawFocusRect(dc,&thumb);
        if(msg==WM_PAINT)EndPaint(h,&ps);
        return 0;}
    case WM_LBUTTONDOWN:{
        SetFocus(h);
        const auto thumb=replayRailThumb(h);
        const int y=GET_Y_LPARAM(l);
        if(y>=thumb.top&&y<thumb.bottom){replayRailGrab=y-thumb.top;SetCapture(h);}
        else scrollReplayDetails(scrollPos[1]+(y<thumb.top?-1:1)*replayDetailExtent);
        return 0;}
    case WM_MOUSEMOVE:
        if(replayRailGrab>=0&&GetCapture()==h){
            RECT r{};GetClientRect(h,&r);const auto thumb=replayRailThumb(h);
            const int travel=std::max(1,int(r.bottom)-4-int(thumb.bottom-thumb.top));
            scrollReplayDetails((GET_Y_LPARAM(l)-replayRailGrab-2)*replayDetailMax/travel);
            return 0;
        }
        break;
    case WM_LBUTTONUP:case WM_CANCELMODE:
        if(GetCapture()==h)ReleaseCapture();
        replayRailGrab=-1;return 0;
    case WM_CAPTURECHANGED:replayRailGrab=-1;return 0;
    case WM_GETDLGCODE:return DLGC_WANTARROWS|DLGC_WANTCHARS;
    case WM_KEYDOWN:
        switch(w){
        case VK_UP:scrollReplayDetails(scrollPos[1]-30);return 0;
        case VK_DOWN:scrollReplayDetails(scrollPos[1]+30);return 0;
        case VK_PRIOR:scrollReplayDetails(scrollPos[1]-replayDetailExtent);return 0;
        case VK_NEXT:scrollReplayDetails(scrollPos[1]+replayDetailExtent);return 0;
        case VK_HOME:scrollReplayDetails(0);return 0;
        case VK_END:scrollReplayDetails(replayDetailMax);return 0;
        }
        break;
    case WM_SETFOCUS:case WM_KILLFOCUS:InvalidateRect(h,nullptr,FALSE);break;
    }
    return DefSubclassProc(h,msg,w,l);
}

std::optional<LRESULT> replayDetailMessage(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_COMMAND){
        if(LOWORD(w)==ReplayBrowseFolder&&HIWORD(w)==BN_CLICKED){browseReplayFolder();return 0;}
        if(HIWORD(w)==EN_CHANGE&&(LOWORD(w)==Bitrate||LOWORD(w)==Memory))refreshReplayEstimate();
    }
    if(msg==WM_ERASEBKGND){
        RECT r{};GetClientRect(h,&r);
        chromeFill(reinterpret_cast<HDC>(w),r,stackFace);return 1;
    }
    if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX){
        const auto dc=reinterpret_cast<HDC>(w);
        const bool field=msg!=WM_CTLCOLORSTATIC;
        const auto color=field?stackReadout:stackFace;
        SetBkColor(dc,color);
        const bool heading=std::find(replayDetailHeadings.begin(),replayDetailHeadings.end(),reinterpret_cast<HWND>(l))!=replayDetailHeadings.end();
        SetTextColor(dc,heading?stackListText:stackText);SetDCBrushColor(dc,color);
        return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
    }
    if(msg==WM_MOUSEWHEEL){
        scrollReplayDetails(scrollPos[1]-GET_WHEEL_DELTA_WPARAM(w)*60/WHEEL_DELTA);return 0;
    }
    if(msg==WM_VSCROLL){
        int next=scrollPos[1];
        switch(LOWORD(w)){
        case SB_LINEUP:next-=30;break;
        case SB_LINEDOWN:next+=30;break;
        case SB_PAGEUP:next-=replayDetailExtent;break;
        case SB_PAGEDOWN:next+=replayDetailExtent;break;
        case SB_TOP:next=0;break;
        case SB_BOTTOM:next=replayDetailMax;break;
        }
        scrollReplayDetails(next);return 0;
    }
    return {};
}

enum class ReplaySkin : DWORD_PTR { Combo,Button,Check,Hotkey };

std::wstring replaySkinText(HWND h,ReplaySkin type){
    if(type==ReplaySkin::Combo){
        const auto n=SendMessageW(h,CB_GETCURSEL,0,0);
        if(n==CB_ERR)return {};
        const auto size=SendMessageW(h,CB_GETLBTEXTLEN,n,0);
        if(size==CB_ERR)return {};
        std::wstring result(size_t(size)+1,L'\0');
        SendMessageW(h,CB_GETLBTEXT,n,reinterpret_cast<LPARAM>(result.data()));
        result.resize(size_t(size));return result;
    }
    if(type==ReplaySkin::Hotkey){
        const WORD key=WORD(SendMessageW(h,HKM_GETHOTKEY,0,0));
        std::wstring text;
        if(HIBYTE(key)&HOTKEYF_CONTROL)text+=L"Ctrl + ";
        if(HIBYTE(key)&HOTKEYF_SHIFT)text+=L"Shift + ";
        if(HIBYTE(key)&HOTKEYF_ALT)text+=L"Alt + ";
        const UINT scan=MapVirtualKeyW(LOBYTE(key),MAPVK_VK_TO_VSC);
        wchar_t name[64]{};
        if(scan) GetKeyNameTextW(LONG((scan<<16)|((HIBYTE(key)&HOTKEYF_EXT)?0x01000000u:0)),name,int(std::size(name)));
        return text+name;
    }
    const int size=GetWindowTextLengthW(h);
    std::wstring result(size_t(size)+1,L'\0');
    GetWindowTextW(h,result.data(),size+1);result.resize(size_t(size));return result;
}

LRESULT CALLBACK replaySkinProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
    const auto type=ReplaySkin(data);
    if(msg==WM_PAINT||msg==WM_PRINTCLIENT){
        PAINTSTRUCT ps{};
        const HDC dc=msg==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
        RECT area{};GetClientRect(h,&area);
        const bool button=type==ReplaySkin::Button,check=type==ReplaySkin::Check;
        const bool pressed=button&&(SendMessageW(h,BM_GETSTATE,0,0)&BST_PUSHED);
        if(check)chromeFill(dc,area,stackFace);
        else chromeBevel(dc,area,button?RGB(47,65,80):stackReadout,
            button&&!pressed?stackTrim:chromeEdge,button&&!pressed?chromeEdge:stackTrim);
        RECT text=area;InflateRect(&text,-6,0);
        if(type==ReplaySkin::Combo){
            text.right-=18;
            RECT arrow{area.right-20,area.top+1,area.right-1,area.bottom-1};
            chromeBevel(dc,arrow,RGB(50,70,85),stackTrim,chromeEdge);
            const int x=area.right-11,y=(area.top+area.bottom)/2;
            for(int i=0;i<4;++i)chromeFill(dc,{x-4+i,y-1+i,x+5-i,y+i},stackAccent);
        }else if(check){
            const int middle=(area.top+area.bottom)/2;
            const RECT box{2,middle-7,16,middle+7};
            chromeBevel(dc,box,stackReadout,chromeEdge,stackTrim);
            if(SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED)
                chromeFill(dc,{5,middle-4,13,middle+4},stackAccent);
            text.left+=14;
        }
        const auto caption=replaySkinText(h,type);
        const auto old=SelectObject(dc,playerBody);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,IsWindowEnabled(h)?stackText:RGB(154,152,180));
        DrawTextW(dc,caption.c_str(),-1,&text,DT_NOPREFIX|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|(button?DT_CENTER:DT_LEFT));
        if(GetFocus()==h){InflateRect(&area,-2,-2);DrawFocusRect(dc,&area);}
        SelectObject(dc,old);
        if(msg==WM_PAINT)EndPaint(h,&ps);
        return 0;
    }
    if(msg==WM_CTLCOLORLISTBOX)return *replayDetailMessage(h,msg,w,l);
    const auto result=DefSubclassProc(h,msg,w,l);
    switch(msg){
    case WM_ENABLE:case WM_SETTEXT:case WM_SETFOCUS:case WM_KILLFOCUS:case WM_KEYDOWN:
    case WM_KEYUP:case WM_LBUTTONUP:case WM_LBUTTONDOWN:case BM_SETCHECK:
    case CB_SETCURSEL:case CB_SHOWDROPDOWN:case HKM_SETHOTKEY:
        InvalidateRect(h,nullptr,FALSE);break;
    }
    return result;
}
