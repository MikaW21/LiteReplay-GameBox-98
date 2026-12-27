// Included by app.cpp after the existing desktop and page functions.
constexpr int CompactMode=2100, CompactTools=2101, CompactQueue=2102,
    CompactPlay=2103, CompactStop=2104, CompactPrevious=2105, CompactNext=2106,
    CompactPreview=2107, CompactEdit=2108, CompactLoad=2109, CompactPick=2110,
    CompactSeek=2111, CompactSnapshot=2112, CompactMark=2113, CompactBrowse=2114;
constexpr UINT_PTR compactTick=1;
HWND compactWindow{},compactTools{},compactScreenshots{},compactTitle{},compactClock{},
    compactState{},compactSeek{},compactList{},compactSurface{};
std::array<HWND,RetroDesktop::Count> toolWindows{};
bool compactMode=true,compactDragging=false;
std::filesystem::path compactPath;
std::vector<std::filesystem::path> compactRows;
MediaPlayback compactPlayback;
HBRUSH compactBackground{},compactReadout{},compactSection{},compactEqBay{};
HFONT compactDigital{},playerBody{},playerHeading{};

const wchar_t* compactLabel(const wchar_t* zh,const wchar_t* en){return suite.english?en:zh;}
#include "player_chrome.hpp"
bool compactShellActive(){return compactMode&&compactWindow;}
bool compactShellVisible(){return compactWindow&&IsWindowVisible(compactWindow)&&!IsIconic(compactWindow);}
bool compactPageVisible(int page){return toolWindows[page]&&IsWindowVisible(toolWindows[page])&&!IsIconic(toolWindows[page]);}

bool playerMotion=true;
bool playerAnimationsEnabled(){return playerMotion;}

constexpr UINT_PTR toolRevealTimer=54;

bool clipToolReveal(HWND panel,double progress){
    RECT frame{};
    if(!GetWindowRect(panel,&frame))return false;
    const int width=std::max(1,int(std::lround((frame.right-frame.left)*progress)));
    HRGN region=CreateRectRgn(0,0,width,frame.bottom-frame.top);
    if(!region)return false;
    if(SetWindowRgn(panel,region,TRUE))return true;
    DeleteObject(region);return false;
}

LRESULT CALLBACK toolRevealProc(HWND panel,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR started){
    const bool tick=msg==WM_TIMER&&w==toolRevealTimer;
    if(tick){
        const double t=std::min(1.0,double(GetTickCount()-DWORD(started))/200.0);
        if(t<1.0&&clipToolReveal(panel,t*t*(3-2*t)))return 0;
    }
    if(tick||msg==WM_NCDESTROY||(msg==WM_SHOWWINDOW&&!w)||msg==WM_ENTERSIZEMOVE){
        KillTimer(panel,toolRevealTimer);
        RemoveWindowSubclass(panel,toolRevealProc,id);
        if(msg!=WM_NCDESTROY)SetWindowRgn(panel,nullptr,TRUE);
        if(tick)return 0;
    }
    return DefSubclassProc(panel,msg,w,l);
}

void showShell(HWND target){
    const bool tool=target!=compactWindow&&target!=window;
    if(tool&&!IsIconic(target)&&GetForegroundWindow()!=target&&
        playerAnimationsEnabled()&&
        SetWindowSubclass(target,toolRevealProc,toolRevealTimer,GetTickCount())){
        if(!SetTimer(target,toolRevealTimer,15,nullptr)||!clipToolReveal(target,0)){
            KillTimer(target,toolRevealTimer);
            RemoveWindowSubclass(target,toolRevealProc,toolRevealTimer);
            SetWindowRgn(target,nullptr,TRUE);
        }
    }
    if(IsIconic(target))ShowWindow(target,SW_RESTORE);else ShowWindow(target,SW_SHOW);
    if(target==compactWindow)ShowOwnedPopups(target,TRUE);
    SetForegroundWindow(target);
}

void saveCompactPosition(HWND panel,const wchar_t* key){
    RECT rect{};
    if(!GetWindowRect(panel,&rect))return;
    const auto x=std::to_wstring(rect.left),y=std::to_wstring(rect.top);
    WritePrivateProfileStringW(L"PlayerLayout",(std::wstring(key)+L"X").c_str(),x.c_str(),settings.c_str());
    WritePrivateProfileStringW(L"PlayerLayout",(std::wstring(key)+L"Y").c_str(),y.c_str(),settings.c_str());
}

void restoreCompactPosition(HWND panel,const wchar_t* key){
    RECT rect{};if(!GetWindowRect(panel,&rect))return;
    const int x=int(GetPrivateProfileIntW(L"PlayerLayout",(std::wstring(key)+L"X").c_str(),rect.left,settings.c_str()));
    const int y=int(GetPrivateProfileIntW(L"PlayerLayout",(std::wstring(key)+L"Y").c_str(),rect.top,settings.c_str()));
    MONITORINFO monitor{sizeof(monitor)};
    if(!GetMonitorInfoW(MonitorFromPoint({x,y},MONITOR_DEFAULTTONEAREST),&monitor))return;
    const auto area=monitor.rcWork;
    const int right=std::max<int>(area.left,area.right-(rect.right-rect.left));
    const int bottom=std::max<int>(area.top,area.bottom-(rect.bottom-rect.top));
    SetWindowPos(panel,nullptr,std::clamp<int>(x,area.left,right),std::clamp<int>(y,area.top,bottom),0,0,
        SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
}

void sizeToolPage(int page){
    RECT r{};GetClientRect(toolWindows[page],&r);
    const int width=std::max(1,int(r.right)-2);
    const int height=std::max(1,int(r.bottom)-chromeHeight-1);
    MoveWindow(pages[page],1,chromeHeight,width,height,TRUE);
    layoutPage(page,width,height);
}

void closeToolPage(int page){
    if(!toolWindows[page])return;
    HWND host=toolWindows[page];
    toolWindows[page]=nullptr;
    setPageVisible(page,false);
    SetParent(pages[page],desktop.frame(page));
    desktop.attach(page,pages[page]);
    DestroyWindow(host);
}

LRESULT CALLBACK toolProc(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_NCCREATE){
        auto* create=reinterpret_cast<CREATESTRUCTW*>(l);
        SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    const int page=int(GetWindowLongPtrW(h,GWLP_USERDATA))-1;
    if(page<0||page>=RetroDesktop::Count)return DefWindowProcW(h,msg,w,l);
    if(auto result=chromeMessage(h,msg,w,l))return *result;
    if(msg==WM_SIZE&&toolWindows[page]==h&&w!=SIZE_MINIMIZED){chromeLayout(h);sizeToolPage(page);return 0;}
    if(msg==WM_DRAWITEM&&chromeDrawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l)))return TRUE;
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT){
        PAINTSTRUCT paint{};HDC dc=BeginPaint(h,&paint);chromePaint(h,dc);EndPaint(h,&paint);return 0;
    }
    if(msg==WM_CLOSE){closeToolPage(page);return 0;}
    return DefWindowProcW(h,msg,w,l);
}

void openFoldEditor();
bool focusFoldHost(int page);
void openToolPage(int page){
    if(page==2){openFoldEditor();return;}
    if(focusFoldHost(page))return;
    if(!toolWindows[page]){
        constexpr SIZE sizes[]={{710,595},{680,775},{1120,755},{850,675},{800,690},
            {840,770},{705,715},{500,430},{660,440},{570,340}};
        MONITORINFO monitor{sizeof(monitor)};
        if(!GetMonitorInfoW(MonitorFromWindow(compactWindow,MONITOR_DEFAULTTONEAREST),&monitor))
            monitor.rcWork={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
        const RECT work=monitor.rcWork;
        constexpr DWORD toolStyle=WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN;
        const int width=std::min<int>(sizes[page].cx,work.right-work.left);
        const int height=std::min<int>(sizes[page].cy,work.bottom-work.top);
        RECT main{};GetWindowRect(compactWindow,&main);
        HWND host=CreateWindowExW(WS_EX_CONTROLPARENT,L"LiteReplayTool231",tr(navKeys[page]),
            toolStyle,std::clamp<int>(main.left+36,work.left,work.right-width),
            std::clamp<int>(main.top+54,work.top,work.bottom-height),width,height,
            compactWindow,nullptr,GetModuleHandleW(nullptr),reinterpret_cast<void*>(INT_PTR(page+1)));
        if(!host)throw std::runtime_error("Cannot open LiteReplay tool window");
        toolWindows[page]=host;
        desktop.attach(page,nullptr);
        SetParent(pages[page],host);
        ShowWindow(pages[page],SW_SHOW);
        makeChrome(host);
        sizeToolPage(page);
        showShell(host);
        setPageVisible(page,true);
    }else showShell(toolWindows[page]);
}

void compactTime(LONGLONG position){
    auto label=recordingMarkerTime(position/10000);
    const auto duration=compactPlayback.duration();
    if(duration>0)label+=L" / "+recordingMarkerTime(duration/10000);
    SetWindowTextW(compactClock,label.c_str());
}

void stopCompact(){
    lr::hover::preview.hide(compactSeek);
    KillTimer(compactWindow,compactTick);
    compactPlayback.stop();
    if(compactWindow)InvalidateRect(compactWindow,nullptr,FALSE);
    compactDragging=false;
    SendMessageW(compactSeek,TBM_SETPOS,TRUE,0);
    EnableWindow(compactSeek,FALSE);
    if(compactClock)compactTime(0);
    SetDlgItemTextW(compactWindow,CompactPlay,compactLabel(L"播放",L"Play"));
}

void updateCompactQueue(){
    if(!compactList)return;
    std::vector<std::filesystem::path> rows;
    if(mediaLibrary){
        for(const auto& asset:mediaLibrary->assets()){
            if(asset.type!="png")rows.emplace_back(wide(asset.path));
        }
    }
    if(rows==compactRows)return;
    std::wstring selected;
    const auto index=SendMessageW(compactList,LB_GETCURSEL,0,0);
    if(index>=0&&size_t(index)<compactRows.size())selected=compactRows[size_t(index)].wstring();
    compactRows=std::move(rows);
    SendMessageW(compactList,LB_RESETCONTENT,0,0);
    for(size_t i=0;i<compactRows.size();++i){
        const auto name=compactRows[i].filename().wstring();
        SendMessageW(compactList,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));
        if(compactRows[i]==compactPath||compactRows[i]==selected)
            SendMessageW(compactList,LB_SETCURSEL,i,0);
    }
}

void loadCompact(const std::filesystem::path& path,bool play){
    if(path.empty()||!std::filesystem::is_regular_file(path))
        throw std::runtime_error("Media file missing / 找不到素材文件");
    stopCompact();
    compactPath=path;
    InvalidateRect(compactSurface,nullptr,FALSE);
    SetWindowTextW(compactTitle,path.filename().c_str());
    EnableWindow(GetDlgItem(compactWindow,CompactPreview),TRUE);
    for(size_t i=0;i<compactRows.size();++i){
        if(compactRows[i]==path)SendMessageW(compactList,LB_SETCURSEL,i,0);
    }
    if(play){
        mediaLibrary->closeViewer();
        compactPlayback.open(compactSurface,path.wstring(),0);
        if(!SetTimer(compactWindow,compactTick,100,nullptr)){
            stopCompact();throw std::runtime_error("Cannot start playback timer");
        }
    }
}

#include "player_stack.hpp"

void refreshCompact(bool replayReady,bool canDirect){
    if(!compactWindow)return;
    SetDlgItemTextW(compactWindow,Toggle,tr(replayRequested?"replay.003":"replay.004"));
    EnableWindow(GetDlgItem(compactWindow,Toggle),replayRequested||!captureStopping);
    EnableWindow(GetDlgItem(compactWindow,Save),replayReady);
    stackTextAt(RetroDesktop::DirectToggle,directLabel());
    EnableWindow(stackItem(RetroDesktop::DirectToggle),canDirect);
    EnableWindow(stackItem(CompactMark),directPending);
    SetDlgItemTextW(compactTools,RetroDesktop::DirectToggle,directLabel());
    EnableWindow(GetDlgItem(compactTools,RetroDesktop::DirectToggle),canDirect);
    auto state=std::wstring(compactLabel(L"回放 ",L"Replay "))+
        (replayReady?compactLabel(L"缓存中",L"Buffering"):replayRequested?compactLabel(L"启动中",L"Starting"):compactLabel(L"关闭",L"Off"));
    if(directPending)state+=L"  |  "+std::wstring(tr("direct.active"));
    SetWindowTextW(compactState,state.c_str());
    updateCompactQueue();
    refreshStackSettings(engine->running()||directPending);
    EnableWindow(stackItem(FoldReplayCommit),!engine->running()&&!directPending);
    stackEqStatus();
}

void openFoldEditor(){
    showShell(compactWindow);
    enterEditorWorkspace();
}

void switchCompact(bool enabled){
    if(!WritePrivateProfileStringW(L"Win98",L"CompactUI",enabled?L"1":L"0",settings.c_str()))
        throw std::runtime_error("Cannot save interface setting");
    compactMode=enabled;
    if(enabled){
        if(IsWindowVisible(window))pauseHiddenPanels();
        ShowWindow(window,SW_HIDE);
        showShell(compactWindow);
    }else{
        if(compactPlayback.playing())compactPlayback.pause();
        if(editorActive)finishEditorReturn();
        releaseFoldHost();
        for(int page=0;page<RetroDesktop::Count;++page)closeToolPage(page);
        for(HWND panel:{compactTools,compactScreenshots,compactWindow})ShowWindow(panel,SW_HIDE);
        showShell(window);
        layout();
        for(int page:{2,3,4})if(desktop.visible(page))setPageVisible(page,true);
    }
    refresh();
}

void compactClick(HWND source,int id,int notice){
    if(id==CompactLoad||id==CompactQueue){
        if(notice!=(id==CompactLoad?LBN_DBLCLK:BN_CLICKED))return;
        const auto selected=SendMessageW(compactList,LB_GETCURSEL,0,0);
        if(selected>=0&&size_t(selected)<compactRows.size())loadCompact(compactRows[size_t(selected)],true);
        return;
    }
    if(source==compactWindow&&((id==StackDuration&&notice==EN_CHANGE)||
        ((id==StackSize||id==StackFps||id==StackFormat)&&notice==CBN_SELCHANGE))){
        if(!stackUpdating)stackSettingsDirty=true;
        return;
    }
    if(id==StackEqPreset&&notice==CBN_SELCHANGE){
        const int preset=int(SendMessageW(stackItem(id),CB_GETCURSEL,0,0))-1;
        if(preset>=0)audioPanel->setEqualizerPreset(preset);
        stackEqStatus();
        return;
    }
    if(notice!=BN_CLICKED)return;
    switch(id){
    case PlayerBackFive:case PlayerForwardFive:
        if(!editorActive&&compactPlayback.ready()){
            if(const auto at=compactPlayback.position())
                compactTime(compactPlayback.seek(*at+(id==PlayerBackFive?-50000000LL:50000000LL)));
        }
        return;
    case CompactMode:switchCompact(!compactMode);return;
    case CompactTools:showShell(compactTools);return;
    case FoldMedia:case FoldEq:case FoldMonitor:case FoldReplay:
        toggleFold(FoldPage(id-FoldMedia+1));return;
    case FoldKeys:
        if(foldPage!=FoldPage::Keys)setShortcutFields(currentShortcuts());
        toggleFold(FoldPage::Keys);return;
    case PlayerMute:togglePreviewMute();return;
    case PlayerLoop:case PlayerPin:case PlayerMotion:togglePlayerOption(id);return;
    case FoldQuick:toggleFold(FoldPage::Quick);return;
    case KeySave:saveStackShortcuts();return;
    case KeyReset:{
        constexpr BYTE mods=HOTKEYF_CONTROL|HOTKEYF_SHIFT;
        setShortcutFields({MAKEWORD(VK_F10,mods),MAKEWORD(VK_F6,mods),MAKEWORD(VK_F5,mods),
            MAKEWORD(VK_F11,mods),MAKEWORD(VK_F8,mods)});
        return;}
    case StackEqA:case StackEqB:
        audioPanel->audition(id-StackEqA);
        SendMessageW(stackItem(StackEqPreset),CB_SETCURSEL,0,0);
        stackEqStatus();
        for(int slot:{StackEqA,StackEqB})InvalidateRect(stackItem(slot),nullptr,TRUE);
        if(!audioPanel->equalizerConfigured()){
            playEqReference(audioPanel->equalizerGains());
            notify(compactLabel(L"正在播放两秒参考音",L"Playing two-second EQ reference"));
        }
        return;
    case StackEqToggle:toggleStackEqDock();return;
    case FoldEqMore:
        foldEqExpanded=!foldEqExpanded;
        stackTextAt(FoldEqMore,foldEqExpanded?compactLabel(L"收起设备与音量",L"Hide audio controls"):compactLabel(L"展开设备与音量",L"Show audio controls"));
        layoutStack();return;
    case FoldReplayMore:
        foldReplayExpanded=!foldReplayExpanded;
        stackTextAt(FoldReplayMore,foldReplayExpanded?compactLabel(L"收起回放详细设置",L"Hide replay details"):compactLabel(L"展开回放详细设置",L"Show replay details"));
        layoutStack();return;
    case FoldReplayCommit:saveStackSettings(true);return;
    case EditorBack:returnToPlayer();return;
    case IDCANCEL:
        if(source==compactWindow&&editorActive){returnToPlayer();return;}
        if(source==compactWindow){toggleFold(FoldPage::Closed);return;}
        break;
    case StackStats:case StackHardware:selectStackSidebar(id==StackStats);return;
    case CompactSnapshot:showShell(compactScreenshots);return;
    case StackEqDevice:choosePage(4);return;
    case StackEqApply:case StackEqBypass:audioPanel->applyEqualizer(id==StackEqBypass);stackEqStatus();return;
    case StackCaptureApply:saveStackSettings();return;
    case CompactBrowse:
    case CompactPick:{
        wchar_t name[32768]{};
        OPENFILENAMEW chooser{sizeof(chooser)};
        chooser.hwndOwner=source;chooser.lpstrFile=name;chooser.nMaxFile=DWORD(std::size(name));
        chooser.lpstrFilter=L"Video (*.mp4;*.mkv;*.mov;*.avi;*.webm;*.ts)\0*.mp4;*.mkv;*.mov;*.avi;*.webm;*.ts\0\0";
        chooser.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
        if(GetOpenFileNameW(&chooser))loadCompact(name,true);
        return;}
    case CompactPlay:
        if(compactPath.empty()){compactClick(source,CompactPick,BN_CLICKED);return;}
        if(compactPlayback.playing())compactPlayback.pause();
        else if(compactPlayback.ready()){mediaLibrary->closeViewer();compactPlayback.play();}
        else if(!compactPlayback.active())loadCompact(compactPath,true);
        SetDlgItemTextW(compactWindow,CompactPlay,compactPlayback.playing()?compactLabel(L"暂停",L"Pause"):compactLabel(L"播放",L"Play"));
        return;
    case CompactStop:stopCompact();return;
    case CompactPrevious:case CompactNext:{
        updateCompactQueue();if(compactRows.empty())return;
        auto current=std::find(compactRows.begin(),compactRows.end(),compactPath);
        size_t at=current==compactRows.end()?0:size_t(current-compactRows.begin());
        if(current!=compactRows.end()){
            if(id==CompactNext)at=(at+1)%compactRows.size();
            else at=(at+compactRows.size()-1)%compactRows.size();
        }
        loadCompact(compactRows[at],true);return;}
    case CompactPreview:{
        const auto position=compactPlayback.position();
        if(compactPlayback.playing())compactPlayback.pause();
        else if(compactPlayback.active()&&!compactPlayback.ready())stopCompact();
        mediaLibrary->openCompactViewer(compactPath,position);return;}
    case CompactEdit:
        if(editorActive){returnToPlayer();return;}
        choosePage(2);
        if(!compactPath.empty()){
            const auto position=compactPlayback.position();
            if(compactPlayback.playing())compactPlayback.pause();
            else if(compactPlayback.active()&&!compactPlayback.ready())stopCompact();
            lr_editor::importAt(compactPath,double(position.value_or(0))/10000000.0);
        }
        return;
    case CompactMark:markDirect();return;
    }
    SendMessageW(window,WM_COMMAND,MAKEWPARAM(id,notice),0);
}

LRESULT CALLBACK compactProc(HWND h,UINT msg,WPARAM w,LPARAM l){
    try{
        if(h==compactWindow&&((msg==WM_ACTIVATE&&LOWORD(w)==WA_INACTIVE)||msg==WM_MOVE||
            msg==WM_SIZE||msg==WM_CLOSE||(msg==WM_SHOWWINDOW&&!w)))lr::hover::preview.hide();
        if(auto result=chromeMessage(h,msg,w,l))return *result;
        switch(msg){
        case WM_GETMINMAXINFO:
            if(h==compactWindow){
                if(editorActive){
                    reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize={620,604};
                    return 0;
                }
                reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize={
                    (foldAnimating||foldPage==FoldPage::Closed)?foldClosedWidth:std::max(foldClosedWidth,foldToWidth),
                    stackPlayerMinHeight+eqDockPixels};
                return 0;
            }
            break;
        case WM_SIZE:
            if(w!=SIZE_MINIMIZED)chromeLayout(h);
            if(h==compactWindow){
                const bool visible=w!=SIZE_MINIMIZED&&IsWindowVisible(h);
                if(visible!=stackStatsWasVisible){
                    stackStatsWasVisible=visible;
                    PostMessageW(window,WM_APP+3,0,0);
                }
                if(w!=SIZE_MINIMIZED){
                    layoutStack();
                    if(!foldAnimating&&w==SIZE_MAXIMIZED)
                        RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
                }
                return 0;
            }
            break;
        case WM_SHOWWINDOW:
            if(h==compactWindow){
                stackStatsWasVisible=w&&!IsIconic(h);
                PostMessageW(window,WM_APP+3,0,0);
            }
            break;
        case WM_PAINT:{
            PAINTSTRUCT paint{};HDC dc=BeginPaint(h,&paint);
            if(h==compactWindow)stackPaint(h,dc);
            else{RECT rect{};GetClientRect(h,&rect);FillRect(dc,&rect,compactBackground);}
            chromePaint(h,dc);EndPaint(h,&paint);return 0;}
        case WM_DRAWITEM:{
            const auto& draw=*reinterpret_cast<DRAWITEMSTRUCT*>(l);
            if(chromeDrawButton(draw)||stackDrawSelection(draw)||stackDrawButton(draw))return TRUE;
            break;}
        case WM_MEASUREITEM:{
            auto& item=*reinterpret_cast<MEASUREITEMSTRUCT*>(l);
            if(item.CtlType==ODT_LISTBOX||item.CtlType==ODT_COMBOBOX){item.itemHeight=20;return TRUE;}
            break;}
        case WM_NOTIFY:{
            auto& header=*reinterpret_cast<NMHDR*>(l);
            if(h==compactWindow&&header.code==NM_CUSTOMDRAW&&
                (header.idFrom==PlayerVolume||header.idFrom==CompactSeek||(header.idFrom>=StackEqFirst&&header.idFrom<StackEqFirst+10)))
                return stackDrawSlider(*reinterpret_cast<NMCUSTOMDRAW*>(l));
            break;}
        case WM_ERASEBKGND:{
            if(h==compactWindow)return 1;
            RECT rect{};GetClientRect(h,&rect);FillRect(reinterpret_cast<HDC>(w),&rect,compactBackground);return 1;}
        case WM_CTLCOLORSTATIC:case WM_CTLCOLORLISTBOX:case WM_CTLCOLOREDIT:{
            const auto dc=reinterpret_cast<HDC>(w);
            HWND control=reinterpret_cast<HWND>(l);
            const int id=GetDlgCtrlID(control);
            if(h==compactWindow&&(id==StackHardwareText||(id>=StackEqValue&&id<StackEqLabel+10))){
                const bool specs=id==StackHardwareText;
                COLORREF ink=stackText;
                if(id>=StackEqValue&&id<StackEqLabel){
                    const int gain=stackGains[id-StackEqValue];
                    ink=gain>0?stackAccent:gain<0?stackListText:RGB(168,186,199);
                }
                SetTextColor(dc,ink);SetBkColor(dc,specs?stackReadout:stackEqBay);
                return reinterpret_cast<LRESULT>(specs?compactReadout:compactEqBay);
            }
            if(h==compactWindow&&(id==PlayerLevel||id==PlayerHeading||id==PlayerKeys)){
                SetTextColor(dc,id==PlayerKeys?RGB(173,193,207):id==PlayerLevel&&(playerMuted||!playerVolume)?stackAccent:stackListText);
                SetBkColor(dc,stackFace);
                return reinterpret_cast<LRESULT>(compactSection);
            }
            if(h==compactWindow&&control==compactState){
                SetTextColor(dc,replayRequested?stackListText:RGB(174,192,204));SetBkColor(dc,stackFace);
                return reinterpret_cast<LRESULT>(compactSection);
            }
            const bool readout=control==compactTitle||control==compactClock||control==compactList||control==stackItem(StackDuration);
            SetTextColor(dc,control==compactTitle||control==compactList?stackListText:readout?stackAccent:stackText);
            if(h==compactWindow&&!readout){SetBkColor(dc,stackFace);return reinterpret_cast<LRESULT>(compactSection);}
            SetBkColor(dc,readout?stackReadout:stackFace);
            return reinterpret_cast<LRESULT>(readout?compactReadout:compactBackground);}
        case WM_CLOSE:
            if(h==compactWindow){
                ShowOwnedPopups(h,FALSE);
                if(compactPlayback.playing())compactPlayback.pause();
                else if(compactPlayback.active()&&!compactPlayback.ready())stopCompact();
                mediaLibrary->closeViewer();
            }
            ShowWindow(h,SW_HIDE);
            return 0;
        case WM_DROPFILES:{
            HDROP drop=reinterpret_cast<HDROP>(w);
            wchar_t file[32768]{};
            UINT n=DragQueryFileW(drop,0,file,UINT(std::size(file)));
            DragFinish(drop);
            if(!n||editorActive||h!=compactWindow)return 0;
            auto ext=std::filesystem::path(file).extension().wstring();
            for(auto type:{L".mp4",L".mkv",L".mov",L".avi",L".webm",L".ts",L".m4v"}){
                if(!_wcsicmp(type,ext.c_str())){loadCompact(file,true);return 0;}
            }
            notify(compactLabel(L"请拖入视频文件",L"Drop a video file here"));
            return 0;}
        case WM_MOVING:
            if(h==compactWindow&&!editorActive){keepFoldSpace(*reinterpret_cast<RECT*>(l));return TRUE;}
            break;
        case WM_EXITSIZEMOVE:
            if(h==compactWindow){
                if(!editorActive)saveCompactPosition(h,L"Stack");
                RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
            }
            return 0;
        case WM_VSCROLL:{
            const HWND slider=reinterpret_cast<HWND>(l);
            const int id=GetDlgCtrlID(slider);
            if(h==compactWindow&&id>=StackEqFirst&&id<StackEqFirst+10){
                const int gain=12-int(SendMessageW(slider,TBM_GETPOS,0,0));
                audioPanel->setEqualizerBand(size_t(id-StackEqFirst),gain,LOWORD(w)!=TB_THUMBTRACK);
                SendMessageW(stackItem(StackEqPreset),CB_SETCURSEL,0,0);
                stackEqStatus();
                return 0;
            }
            break;}
        case WM_HSCROLL:
            if(h==compactWindow&&reinterpret_cast<HWND>(l)==stackItem(PlayerVolume)){
                changePreviewLevel(int(SendMessageW(stackItem(PlayerVolume),TBM_GETPOS,0,0)),LOWORD(w)!=TB_THUMBTRACK);
                return 0;
            }
            if(reinterpret_cast<HWND>(l)==compactSeek&&compactPlayback.ready()){
                compactDragging=LOWORD(w)==TB_THUMBTRACK;
                const auto target=LONGLONG(double(compactPlayback.duration()-1)*SendMessageW(compactSeek,TBM_GETPOS,0,0)/10000);
                if(!compactDragging)compactPlayback.seek(target);
                compactTime(target);
            }
            return 0;
        case WM_TIMER:
            if(h==compactWindow&&w==editorSwitchTimer){tickEditorSwitch();return 0;}
            if(h==compactWindow&&w==eqDockTimer){tickStackEqDock();return 0;}
            if(h==compactWindow&&w==foldTimer){tickFold();return 0;}
            if(h==compactWindow&&w==compactTick){
                const auto update=compactPlayback.pump();
                static int lastPlaybackState=-1;
                const int state=compactPlayback.playing()?1:0;
                if(lastPlaybackState!=state||update==MediaPlayback::Update::Ready){
                    invalidateSeekCaption();lastPlaybackState=state;
                }
                if(update==MediaPlayback::Update::Ended){
                    if(playerRepeat&&!editorActive&&compactPlayback.playing()&&IsWindowVisible(h)&&compactPlayback.duration()>0){
                        compactPlayback.seek(0);
                        compactPlayback.play();
                    }else stopCompact();
                    return 0;
                }
                EnableWindow(compactSeek,compactPlayback.ready()&&compactPlayback.duration()>0);
                SetDlgItemTextW(compactWindow,CompactPlay,compactPlayback.playing()?compactLabel(L"暂停",L"Pause"):compactLabel(L"播放",L"Play"));
                if(!compactDragging){
                    if(auto at=compactPlayback.position()){
                        compactTime(*at);
                        if(compactPlayback.duration()>0){
                            const auto next=LPARAM(10000.0*std::clamp<LONGLONG>(*at,0,compactPlayback.duration())/compactPlayback.duration());
                            if(SendMessageW(compactSeek,TBM_GETPOS,0,0)!=next){
                                SendMessageW(compactSeek,TBM_SETPOS,TRUE,next);
                                InvalidateRect(compactSeek,nullptr,FALSE);
                            }
                        }
                    }
                }
                return 0;
            }
            break;
        case WM_COMMAND:compactClick(h,LOWORD(w),HIWORD(w));return 0;
        }
    }catch(const std::exception& e){
        if((msg==WM_TIMER&&w==compactTick)||(msg==WM_HSCROLL&&reinterpret_cast<HWND>(l)==compactSeek))stopCompact();
        logLine(e.what());
        MessageBoxW(h,wide(e.what()).c_str(),L"LiteReplay",MB_ICONERROR);
    }
    return DefWindowProcW(h,msg,w,l);
}

HWND compactPanel(const wchar_t* title,int width,int height,HWND owner){
    constexpr DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    HWND panel=CreateWindowExW(WS_EX_CONTROLPARENT,L"LiteReplayCompact231",title,style,
        owner?100:56,owner?225:72,width,height+chromeHeight,
        owner,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!panel)throw std::runtime_error("Cannot create LiteReplay player panel");
    makeChrome(panel);return panel;
}

void makeCompactShell(){
    compactBackground=CreateSolidBrush(stackFace);compactReadout=CreateSolidBrush(stackReadout);
    compactSection=CreateSolidBrush(stackFace);
    compactEqBay=CreateSolidBrush(stackEqBay);
    playerBody=lr_ui::makeFont(14,FW_NORMAL,L"Microsoft YaHei UI");
    playerHeading=lr_ui::makeFont(15,FW_BOLD,L"Microsoft YaHei UI");

    compactDigital=lr_ui::makeFont(14,FW_BOLD,L"Consolas");
    WNDCLASSW cls{};cls.lpfnWndProc=compactProc;cls.hInstance=GetModuleHandleW(nullptr);
    cls.lpszClassName=L"LiteReplayCompact231";cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hIcon=retroIcon;
    if(!RegisterClassW(&cls))throw std::runtime_error("Cannot register player");
    cls.lpszClassName=L"LiteReplayTool231";cls.lpfnWndProc=toolProc;
    if(!RegisterClassW(&cls))throw std::runtime_error("Cannot register tool windows");
    readPlayerOptions();
    makeStack();

    auto button=[](HWND panel,const wchar_t* label,int id,int x,int y,int w,int h){
        auto child=simple(panel,L"BUTTON",label,id,x,y+chromeHeight,w,h,WS_TABSTOP|BS_OWNERDRAW);
        SetWindowSubclass(child,chromeButtonProc,1,0);
        return child;
    };
    compactTools=compactPanel(compactLabel(L"LiteReplay · 功能总览",L"LiteReplay · Tools"),572,254,compactWindow);
    const OverviewAction actions[]={{801,"replay"},{RetroDesktop::DirectToggle,"direct.start"},
        {CompactSnapshot,"overview.screenshots"},{803,"library"},{802,"editor"},{804,"audio"},
        {805,"performance"},{806,"retro.control"},{1592,"game.library"},
        {RetroDesktop::GameHistory,"overview.sessions"},{DiskSpace,"overview.disk"},{RecoveryCommand,"recovery.open"},
        {ShowExtras,"overview.overlay"},{Open,"overview.folder"},{807,"retro.about"},
        {CompactMark,"direct.marker_key"}};
    for(size_t i=0;i<std::size(actions);++i){
        const auto& action=actions[i];
        const auto label=action.command==1592?compactLabel(L"游戏资料库",L"Game library"):
            action.command==CompactMark?compactLabel(L"添加录屏标记",L"Add recording marker"):tr(action.label);
        button(compactTools,label,action.command,14+int(i%3)*184,12+int(i/3)*39,176,32);
    }
    button(compactTools,compactLabel(L"切换到 Win98 桌面",L"Switch to Win98 desktop"),CompactMode,198,207,176,32);
    button(compactTools,compactLabel(L"退出 LiteReplay",L"Exit LiteReplay"),Exit,382,207,176,32);

    compactScreenshots=compactPanel(compactLabel(L"LiteReplay · 截图",L"LiteReplay · Screenshots"),390,107,compactWindow);
    button(compactScreenshots,tr("overview.full_shot"),RetroDesktop::QuickScreenshot,14,13,176,32);
    button(compactScreenshots,tr("overview.region_shot"),RetroDesktop::RegionScreenshot,200,13,176,32);
    button(compactScreenshots,tr("library"),803,14,58,176,32);
}

bool compactDialog(MSG& msg){
    if(!editorActive&&msg.message==WM_KEYDOWN&&compactWindow&&IsWindowVisible(compactWindow)&&
        (msg.hwnd==compactWindow||GetParent(msg.hwnd)==compactWindow)&&
        !(GetKeyState(VK_MENU)&0x8000)&&!(GetKeyState(VK_SHIFT)&0x8000)){
        const int id=GetDlgCtrlID(msg.hwnd);
        const bool mainControl=msg.hwnd==compactWindow||msg.hwnd==compactSurface||
            (id>=CompactPlay&&id<=CompactBrowse&&id!=CompactLoad)||id==PlayerVolume||id==PlayerMute||
            (id>=FoldMedia&&id<=FoldReplay)||id==FoldQuick||id==FoldKeys||id==StackEqToggle;
        if(mainControl){
            int command=0;
            if(GetKeyState(VK_CONTROL)&0x8000){if(msg.wParam=='O')command=CompactPick;}
            else switch(msg.wParam){
                case 'J':command=PlayerBackFive;break;
                case 'L':command=PlayerForwardFive;break;
                case 'K':command=CompactPlay;break;
                case 'M':command=PlayerMute;break;
            }
            if(command){
                if(!(msg.lParam&(1LL<<30))||command==PlayerBackFive||command==PlayerForwardFive)
                    PostMessageW(compactWindow,WM_COMMAND,command,0);
                return true;
            }
        }
    }
    if(editorActive&&msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE&&
        (msg.hwnd==compactWindow||IsChild(compactWindow,msg.hwnd))){
        PostMessageW(compactWindow,WM_COMMAND,EditorBack,0);return true;
    }
    for(auto panel:{compactWindow,compactTools,compactScreenshots}){
        if(panel&&IsWindowVisible(panel)&&IsDialogMessageW(panel,&msg))return true;
    }
    for(auto panel:toolWindows){
        if(panel&&IsWindowVisible(panel)&&IsDialogMessageW(panel,&msg))return true;
    }
    return false;
}

void localizeCompact(){
    if(!compactWindow)return;
    SetDlgItemTextW(pages[6],CompactMode,compactLabel(L"切换到播放器",L"Switch to player"));
    if(compactPath.empty())SetWindowTextW(compactTitle,compactLabel(L"尚未载入视频 · 选择文件",L"No video loaded · Browse"));
    SetDlgItemTextW(compactWindow,CompactPlay,compactPlayback.playing()?compactLabel(L"暂停",L"Pause"):compactLabel(L"播放",L"Play"));
    localizeStack();
    for(HWND panel:{compactWindow,compactTools,compactScreenshots}){
        SetDlgItemTextW(panel,chromeMinimize,compactLabel(L"最小化",L"Minimize"));
        SetDlgItemTextW(panel,chromeClose,compactLabel(L"关闭",L"Close"));
        chromeLayout(panel);
    }
    SetDlgItemTextW(compactWindow,CompactTools,compactLabel(L"功能",L"Tools"));
    SetDlgItemTextW(compactWindow,Save,tr("save"));
    SetDlgItemTextW(compactScreenshots,803,tr("library"));
    SetDlgItemTextW(compactScreenshots,RetroDesktop::QuickScreenshot,tr("overview.full_shot"));
    SetDlgItemTextW(compactScreenshots,RetroDesktop::RegionScreenshot,tr("overview.region_shot"));
    for(auto action:{OverviewAction{801,"replay"},{CompactSnapshot,"overview.screenshots"},
        {803,"library"},{802,"editor"},{804,"audio"},{805,"performance"},{806,"retro.control"},
        {RetroDesktop::GameHistory,"overview.sessions"},{DiskSpace,"overview.disk"},{RecoveryCommand,"recovery.open"},
        {ShowExtras,"overview.overlay"},{Open,"overview.folder"},{807,"retro.about"}})
        SetDlgItemTextW(compactTools,action.command,tr(action.label));
    SetDlgItemTextW(compactTools,1592,compactLabel(L"游戏资料库",L"Game library"));
    SetDlgItemTextW(compactTools,CompactMark,compactLabel(L"添加录屏标记",L"Add recording marker"));
    SetDlgItemTextW(compactTools,CompactMode,compactLabel(L"切换到 Win98 桌面",L"Switch to Win98 desktop"));
    SetDlgItemTextW(compactTools,Exit,compactLabel(L"退出 LiteReplay",L"Exit LiteReplay"));
    SetWindowTextW(compactTools,compactLabel(L"LiteReplay · 功能总览",L"LiteReplay · Tools"));
    SetWindowTextW(compactScreenshots,compactLabel(L"LiteReplay · 截图",L"LiteReplay · Screenshots"));
    for(int page=0;page<RetroDesktop::Count;++page)
        if(toolWindows[page])SetWindowTextW(toolWindows[page],tr(navKeys[page]));
}

void destroyCompact(){
    stopCompact();
    releaseFoldHost();
    for(int page=0;page<RetroDesktop::Count;++page)closeToolPage(page);
    if(compactWindow)DestroyWindow(compactWindow);
    compactWindow=compactTools=compactScreenshots=nullptr;
    compactTitle=compactClock=compactState=compactSeek=compactList=compactSurface=nullptr;
    if(compactBackground)DeleteObject(compactBackground);
    if(compactReadout)DeleteObject(compactReadout);
    if(compactSection)DeleteObject(compactSection);
    if(compactEqBay)DeleteObject(compactEqBay);
    for(auto face:{playerBody,playerHeading})if(face)DeleteObject(face);
    playerBody=playerHeading=nullptr;
    if(compactDigital)DeleteObject(compactDigital);
    compactBackground=compactReadout=compactSection=compactEqBay=nullptr;compactDigital=nullptr;
}
