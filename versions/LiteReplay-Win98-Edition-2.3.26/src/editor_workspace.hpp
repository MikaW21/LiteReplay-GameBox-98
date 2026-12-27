constexpr UINT_PTR editorSwitchTimer=56;
constexpr int EditorBack=2281;
bool editorOpening=false;
double editorStart=0;
ULONGLONG editorTransitionAt=0;
WINDOWPLACEMENT playerPlacement{sizeof(WINDOWPLACEMENT)};
std::vector<HWND> playerControls;

void layoutStack();
void tickStackEqDock(bool immediate);
void tickFold();

void clipEditor(){
    HWND body=pages[2];
    if(editorReveal>=1){
        SetWindowRgn(body,nullptr,TRUE);
        return;
    }
    RECT frame{};GetWindowRect(body,&frame);
    const int height=int(std::lround((frame.bottom-frame.top)*editorReveal));
    HRGN region=CreateRectRgn(0,0,frame.right-frame.left,height);
    if(region&&!SetWindowRgn(body,region,TRUE))DeleteObject(region);
}

void layoutEditorWorkspace(const RECT& area){
    const int top=chromeHeight+7;
    stackSections={};
    stackSections[6]={8,top,area.right-8,area.bottom-8};
    MoveWindow(stackItem(EditorBack),area.right-135,top+2,119,22,TRUE);
    layoutFoldHost(2,{12,top+29,area.right-12,area.bottom-12});
    clipEditor();
    InvalidateRect(compactWindow,nullptr,FALSE);
}

void finishEditorReturn(){
    KillTimer(compactWindow,editorSwitchTimer);
    ShowWindow(stackItem(EditorBack),SW_HIDE);
    releaseFoldHost();
    SetWindowRgn(pages[2],nullptr,FALSE);
    editorActive=false;
    editorReveal=0;
    SetWindowPlacement(compactWindow,&playerPlacement);
    for(auto child:playerControls)ShowWindow(child,SW_SHOWNA);
    playerControls.clear();
    layoutStack();
    SetFocus(stackItem(CompactEdit));
    RedrawWindow(compactWindow,nullptr,nullptr,RDW_ALLCHILDREN|RDW_INVALIDATE|RDW_ERASE);
}

void tickEditorSwitch(bool immediate=false){
    const double t=immediate?1.0:std::min(1.0,(GetTickCount64()-editorTransitionAt)/260.0);
    const double target=editorOpening?1.0:0.0;
    editorReveal=editorStart+(target-editorStart)*t*t*(3-2*t);
    if(t>=1){
        KillTimer(compactWindow,editorSwitchTimer);
        if(!editorOpening){finishEditorReturn();return;}
    }
    clipEditor();
    InvalidateRect(compactWindow,nullptr,FALSE);
}

void animateEditor(bool opening){
    editorOpening=opening;
    editorStart=editorReveal;
    editorTransitionAt=GetTickCount64();
    tickEditorSwitch(!playerAnimationsEnabled()||!SetTimer(compactWindow,editorSwitchTimer,15,nullptr));
}

void enterEditorWorkspace(){
    if(editorActive){
        if(!editorOpening)animateEditor(true);
        return;
    }
    if(foldAnimating){foldStarted-=420;tickFold();}
    KillTimer(compactWindow,eqDockTimer);
    tickStackEqDock(true);
    if(compactPlayback.playing())compactPlayback.pause();
    else if(compactPlayback.active()&&!compactPlayback.ready())stopCompact();
    GetWindowPlacement(compactWindow,&playerPlacement);
    setPageVisible(2,true);
    releaseFoldHost();
    // Clip before reparenting so the full editor never flashes over the player.
    editorReveal=0;
    clipEditor();
    for(HWND h=GetWindow(compactWindow,GW_CHILD);h;h=GetWindow(h,GW_HWNDNEXT)){
        const int id=GetDlgCtrlID(h);
        if(id>=chromeMinimize&&id<=chromeClose)continue;
        if(GetWindowLongPtrW(h,GWL_STYLE)&WS_VISIBLE)playerControls.push_back(h);
    }
    for(HWND h:playerControls)ShowWindow(h,SW_HIDE);
    editorActive=true;
    editorOpening=true;
    ShowWindow(stackItem(EditorBack),SW_SHOWNA);
    MONITORINFO monitor{sizeof(monitor)};
    if(!IsZoomed(compactWindow)&&GetMonitorInfoW(MonitorFromWindow(compactWindow,MONITOR_DEFAULTTONEAREST),&monitor)){
        const RECT work=monitor.rcWork;
        RECT frame{};GetWindowRect(compactWindow,&frame);
        const int width=std::min<int>(work.right-work.left,std::max<int>(900,frame.right-frame.left));
        const int height=std::min<int>(work.bottom-work.top,std::max<int>(680,frame.bottom-frame.top));
        SetWindowPos(compactWindow,nullptr,std::clamp<LONG>(frame.left,work.left,work.right-width),
            std::clamp<LONG>(frame.top,work.top,work.bottom-height),width,height,SWP_NOZORDER|SWP_NOACTIVATE);
    }
    layoutStack();
    SetFocus(stackItem(EditorBack));
    RedrawWindow(compactWindow,nullptr,nullptr,RDW_ERASE|RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
    animateEditor(true);
}

void returnToPlayer(){
    if(!editorActive||!editorOpening)return;
    if(lr_editor::current>=0&&size_t(lr_editor::current)<lr_editor::project.clips.size()&&compactPlayback.ready()){
        const auto& clip=lr_editor::project.clips[size_t(lr_editor::current)];
        const auto source=std::filesystem::path(wide(clip.path)).lexically_normal();
        if(_wcsicmp(source.c_str(),compactPath.lexically_normal().c_str())==0){
            const auto at=compactPlayback.seek(LONGLONG(lr_editor::previewTime*10000000));
            compactTime(at);
            if(compactPlayback.duration()>0)
                SendMessageW(compactSeek,TBM_SETPOS,TRUE,LPARAM(10000.0*at/compactPlayback.duration()));
        }
    }
    if(lr_editor::player)lr_editor::player->Pause();
    animateEditor(false);
}
