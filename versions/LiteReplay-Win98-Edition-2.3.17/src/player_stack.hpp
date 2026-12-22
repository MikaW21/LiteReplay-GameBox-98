constexpr int StackEqFirst=2140,StackEqValue=2150,StackEqLabel=2160,StackEqPreset=2170,
    StackEqApply=2171,StackEqBypass=2172,StackEqDevice=2173,StackEqStatus=2174,
    StackDuration=2180,StackSize=2181,StackFps=2182,StackFormat=2183,StackCaptureApply=2184,
    StackDurationLabel=2185,StackSizeLabel=2186,StackFpsLabel=2187,StackFormatLabel=2188,
    StackCaptureState=2189;
constexpr COLORREF stackFace=RGB(38,38,57),stackTrim=RGB(111,109,145),stackText=RGB(231,230,244),
    stackAccent=RGB(236,190,112),stackListText=RGB(160,228,189),stackReadout=RGB(12,15,24),
    stackEqBay=RGB(30,30,48);
bool stackUpdating=false,stackSettingsDirty=false;
enum class FoldPage { Closed, Media, Equalizer, Monitor, Replay, Editor, Keys, Quick };
constexpr int FoldKeys=2274,FoldQuick=2275;
constexpr int StackEqA=2248,StackEqB=2249;
constexpr int FoldMedia=2230,FoldEq=2231,FoldMonitor=2232,FoldReplay=2233;
constexpr int FoldEqMore=2234,FoldReplayMore=2235,FoldReplayCommit=2236;
constexpr int StackEqToggle=2237,stackEqDockHeight=134,stackPlayerMinHeight=420;
constexpr UINT_PTR foldTimer=52;
constexpr UINT_PTR eqDockTimer=53;
int eqDockPixels=0,eqDockStartPixels=0;
ULONGLONG eqDockStarted=0;
FoldPage foldPage=FoldPage::Closed;
FoldPage foldFace=FoldPage::Closed;
bool foldAnimating=false;
bool foldEqExpanded=false,foldReplayExpanded=false;
bool stackEqDockOpen=false;
std::array<RECT,9> stackSections{};
RECT foldLeaf{};
int foldForeshorten=0;
std::array<RECT,3> stackEqGroups{};
std::array<int,10> stackGains{};
RECT stackEqGraph{},stackVideoBorder{};

HWND stackItem(int id){return GetDlgItem(compactWindow,id);}
void stackTextAt(int id,const wchar_t* text){SetDlgItemTextW(compactWindow,id,text);}

// Each bank plays the same short phrase. The ten tone levels follow its EQ gains.
void playEqReference(const std::array<int,10>& gains){
    constexpr int rate=44100,frames=rate*2;
    static std::vector<unsigned char> wav(44+2*frames);
    PlaySoundW(nullptr,nullptr,0);
    auto number=[](unsigned char* dst,unsigned value,int bytes){
        for(int i=0;i<bytes;++i)dst[i]=static_cast<unsigned char>(value>>(8*i));
    };
    memcpy(wav.data(),"RIFF",4);number(wav.data()+4,36+2*frames,4);
    memcpy(wav.data()+8,"WAVEfmt ",8);number(wav.data()+16,16,4);
    number(wav.data()+20,1,2);number(wav.data()+22,1,2);
    number(wav.data()+24,rate,4);number(wav.data()+28,2*rate,4);
    number(wav.data()+32,2,2);number(wav.data()+34,16,2);
    memcpy(wav.data()+36,"data",4);number(wav.data()+40,2*frames,4);
    std::array<double,10> level{};
    for(size_t b=0;b<level.size();++b)
        level[b]=1950*std::pow(10.0,(gains[b]+eqHeadroom(gains))/20.0);
    for(int i=0;i<frames;++i){
        const double time=double(i)/rate;
        double sample=0;
        for(size_t b=0;b<level.size();++b){
            const double beat=std::fmod(time+(b%3)*0.125,0.5);
            const double envelope=std::min(1.0,beat*120)*std::exp(-beat*(3+b));
            sample+=level[b]*envelope*std::sin(6.283185307179586*eqFrequencies[b]*time);
        }
        sample*=std::min({1.0,time*80,(2-time)*60});
        number(wav.data()+44+2*i,static_cast<unsigned short>(std::lround(sample)),2);
    }
    if(!PlaySoundW(reinterpret_cast<LPCWSTR>(wav.data()),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT))
        throw std::runtime_error("Cannot play the EQ reference sound");
}

void labelStackEqToggle(){
    stackTextAt(StackEqToggle,stackEqDockOpen?compactLabel(L"收起 EQ",L"Hide EQ"):compactLabel(L"展开 EQ",L"Show EQ"));
    InvalidateRect(stackItem(StackEqToggle),nullptr,FALSE);
}

void stackFill(HDC dc,const RECT& rect,COLORREF color){
    SetDCBrushColor(dc,color);
    FillRect(dc,&rect,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

#include "player_shortcuts.hpp"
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
        compactLabel(L"选择素材",L"Choose media"),compactLabel(L"即时回放设置",L"Instant replay settings"),
        compactLabel(L"性能与电脑配置",L"Performance and specs"),compactLabel(L"EQ 调节",L"EQ controls"),compactLabel(L"剪辑工作区",L"Editing workspace"),
        compactLabel(L"全局快捷键",L"Global shortcuts"),compactLabel(L"快捷操作",L"Quick actions")};
    SaveDC(dc);
    SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,stackText);
    for(size_t i=0;i<stackSections.size();++i){
        auto section=stackSections[i];
        if(IsRectEmpty(&section))continue;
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
    if(foldAnimating&&!IsRectEmpty(&foldLeaf)){
        const int x=foldLeaf.left,y=foldLeaf.top,end=foldLeaf.right,bottom=foldLeaf.bottom;
        POINT corners[]={{x,y},{end,y+foldForeshorten},{end,bottom-foldForeshorten},{x,bottom}};
        const auto brush=SelectObject(dc,GetStockObject(DC_BRUSH));
        const auto pen=SelectObject(dc,GetStockObject(DC_PEN));
        SetDCBrushColor(dc,RGB(57,54,81));SetDCPenColor(dc,stackTrim);Polygon(dc,corners,4);
        SetDCPenColor(dc,stackAccent);MoveToEx(dc,x,y,nullptr);LineTo(dc,x,bottom);
        SetDCPenColor(dc,RGB(95,89,124));
        for(int offset:{26,62,96}){
            MoveToEx(dc,x+2,y+offset,nullptr);
            LineTo(dc,end,y+offset+foldForeshorten*(bottom-y-2*offset)/(bottom-y));
        }
        if(end-x>82&&foldFace!=FoldPage::Closed){
            RECT title{x+10,y+4,end-5,y+26};
            DrawTextW(dc,captions[foldFace==FoldPage::Media?2:foldFace==FoldPage::Equalizer?1:foldFace==FoldPage::Monitor?4:foldFace==FoldPage::Editor?6:foldFace==FoldPage::Keys?7:foldFace==FoldPage::Quick?8:3],
                -1,&title,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
        }
        SelectObject(dc,pen);SelectObject(dc,brush);
    }
    chromeBevel(dc,stackVideoBorder,stackReadout,chromeEdge,stackTrim);
    if(!IsRectEmpty(&stackSections[1]))stackPaintEqGraph(dc);
    if(eqDockPixels>38)
        for(const auto& bay:stackEqGroups)chromeBevel(dc,bay,stackEqBay,chromeEdge,stackTrim);
    if(!IsRectEmpty(&stackSections[4]))paintStackSidebar(dc);
    RestoreDC(dc,-1);
}

bool stackDrawButton(const DRAWITEMSTRUCT& draw){
    if(draw.CtlType!=ODT_BUTTON)return false;
    auto rect=draw.rcItem;
    const bool pushed=(draw.itemState&ODS_SELECTED)!=0;
    const bool disabled=(draw.itemState&ODS_DISABLED)!=0;
    const bool primary=draw.CtlID==CompactPlay||draw.CtlID==Save||
        (draw.CtlID==StackEqToggle&&stackEqDockOpen)||
        (draw.CtlID==CompactEdit&&foldPage==FoldPage::Editor)||
        (audioPanel&&draw.CtlID==UINT(StackEqA+audioPanel->auditionBank()))||
        (draw.CtlID==FoldKeys&&foldPage==FoldPage::Keys)||(draw.CtlID==FoldQuick&&foldPage==FoldPage::Quick)||
        draw.CtlID==KeySave||
        (foldPage>=FoldPage::Media&&foldPage<=FoldPage::Replay&&draw.CtlID==UINT(FoldMedia+int(foldPage)-1))||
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
    const bool sideTab=(draw.CtlID>=FoldMedia&&draw.CtlID<=FoldReplay)||draw.CtlID==FoldQuick||draw.CtlID==FoldKeys;
    if(sideTab||draw.CtlID==StackEqToggle){
        const int x=label.left+3,y=(label.top+label.bottom)/2;
        const bool vertical=!sideTab;
        const int direction=primary?-1:1;
        for(int i=0;i<3;++i){
            const int offset=direction*(i-1);
            RECT mark=vertical?RECT{x+i-2,y+offset,x+3-i,y+offset+1}:
                RECT{x+offset,y+i-2,x+offset+1,y+3-i};
            stackFill(draw.hDC,mark,primary?stackAccent:RGB(180,188,205));
        }
        label.left+=8;
    }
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
        RECT groove{8,middle-3,area.right-8,middle+4};
        chromeBevel(draw.hdc,groove,stackReadout,chromeEdge,stackTrim);
        for(int i=1;i<10;++i){
            int tick=groove.left+(groove.right-groove.left)*i/10;
            stackFill(draw.hdc,{tick,middle+1,tick+1,middle+3},stackTrim);
        }
        if(IsWindowEnabled(draw.hdr.hwndFrom)){
            RECT played{groove.left,middle-1,std::max<LONG>(groove.left,thumbX),middle+2};
            stackFill(draw.hdc,played,stackAccent);
            RECT knob{thumbX-5,middle-6,thumbX+6,middle+7};
            chromeBevel(draw.hdc,knob,stackAccent,RGB(255,222,165),chromeEdge);
            stackFill(draw.hdc,{thumbX,middle-3,thumbX+1,middle+4},stackReadout);
        }
        if(GetFocus()==draw.hdr.hwndFrom)DrawFocusRect(draw.hdc,&area);
        return CDRF_SKIPDEFAULT;
    }
    const int x=(area.left+area.right)/2;
    RECT groove{x-3,8,x+4,area.bottom-8};stackFill(draw.hdc,groove,RGB(13,18,28));
    const int center=(area.top+area.bottom)/2;
    const int y=(thumb.top+thumb.bottom)/2;
    InflateRect(&groove,-2,0);stackFill(draw.hdc,groove,stackTrim);
    stackFill(draw.hdc,{groove.left,std::min(center,y),groove.right,std::max(center,y)},
        y<center?stackAccent:RGB(100,190,177));
    for(int i=0;i<=4;++i){
        int tick=groove.top+(groove.bottom-groove.top-1)*i/4;
        stackFill(draw.hdc,{x-9,tick,x-5,tick+1},stackTrim);
    }
    RECT zero{x-8,(area.top+area.bottom)/2,x+9,(area.top+area.bottom)/2+1};
    stackFill(draw.hdc,zero,stackTrim);
    RECT knob{x-11,y-5,x+12,y+6};stackFill(draw.hdc,knob,RGB(14,18,25));
    InflateRect(&knob,-1,-1);chromeBevel(draw.hdc,knob,RGB(170,187,201),RGB(221,228,233),RGB(81,97,115));
    RECT notch{x-4,y,x+5,y+1};stackFill(draw.hdc,notch,RGB(46,62,80));
    if(GetFocus()==draw.hdr.hwndFrom)DrawFocusRect(draw.hdc,&area);
    return CDRF_SKIPDEFAULT;
}

LRESULT CALLBACK stackEqSliderProc(HWND slider,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    static HWND previous=nullptr;
    static POINT lastPoint{};
    static DWORD lastTime=0;
    if(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK){
        const POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
        const DWORD now=GetMessageTime();
        if(msg==WM_LBUTTONDBLCLK||(previous==slider&&now-lastTime<=GetDoubleClickTime()&&
            std::abs(point.x-lastPoint.x)<=GetSystemMetrics(SM_CXDOUBLECLK)/2&&
            std::abs(point.y-lastPoint.y)<=GetSystemMetrics(SM_CYDOUBLECLK)/2)){
            previous=nullptr;
            SetFocus(slider);
            SendMessageW(slider,TBM_SETPOS,TRUE,12);
            SendMessageW(GetParent(slider),WM_VSCROLL,TB_ENDTRACK,reinterpret_cast<LPARAM>(slider));
            return 0;
        }
        previous=slider;lastPoint=point;lastTime=now;
    }
    return DefSubclassProc(slider,msg,w,l);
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
            DrawTextW(dc,compactLabel(L"打开视频，或从右侧「素材」选择",L"Open a video or choose one from Media on the right"),
                -1,&area,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
        }
        EndPaint(surface,&paint);return 0;
    }
    return DefSubclassProc(surface,msg,w,l);
}

#include "player_foldout.hpp"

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
    labelShortcutPages();
    stackTextAt(CompactPick,compactLabel(L"打开",L"Open"));
    stackTextAt(CompactPreview,compactLabel(L"独立预览",L"Pop out"));
    stackTextAt(CompactEdit,compactLabel(L"剪辑",L"Edit"));
    stackTextAt(CompactQueue,compactLabel(L"播放所选",L"Play selection"));
    stackTextAt(FoldMedia,compactLabel(L"素材",L"Media"));
    stackTextAt(FoldEq,L"EQ");
    stackTextAt(FoldMonitor,compactLabel(L"性能",L"Monitor"));
    stackTextAt(FoldReplay,compactLabel(L"回放设置",L"Replay"));
    stackTextAt(FoldEqMore,foldEqExpanded?compactLabel(L"收起设备与音量",L"Hide audio controls"):compactLabel(L"展开设备与音量",L"Show audio controls"));
    stackTextAt(FoldReplayMore,foldReplayExpanded?compactLabel(L"收起回放详细设置",L"Hide replay details"):compactLabel(L"展开回放详细设置",L"Show replay details"));
    stackTextAt(FoldReplayCommit,compactLabel(L"保存详细设置",L"Save detailed settings"));
    stackTextAt(StackStats,compactLabel(L"性能监视器",L"Performance"));
    stackTextAt(StackHardware,compactLabel(L"电脑配置",L"Computer specs"));
    if(!stackShowStats)showStackComputer();
    stackTextAt(StackEqApply,compactLabel(L"应用 EQ",L"Apply EQ"));
    labelStackEqToggle();
    stackTextAt(StackEqBypass,compactLabel(L"旁路",L"Bypass"));
    stackTextAt(StackEqDevice,compactLabel(L"设备与接入",L"Device / APO"));
    stackTextAt(StackDurationLabel,compactLabel(L"秒数",L"Seconds"));
    stackTextAt(StackSizeLabel,compactLabel(L"分辨率",L"Size"));
    stackTextAt(StackFpsLabel,compactLabel(L"帧率",L"FPS"));
    stackTextAt(StackFormatLabel,compactLabel(L"格式",L"Format"));
    stackTextAt(StackCaptureApply,compactLabel(L"保存设置",L"Apply"));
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
    const int height=std::min<int>(624,work.bottom-work.top)-stackEqDockHeight;
    const int width=initialFoldWidth(work.right-work.left);
    compactWindow=CreateWindowExW(WS_EX_CONTROLPARENT,L"LiteReplayCompact231",L"LiteReplay 2.3.17",
        style,work.left+20,work.top+4,width,height,nullptr,nullptr,instance,nullptr);
    if(!compactWindow)throw std::runtime_error("Cannot create LiteReplay player");
    restoreCompactPosition(compactWindow,L"Stack");
    reserveFoldSpace(compactWindow);
    auto make=[](const wchar_t* cls,const wchar_t* title,int id,DWORD style=0){
        return simple(compactWindow,cls,title,id,0,0,1,1,style);
    };
    auto button=[&](int id,const wchar_t* title){return make(L"BUTTON",title,id,BS_OWNERDRAW|WS_TABSTOP);};
    for(int id:{FoldMedia,FoldEq,FoldMonitor,FoldReplay,FoldEqMore,FoldReplayMore,FoldReplayCommit})button(id,L"");
    for(int id:{FoldKeys,FoldQuick,KeySave,KeyReset})button(id,L"");
    for(int id:quickActions)button(id,L"");
    for(int i=0;i<5;++i){
        make(L"STATIC",L"",KeyLabel+i,SS_CENTERIMAGE);
        auto field=make(HOTKEY_CLASSW,L"",KeyField+i,WS_TABSTOP);
        SetWindowSubclass(field,replaySkinProc,replaySkinId,DWORD_PTR(ReplaySkin::Hotkey));
    }
    make(L"STATIC",L"",KeyHint,SS_CENTERIMAGE);
    make(L"STATIC",L"",KeyFixed);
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
    button(StackEqA,L"A");button(StackEqB,L"B");button(StackEqApply,L"");button(StackEqBypass,L"");button(StackEqDevice,L"");
    for(int i=0;i<10;++i){
        make(L"STATIC",L"0 dB",StackEqValue+i,SS_CENTER);
        const auto freq=eqFrequencies[size_t(i)];
        const auto title=freq>=1000?std::to_wstring(freq/1000)+L"k":std::to_wstring(freq);
        make(L"STATIC",title.c_str(),StackEqLabel+i,SS_CENTER);
        auto slider=make(TRACKBAR_CLASSW,L"",StackEqFirst+i,TBS_VERT|TBS_NOTICKS|WS_TABSTOP);
        SendMessageW(slider,TBM_SETRANGE,TRUE,MAKELPARAM(0,24));
        SetWindowSubclass(slider,stackEqSliderProc,1,0);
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
    button(StackEqToggle,L"");button(Toggle,tr("replay.004"));button(Save,tr("save"));button(StackCaptureApply,L"");
    makeChrome(compactWindow);
    localizeStack();refreshStackSettings(false);stackEqStatus();
    stopCompact();layoutStack();
}
