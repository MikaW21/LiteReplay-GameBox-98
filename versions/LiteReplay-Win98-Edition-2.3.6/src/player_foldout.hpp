int foldClosedWidth=600;
int foldFromWidth=0,foldToWidth=0;
ULONGLONG foldStarted=0;
double foldProgress=1.0;

int initialFoldWidth(int workWidth){
    foldClosedWidth=std::min(workWidth,std::clamp(workWidth-400,445,600));
    return foldClosedWidth;
}

void layoutStack(){
    if(!compactSurface)return;
    RECT area{};GetClientRect(compactWindow,&area);
    const int base=std::min(foldClosedWidth,int(area.right));
    const int top=chromeHeight+7,bottom=std::max(top+300,int(area.bottom)-8);
    const int left=19,right=base-112,controlsY=bottom-122;
    const auto place=[](HWND child,int x,int y,int w,int h){
        if(!child)return;
        RECT existing{};GetWindowRect(child,&existing);
        MapWindowPoints(nullptr,compactWindow,reinterpret_cast<POINT*>(&existing),2);
        if(existing.left!=x||existing.top!=y||existing.right-x!=w||existing.bottom-y!=h)
            MoveWindow(child,x,y,w,h,TRUE);
    };
    const auto item=[&](int id,int x,int y,int w,int h){place(stackItem(id),x,y,w,h);};
    const auto visible=[](int id,bool show){
        if(HWND child=stackItem(id);child&&bool(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)!=show)
            ShowWindow(child,show?SW_SHOWNA:SW_HIDE);
    };
    stackSections={};
    stackSections[0]={8,top,right+8,bottom};
    stackVideoBorder={left-2,top+30,right+2,controlsY-6};
    place(compactSurface,left,top+32,right-left,controlsY-top-40);
    place(compactTitle,left,controlsY,right-left-220,23);
    place(compactClock,right-216,controlsY,216,23);
    place(compactSeek,left,controlsY+25,right-left,18);
    const int transport[]={CompactPrevious,CompactPlay,CompactStop,CompactNext,CompactPick,CompactPreview,CompactEdit,CompactTools};
    for(size_t i=0;i<std::size(transport);++i){
        const int segment=int(i%4),start=left+(right-left)*segment/4;
        item(transport[i],start,controlsY+46+int(i/4)*24,left+(right-left)*(segment+1)/4-start-3,22);
    }
    place(compactState,left,controlsY+96,right-left-190,20);
    item(Toggle,right-189,controlsY+94,91,23);
    item(Save,right-94,controlsY+94,94,23);
    for(int i=0;i<4;++i){
        item(FoldMedia+i,base-94,top+3+i*36,84,30);
        InvalidateRect(stackItem(FoldMedia+i),nullptr,FALSE);
    }

    const int hinge=base+1,end=std::min(int(area.right)-8,base+475);
    const bool ready=!foldAnimating&&end-hinge>=245;
    const bool eq=ready&&foldPage==FoldPage::Equalizer, media=ready&&foldPage==FoldPage::Media;
    const bool monitor=ready&&foldPage==FoldPage::Monitor, replay=ready&&foldPage==FoldPage::Replay;
    for(int id:{StackEqPreset,StackEqApply,StackEqBypass,StackEqDevice,StackEqStatus})visible(id,eq);
    for(int i=0;i<10;++i){
        visible(StackEqFirst+i,eq);visible(StackEqValue+i,eq);visible(StackEqLabel+i,eq);
    }
    for(int id:{CompactLoad,803,CompactQueue})visible(id,media);
    for(int id:{StackDuration,StackSize,StackFps,StackFormat,StackCaptureApply,801,
        StackDurationLabel,StackSizeLabel,StackFpsLabel,StackFormatLabel})visible(id,replay);
    visible(StackStats,monitor);visible(StackHardware,monitor);
    visible(StackHardwareText,monitor&&!stackShowStats);
    const int a=hinge+11,b=end-11,span=b-a;
    foldLeaf={};
    if(foldAnimating&&end>hinge+2){
        const int projected=std::max(2,int((end-hinge)*foldProgress));
        foldLeaf={hinge,top,hinge+projected,bottom};
    }
    if(eq){
        stackSections[1]={hinge,top,end,bottom};
        const int segment=span/4;
        item(StackEqPreset,a,top+32,segment-3,150);
        item(StackEqApply,a+segment,top+31,segment-3,26);
        item(StackEqBypass,a+segment*2,top+31,segment-3,26);
        item(StackEqDevice,a+segment*3,top+31,span-segment*3,26);
        stackEqGraph={a,top+66,b,top+111};
        item(StackEqStatus,a,top+244,span,22);
        const int group[]={0,3,7,10};
        for(int i=0;i<3;++i)stackEqGroups[size_t(i)]={a+span*group[i]/10,top+120,a+span*group[i+1]/10-1,top+238};
        for(int i=0;i<10;++i){
            const int start=a+span*i/10,next=a+span*(i+1)/10;
            item(StackEqValue+i,start,top+124,next-start,18);
            item(StackEqFirst+i,(start+next)/2-12,top+144,24,66);
            item(StackEqLabel+i,start,top+215,next-start,18);
        }
    }else if(media){
        stackSections[2]={hinge,top,end,bottom};
        place(compactList,a,top+32,span,bottom-top-74);
        item(803,a,bottom-34,span/2-3,26);
        item(CompactQueue,a+span/2,bottom-34,span-span/2,26);
    }else if(replay){
        stackSections[3]={hinge,top,end,bottom};
        const int labels[]={StackDurationLabel,StackSizeLabel,StackFpsLabel,StackFormatLabel};
        const int inputs[]={StackDuration,StackSize,StackFps,StackFormat};
        for(int i=0;i<4;++i){
            const int y=top+33+i*39;
            item(labels[i],a,y+4,75,23);item(inputs[i],a+80,y,span-80,i?155:26);
        }
        item(StackCaptureApply,a,top+201,span/2-3,29);
        item(801,a+span/2,top+201,span-span/2,29);
    }else if(monitor){
        stackSections[4]={hinge,top,end,bottom};
        stackSidebar={a-2,top+30,b+2,bottom-10};
        item(StackStats,a+5,top+36,span/2-8,26);
        item(StackHardware,a+span/2+1,top+36,span-span/2-6,26);
        stackStatsArea={a+6,top+69,b-6,bottom-19};
        item(StackHardwareText,stackStatsArea.left,stackStatsArea.top,
            stackStatsArea.right-stackStatsArea.left,stackStatsArea.bottom-stackStatsArea.top);
    }
    InvalidateRect(compactWindow,nullptr,FALSE);
}

void tickFold(){
    const double fraction=std::min(1.0,double(GetTickCount64()-foldStarted)/180.0);
    const double eased=std::sin(fraction*1.5707963267948966);
    foldProgress=foldPage==FoldPage::Closed?1.0-eased:eased;
    if(fraction>=1.0){foldAnimating=false;KillTimer(compactWindow,foldTimer);}
    if(!IsZoomed(compactWindow)){
        RECT frame{};GetWindowRect(compactWindow,&frame);
        const int width=foldFromWidth+int((foldToWidth-foldFromWidth)*eased);
        if(frame.right-frame.left!=width)
            SetWindowPos(compactWindow,nullptr,0,0,width,frame.bottom-frame.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    layoutStack();
}

void toggleFold(FoldPage selected){
    if(selected==FoldPage::Closed&&foldPage==FoldPage::Closed)return;
    foldPage=selected==foldPage?FoldPage::Closed:selected;
    RECT frame{};GetWindowRect(compactWindow,&frame);
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(compactWindow,MONITOR_DEFAULTTONEAREST),&monitor);
    const RECT work=monitor.rcWork;
    foldFromWidth=frame.right-frame.left;
    foldToWidth=foldPage==FoldPage::Closed?foldClosedWidth:
        std::min(foldClosedWidth+483,int(work.right-work.left));
    if(!IsZoomed(compactWindow)&&frame.left+foldToWidth>work.right)
        SetWindowPos(compactWindow,nullptr,std::max(int(work.left),int(work.right)-foldToWidth),
            frame.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    BOOL animate=TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animate,0);
    foldStarted=GetTickCount64();
    foldAnimating=animate&&SetTimer(compactWindow,foldTimer,15,nullptr)!=0;
    if(!foldAnimating)foldStarted-=180;
    tickFold();
    refresh();
}
