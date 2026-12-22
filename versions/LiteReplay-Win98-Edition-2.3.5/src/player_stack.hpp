constexpr int StackEqFirst=2140,StackEqValue=2150,StackEqLabel=2160,StackEqPreset=2170,
    StackEqApply=2171,StackEqBypass=2172,StackEqDevice=2173,StackEqStatus=2174,
    StackDuration=2180,StackSize=2181,StackFps=2182,StackFormat=2183,StackCaptureApply=2184,
    StackDurationLabel=2185,StackSizeLabel=2186,StackFpsLabel=2187,StackFormatLabel=2188,
    StackCaptureState=2189;
constexpr COLORREF stackFace=RGB(38,38,57),stackTrim=RGB(111,109,145),stackText=RGB(231,230,244),
    stackAccent=RGB(236,190,112),stackListText=RGB(160,228,189),stackReadout=RGB(12,15,24),
    stackEqBay=RGB(30,30,48);
bool stackUpdating=false,stackSettingsDirty=false;
std::array<RECT,4> stackSections{};
std::array<RECT,3> stackEqGroups{};
std::array<int,10> stackGains{};
RECT stackEqGraph{},stackVideoBorder{};
double stackVideoAspect=16.0/9.0;

HWND stackItem(int id){return GetDlgItem(compactWindow,id);}
void stackTextAt(int id,const wchar_t* text){SetDlgItemTextW(compactWindow,id,text);}

void stackFill(HDC dc,const RECT& rect,COLORREF color){
    SetDCBrushColor(dc,color);
    FillRect(dc,&rect,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

#include "player_sidebar.hpp"

void stackPaintEqGraph(HDC dc){
    RECT graph=stackEqGraph;
    if(graph.right-graph.left<24)return;
    chromeBevel(dc,graph,stackReadout,chromeEdge,stackTrim);
    InflateRect(&graph,-5,-4);
    const int middle=(graph.top+graph.bottom)/2;
    stackFill(dc,{graph.left,middle,graph.right,middle+1},RGB(56,64,78));
    const int step=(graph.right-graph.left-1)/9;
    POINT values[10]{};
    for(int i=0;i<10;++i){
        const int x=graph.left+i*step;
        stackFill(dc,{x,graph.top,x+1,graph.bottom},RGB(42,49,66));
        values[i]={x,middle-stackGains[size_t(i)]*(middle-graph.top)/12};
    }
    const auto pen=SelectObject(dc,GetStockObject(DC_PEN));
    SetDCPenColor(dc,stackAccent);Polyline(dc,values,10);
    for(auto position:values)stackFill(dc,{position.x-1,position.y-1,position.x+2,position.y+2},stackAccent);
    SelectObject(dc,pen);
}

void stackPaint(HWND panel,HDC dc){
    RECT area{};GetClientRect(panel,&area);
    stackFill(dc,area,RGB(20,20,32));
    const wchar_t* captions[]={compactLabel(L"视频预览与播放",L"Video and playback"),
        compactLabel(L"十段耳机均衡器",L"10-band headphone EQ"),
        compactLabel(L"选择素材",L"Choose media"),compactLabel(L"即时回放设置",L"Instant replay settings")};
    SaveDC(dc);
    SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,stackText);
    for(size_t i=0;i<stackSections.size();++i){
        auto section=stackSections[i];
        chromeBevel(dc,section,stackFace,stackTrim,chromeEdge);
        InflateRect(&section,-1,-1);
        chromeBevel(dc,section,stackFace,RGB(57,56,83),RGB(22,22,38));
        RECT caption{section.left,section.top,section.right,section.top+24};
        chromeBevel(dc,caption,RGB(49,49,75),RGB(82,81,112),chromeEdge);
        RECT indicator{caption.left,caption.top,caption.left+3,caption.bottom};
        stackFill(dc,indicator,i==3?RGB(85,192,165):stackAccent);
        caption.left+=12;
        DrawTextW(dc,captions[i],-1,&caption,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
        SIZE extent{};GetTextExtentPoint32W(dc,captions[i],int(wcslen(captions[i])),&extent);
        const auto notch=caption.left+extent.cx+13;
        if(notch+12<caption.right){
            stackFill(dc,{notch,caption.top+11,caption.right-10,caption.top+12},RGB(25,25,42));
            stackFill(dc,{notch,caption.top+12,caption.right-10,caption.top+13},RGB(92,88,118));
        }
    }
    chromeBevel(dc,stackVideoBorder,stackReadout,chromeEdge,stackTrim);
    stackPaintEqGraph(dc);
    for(const auto& bay:stackEqGroups)chromeBevel(dc,bay,stackEqBay,chromeEdge,stackTrim);
    paintStackSidebar(dc);
    RestoreDC(dc,-1);
}

bool stackDrawButton(const DRAWITEMSTRUCT& draw){
    if(draw.CtlType!=ODT_BUTTON)return false;
    auto rect=draw.rcItem;
    const bool pushed=(draw.itemState&ODS_SELECTED)!=0;
    const bool disabled=(draw.itemState&ODS_DISABLED)!=0;
    const bool primary=draw.CtlID==CompactPlay||draw.CtlID==Save||
        (draw.CtlID==StackStats&&stackShowStats)||(draw.CtlID==StackHardware&&!stackShowStats);
    auto face=disabled?RGB(47,46,65):pushed?RGB(50,51,77):primary?RGB(104,77,48):RGB(72,73,104);
    stackFill(draw.hDC,rect,chromeEdge);
    InflateRect(&rect,-1,-1);
    chromeBevel(draw.hDC,rect,face,pushed?chromeEdge:primary?stackAccent:stackTrim,pushed?stackTrim:chromeEdge);
    const int split=(rect.top+rect.bottom)/2;
    const RECT shadow{rect.left+1,split,rect.right-1,rect.bottom-1};
    const COLORREF lower=RGB(GetRValue(face)*84/100,GetGValue(face)*84/100,GetBValue(face)*84/100);
    stackFill(draw.hDC,shadow,lower);
    wchar_t caption[100]{};GetWindowTextW(draw.hwndItem,caption,int(std::size(caption)));
    SaveDC(draw.hDC);
    SelectObject(draw.hDC,font);SetBkMode(draw.hDC,TRANSPARENT);
    SetTextColor(draw.hDC,disabled?RGB(144,154,164):stackText);
    RECT label=rect;InflateRect(&label,-4,0);
    if(pushed)OffsetRect(&label,1,1);
    DrawTextW(draw.hDC,caption,-1,&label,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    if(draw.itemState&ODS_FOCUS){InflateRect(&rect,-3,-3);DrawFocusRect(draw.hDC,&rect);}
    RestoreDC(draw.hDC,-1);
    return true;
}

bool stackDrawSelection(const DRAWITEMSTRUCT& draw){
    const bool list=draw.CtlType==ODT_LISTBOX&&draw.CtlID==CompactLoad;
    if(!list&&draw.CtlType!=ODT_COMBOBOX)return false;
    const bool selected=(draw.itemState&ODS_SELECTED)!=0;
    stackFill(draw.hDC,draw.rcItem,selected?RGB(62,61,92):stackReadout);
    if(draw.itemID==UINT(-1))return true;
    const auto length=SendMessageW(draw.hwndItem,list?LB_GETTEXTLEN:CB_GETLBTEXTLEN,draw.itemID,0);
    if(length<0)return true;
    std::wstring caption(size_t(length)+1,L'\0');
    SendMessageW(draw.hwndItem,list?LB_GETTEXT:CB_GETLBTEXT,draw.itemID,reinterpret_cast<LPARAM>(caption.data()));
    caption.resize(size_t(length));
    if(list)caption=std::to_wstring(draw.itemID+1)+L"   "+caption;
    SaveDC(draw.hDC);
    RECT label=draw.rcItem;label.left+=list?9:5;label.right-=5;
    SelectObject(draw.hDC,font);SetBkMode(draw.hDC,TRANSPARENT);
    SetTextColor(draw.hDC,draw.itemState&ODS_DISABLED?RGB(154,152,180):list?stackListText:stackText);
    DrawTextW(draw.hDC,caption.c_str(),-1,&label,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    if(selected&&list)stackFill(draw.hDC,{draw.rcItem.left,draw.rcItem.top,draw.rcItem.left+2,draw.rcItem.bottom},stackAccent);
    if(draw.itemState&ODS_FOCUS){auto focus=draw.rcItem;InflateRect(&focus,-1,-1);DrawFocusRect(draw.hDC,&focus);}
    RestoreDC(draw.hDC,-1);
    return true;
}

LRESULT stackDrawSlider(const NMCUSTOMDRAW& draw){
    if(draw.dwDrawStage!=CDDS_PREPAINT)return CDRF_DODEFAULT;
    RECT area{},thumb{};GetClientRect(draw.hdr.hwndFrom,&area);
    SendMessageW(draw.hdr.hwndFrom,TBM_GETTHUMBRECT,0,reinterpret_cast<LPARAM>(&thumb));
    stackFill(draw.hdc,area,draw.hdr.idFrom==CompactSeek?stackFace:stackEqBay);
    if(draw.hdr.idFrom==CompactSeek){
        const int middle=int(area.bottom)/2;
        const int thumbX=(thumb.left+thumb.right)/2;
        RECT groove{8,middle-2,area.right-8,middle+3};stackFill(draw.hdc,groove,RGB(13,18,28));
        if(IsWindowEnabled(draw.hdr.hwndFrom)){
            RECT played{groove.left,middle-1,std::max<LONG>(groove.left,thumbX),middle+2};
            stackFill(draw.hdc,played,stackAccent);
            RECT knob{thumbX-4,middle-5,thumbX+5,middle+6};stackFill(draw.hdc,knob,stackAccent);
        }
        if(GetFocus()==draw.hdr.hwndFrom)DrawFocusRect(draw.hdc,&area);
        return CDRF_SKIPDEFAULT;
    }
    const int x=(area.left+area.right)/2;
    RECT groove{x-3,8,x+4,area.bottom-8};stackFill(draw.hdc,groove,RGB(13,18,28));
    InflateRect(&groove,-2,0);stackFill(draw.hdc,groove,stackAccent);
    RECT zero{x-8,(area.top+area.bottom)/2,x+9,(area.top+area.bottom)/2+1};
    stackFill(draw.hdc,zero,stackTrim);
    const int y=(thumb.top+thumb.bottom)/2;
    RECT knob{x-11,y-5,x+12,y+6};stackFill(draw.hdc,knob,RGB(14,18,25));
    InflateRect(&knob,-1,-1);stackFill(draw.hdc,knob,RGB(170,187,201));
    RECT notch{x-4,y,x+5,y+1};stackFill(draw.hdc,notch,RGB(46,62,80));
    if(GetFocus()==draw.hdr.hwndFrom)DrawFocusRect(draw.hdc,&area);
    return CDRF_SKIPDEFAULT;
}

LRESULT CALLBACK stackVideoProc(HWND surface,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT){
        PAINTSTRUCT paint{};HDC dc=BeginPaint(surface,&paint);
        RECT area{};GetClientRect(surface,&area);
        stackFill(dc,area,RGB(6,9,14));
        compactPlayback.draw(dc,area);
        if(compactPath.empty()){
            SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(153,170,189));
            DrawTextW(dc,compactLabel(L"打开视频，或双击下方列表中的素材",L"Open a video or double-click an item below"),
                -1,&area,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
        }
        EndPaint(surface,&paint);return 0;
    }
    return DefSubclassProc(surface,msg,w,l);
}

void layoutStack(){
    if(!compactSurface)return;
    RECT area{};GetClientRect(compactWindow,&area);
    const int width=area.right;
    const int preview=std::max(chromeHeight+240,int(area.bottom)-422);
    stackSections={RECT{8,chromeHeight+6,width-8,preview},RECT{8,preview+5,width-8,preview+183},
        RECT{8,preview+188,width-8,preview+300},RECT{8,preview+305,width-8,preview+413}};
    const int left=19,right=width-19;
    auto place=[](HWND control,int x,int y,int w,int h){if(control)MoveWindow(control,x,y,w,h,TRUE);};
    auto item=[&](int id,int x,int y,int w,int h){place(stackItem(id),x,y,w,h);};
    const int videoTop=chromeHeight+35,videoHeight=preview-chromeHeight-118;
    const int available=right-left-13;
    const int videoWidth=std::clamp(int(videoHeight*std::clamp(stackVideoAspect,0.12,10.0)+0.5),85,available-236);
    stackVideoBorder={left-2,videoTop-2,left+videoWidth+2,videoTop+videoHeight+2};
    place(compactSurface,left,videoTop,videoWidth,videoHeight);
    const int sidebarLeft=left+videoWidth+13;
    stackSidebar={sidebarLeft-2,videoTop-2,right+2,videoTop+videoHeight+2};
    const int sidebarWidth=right-sidebarLeft;
    const int tabWidth=(sidebarWidth-17)/2;
    item(StackStats,sidebarLeft+6,videoTop+4,tabWidth,24);
    item(StackHardware,sidebarLeft+10+tabWidth,videoTop+4,tabWidth,24);
    stackStatsArea={sidebarLeft+6,videoTop+33,right-6,videoTop+videoHeight-5};
    item(StackHardwareText,stackStatsArea.left,stackStatsArea.top,stackStatsArea.right-stackStatsArea.left,
        stackStatsArea.bottom-stackStatsArea.top);
    const int strip=preview-78;
    place(compactTitle,left,strip,right-left-224,23);
    place(compactClock,right-216,strip,216,23);
    place(compactSeek,left-4,strip+25,right-left+8,18);
    const int playbackIds[]={CompactPrevious,CompactPlay,CompactStop,CompactNext,CompactPick,CompactPreview,CompactEdit,CompactTools};
    int x=left;
    for(size_t i=0;i<std::size(playbackIds);++i){
        const int next=left+(right-left)*int(i+1)/int(std::size(playbackIds));
        item(playbackIds[i],x,preview-31,next-x-4,25);x=next;
    }

    const int eqTop=stackSections[1].top;
    item(StackEqPreset,left,eqTop+29,122,112);
    item(StackEqApply,left+128,eqTop+28,77,24);
    item(StackEqBypass,left+209,eqTop+28,77,24);
    item(StackEqDevice,right-106,eqTop+28,106,24);
    stackEqGraph={left+294,eqTop+28,right-114,eqTop+52};
    item(StackEqStatus,left,eqTop+156,right-left,18);
    const int groupStarts[]={0,3,7,10};
    for(int i=0;i<3;++i)
        stackEqGroups[size_t(i)]={left+(right-left)*groupStarts[i]/10+1,eqTop+55,
            left+(right-left)*groupStarts[i+1]/10-1,eqTop+155};
    for(int i=0;i<10;++i){
        const int start=left+(right-left)*i/10;
        const int end=left+(right-left)*(i+1)/10;
        item(StackEqValue+i,start,eqTop+57,end-start,17);
        item(StackEqFirst+i,(start+end)/2-15,eqTop+75,30,61);
        item(StackEqLabel+i,start,eqTop+137,end-start,18);
    }

    const int queueTop=stackSections[2].top;
    place(compactList,left,queueTop+28,right-left-119,75);
    item(803,right-109,queueTop+31,109,26);
    item(CompactQueue,right-109,queueTop+67,109,25);

    const int captureTop=stackSections[3].top;
    const int span=(right-left)/4;
    const int labels[]={StackDurationLabel,StackSizeLabel,StackFpsLabel,StackFormatLabel};
    const int inputs[]={StackDuration,StackSize,StackFps,StackFormat};
    for(int i=0;i<4;++i){
        const int start=left+i*span;
        item(labels[i],start,captureTop+31,65,20);
        item(inputs[i],start+66,captureTop+28,span-72,i==0?24:160);
    }
    place(compactState,left,captureTop+69,std::max(70,right-left-413),25);
    item(Toggle,right-406,captureTop+65,104,29);
    item(Save,right-298,captureTop+65,94,29);
    item(StackCaptureApply,right-200,captureTop+65,95,29);
    item(801,right-101,captureTop+65,101,29);
    InvalidateRect(compactWindow,nullptr,TRUE);
}

void stackEqStatus(){
    const auto& gains=audioPanel->equalizerGains();
    const bool redrawGraph=stackGains!=gains;
    for(size_t i=0;i<gains.size();++i){
        if(stackGains[i]!=gains[i]){
            stackGains[i]=gains[i];
            SendMessageW(stackItem(StackEqFirst+int(i)),TBM_SETPOS,TRUE,12-gains[i]);
            stackTextAt(StackEqValue+int(i),(std::to_wstring(gains[i])+L" dB").c_str());
        }
    }
    if(redrawGraph)InvalidateRect(compactWindow,&stackEqGraph,FALSE);
    const auto& status=audioPanel->equalizerStatus();
    auto eqStatus=!audioPanel->equalizerConfigured()?compactLabel(L"APO 未接入",L"APO not configured"):
        status.empty()?compactLabel(L"前级 ",L"Preamp "):status.c_str();
    auto label=audioPanel->equalizerConfigured()&&status.empty()?
        std::wstring(eqStatus)+std::to_wstring(eqHeadroom(gains))+L" dB":std::wstring(eqStatus);
    stackTextAt(StackEqStatus,label.c_str());
}

void refreshStackSettings(bool busy){
    const int items[]={StackDuration,StackSize,StackFps,StackFormat,StackCaptureApply};
    for(int id:items)EnableWindow(stackItem(id),!busy);
    if(stackSettingsDirty)return;
    stackUpdating=true;
    wchar_t existing[12]{};GetDlgItemTextW(compactWindow,StackDuration,existing,12);
    const auto seconds=std::to_wstring(config.seconds);
    if(existing!=seconds)stackTextAt(StackDuration,seconds.c_str());
    SendMessageW(stackItem(StackSize),CB_SETCURSEL,resolutionIndex(config.width),0);
    SendMessageW(stackItem(StackFps),CB_SETCURSEL,fpsIndex(config.fps),0);
    SendMessageW(stackItem(StackFormat),CB_SETCURSEL,config.container=="mkv",0);
    stackUpdating=false;
}

void saveStackSettings(){
    if(engine->running()||directPending)return;
    BOOL valid=FALSE;
    const UINT duration=GetDlgItemInt(compactWindow,StackDuration,&valid,FALSE);
    if(!valid||duration<30||duration>600)
        throw std::runtime_error(utf8(compactLabel(L"回放时长需为 30 至 600 秒。",L"Replay length must be 30 to 600 seconds.")));
    const auto chosen=[](int id){return size_t(SendMessageW(stackItem(id),CB_GETCURSEL,0,0));};
    const auto& resolution=resolutions.at(chosen(StackSize));
    auto next=config;
    next.seconds=int(duration);next.width=resolution.width;next.height=resolution.height;
    next.fps=frameRates.at(chosen(StackFps));next.container=chosen(StackFormat)==1?"mkv":"mp4";
    persist(next);
    config=std::move(next);
    set(Seconds,std::to_wstring(config.seconds));
    SendMessageW(controls.at(Size),CB_SETCURSEL,resolutionIndex(config.width),0);
    SendMessageW(controls.at(Fps),CB_SETCURSEL,fpsIndex(config.fps),0);
    SendMessageW(controls.at(Container),CB_SETCURSEL,config.container=="mkv",0);
    stackSettingsDirty=false;
    refresh();
    notify(compactLabel(L"即时回放设置已保存",L"Replay settings saved"));
}

void localizeStack(){
    stackTextAt(CompactPick,compactLabel(L"打开",L"Open"));
    stackTextAt(CompactPreview,compactLabel(L"独立预览",L"Pop out"));
    stackTextAt(CompactEdit,compactLabel(L"剪辑",L"Edit"));
    stackTextAt(CompactQueue,compactLabel(L"播放所选",L"Play selection"));
    stackTextAt(StackStats,compactLabel(L"性能监视器",L"Performance"));
    stackTextAt(StackHardware,compactLabel(L"电脑配置",L"Computer specs"));
    if(!stackShowStats)showStackComputer();
    stackTextAt(StackEqApply,compactLabel(L"应用 EQ",L"Apply EQ"));
    stackTextAt(StackEqBypass,compactLabel(L"旁路",L"Bypass"));
    stackTextAt(StackEqDevice,compactLabel(L"设备与接入",L"Device / APO"));
    stackTextAt(StackDurationLabel,compactLabel(L"秒数",L"Seconds"));
    stackTextAt(StackSizeLabel,compactLabel(L"分辨率",L"Size"));
    stackTextAt(StackFpsLabel,compactLabel(L"帧率",L"FPS"));
    stackTextAt(StackFormatLabel,compactLabel(L"格式",L"Format"));
    stackTextAt(StackCaptureApply,compactLabel(L"保存设置",L"Apply"));
    stackTextAt(801,compactLabel(L"高级设置",L"Advanced"));
    auto preset=stackItem(StackEqPreset);
    const int current=std::max(0,int(SendMessageW(preset,CB_GETCURSEL,0,0)));
    SendMessageW(preset,CB_RESETCONTENT,0,0);
    for(const auto* name:{compactLabel(L"自定义",L"Custom"),compactLabel(L"平直",L"Flat"),compactLabel(L"低频增强",L"Bass boost"),
        compactLabel(L"人声清晰",L"Clear voice"),compactLabel(L"脚步参考",L"Footsteps"),
        compactLabel(L"影音",L"Cinema"),compactLabel(L"柔和高频",L"Soft treble")})
        SendMessageW(preset,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
    SendMessageW(preset,CB_SETCURSEL,current,0);
    InvalidateRect(compactWindow,nullptr,TRUE);
    if(compactSurface)InvalidateRect(compactSurface,nullptr,FALSE);
}

void makeStack(){
    constexpr DWORD style=WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN;
    const HINSTANCE instance=GetModuleHandleW(nullptr);
    RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    const int height=std::min<int>(860,work.bottom-work.top);
    const int width=std::min<int>(716,work.right-work.left);
    compactWindow=CreateWindowExW(WS_EX_CONTROLPARENT,L"LiteReplayCompact231",L"LiteReplay 2.3.5",
        style,work.left+20,work.top+4,width,height,nullptr,nullptr,instance,nullptr);
    if(!compactWindow)throw std::runtime_error("Cannot create LiteReplay player");
    restoreCompactPosition(compactWindow,L"Stack");
    auto make=[](const wchar_t* cls,const wchar_t* title,int id,DWORD style=0){
        return simple(compactWindow,cls,title,id,0,0,1,1,style);
    };
    auto button=[&](int id,const wchar_t* title){return make(L"BUTTON",title,id,BS_OWNERDRAW|WS_TABSTOP);};
    compactSurface=make(L"STATIC",L"",0,SS_BLACKRECT);
    SetWindowSubclass(compactSurface,stackVideoProc,1,0);
    button(StackStats,L"");button(StackHardware,L"");
    HWND specs=make(L"EDIT",L"",StackHardwareText,
        WS_BORDER|WS_VSCROLL|WS_TABSTOP|ES_MULTILINE|ES_AUTOVSCROLL|ES_READONLY);
    SendMessageW(specs,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(7,7));
    ShowWindow(specs,SW_HIDE);
    compactTitle=make(L"STATIC",compactLabel(L"尚未载入视频",L"No video loaded"),0,SS_CENTERIMAGE|SS_PATHELLIPSIS|SS_SUNKEN);
    compactClock=make(L"STATIC",L"",0,SS_CENTER|SS_CENTERIMAGE|SS_SUNKEN);
    SendMessageW(compactClock,WM_SETFONT,reinterpret_cast<WPARAM>(compactDigital),FALSE);
    compactSeek=make(TRACKBAR_CLASSW,L"",CompactSeek,TBS_NOTICKS|WS_TABSTOP);
    SendMessageW(compactSeek,TBM_SETRANGE,TRUE,MAKELPARAM(0,10000));
    enableAbsoluteTrackbar(compactSeek);
    button(CompactPrevious,L"|◀");button(CompactPlay,L"");button(CompactStop,L"■");button(CompactNext,L"▶|");
    button(CompactPick,L"");button(CompactPreview,L"");button(CompactEdit,L"");
    button(CompactTools,compactLabel(L"功能",L"Tools"));
    EnableWindow(stackItem(CompactPreview),FALSE);
    compactList=make(L"LISTBOX",L"",CompactLoad,WS_BORDER|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|
        LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|WS_VSCROLL|WS_TABSTOP);
    SendMessageW(compactList,LB_SETITEMHEIGHT,0,20);
    button(803,tr("library"));button(CompactQueue,L"");
    make(L"STATIC",L"",StackEqStatus,SS_ENDELLIPSIS|SS_CENTERIMAGE);
    auto combo=[&](int id){
        HWND control=make(WC_COMBOBOXW,L"",id,CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_TABSTOP|WS_VSCROLL);
        SendMessageW(control,CB_SETITEMHEIGHT,WPARAM(-1),19);
        SendMessageW(control,CB_SETITEMHEIGHT,0,20);
        return control;
    };
    combo(StackEqPreset);
    button(StackEqApply,L"");button(StackEqBypass,L"");button(StackEqDevice,L"");
    for(int i=0;i<10;++i){
        make(L"STATIC",L"0 dB",StackEqValue+i,SS_CENTER);
        const auto freq=eqFrequencies[size_t(i)];
        const auto title=freq>=1000?std::to_wstring(freq/1000)+L"k":std::to_wstring(freq);
        make(L"STATIC",title.c_str(),StackEqLabel+i,SS_CENTER);
        auto slider=make(TRACKBAR_CLASSW,L"",StackEqFirst+i,TBS_VERT|TBS_NOTICKS|WS_TABSTOP);
        SendMessageW(slider,TBM_SETRANGE,TRUE,MAKELPARAM(0,24));
        SendMessageW(slider,TBM_SETPOS,TRUE,12);
        stackGains[size_t(i)]=0;
    }
    for(int id:{StackDurationLabel,StackSizeLabel,StackFpsLabel,StackFormatLabel})make(L"STATIC",L"",id);
    SendMessageW(make(L"EDIT",L"",StackDuration,WS_BORDER|WS_TABSTOP|ES_NUMBER),EM_SETLIMITTEXT,3,0);
    auto fill=[](HWND control,const wchar_t* name){SendMessageW(control,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));};
    auto sizes=combo(StackSize);for(auto const& size:resolutions)fill(sizes,(std::to_wstring(size.height)+L"p").c_str());
    auto rates=combo(StackFps);for(int rate:frameRates)fill(rates,std::to_wstring(rate).c_str());
    auto containers=combo(StackFormat);fill(containers,L"MP4");fill(containers,L"MKV");
    compactState=make(L"STATIC",L"",StackCaptureState,SS_CENTERIMAGE|SS_ENDELLIPSIS);
    button(Toggle,tr("replay.004"));button(Save,tr("save"));button(StackCaptureApply,L"");button(801,L"");
    makeChrome(compactWindow);
    localizeStack();refreshStackSettings(false);stackEqStatus();
    stopCompact();layoutStack();
}
