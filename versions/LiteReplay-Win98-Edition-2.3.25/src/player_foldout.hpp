#include "replay_detail_layout.hpp"

int foldClosedWidth=600;
int foldFromWidth=0,foldToWidth=0;
ULONGLONG foldStarted=0;
double foldProgress=1.0;
FoldPage foldOutgoing=FoldPage::Closed;
int foldEmbeddedPage=-1;

bool focusFoldHost(int page){
    if(page!=foldEmbeddedPage)return false;
    SetFocus(pages[page]);
    return true;
}

int foldWidth(FoldPage page){
    switch(page){
    case FoldPage::Keys:return 385;
    case FoldPage::Quick:return 320;
    case FoldPage::Media:return 300;
    case FoldPage::Equalizer:return 450;
    case FoldPage::Monitor:return 370;
    case FoldPage::Replay:return 405;
    default:return 0;
    }
}

void keepFoldSpace(RECT& frame){
    MONITORINFO monitor{sizeof(monitor)};
    if(!GetMonitorInfoW(MonitorFromRect(&frame,MONITOR_DEFAULTTONEAREST),&monitor))return;
    const int width=frame.right-frame.left;
    const int maxLeft=std::max(int(monitor.rcWork.left),
        int(monitor.rcWork.right)-std::max(width,foldClosedWidth+310));
    if(frame.left>maxLeft)OffsetRect(&frame,maxLeft-frame.left,0);
    const int expandedHeight=frame.bottom-frame.top+stackEqDockHeight-eqDockPixels;
    const int maxTop=std::max(int(monitor.rcWork.top),int(monitor.rcWork.bottom)-expandedHeight);
    if(frame.top>maxTop)OffsetRect(&frame,0,maxTop-frame.top);
}

void reserveFoldSpace(HWND h){
    RECT frame{};GetWindowRect(h,&frame);auto next=frame;keepFoldSpace(next);
    if(next.left!=frame.left||next.top!=frame.top)
        SetWindowPos(h,nullptr,next.left,next.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
}

void releaseFoldHost(){
    if(foldEmbeddedPage<0)return;
    const int page=std::exchange(foldEmbeddedPage,-1);
    if(page==2){RemovePropW(pages[2],L"LiteReplayEditorDock");lr_editor::docked=false;lr_editor::hide();}
    if(page==4&&audioPanel)audioPanel->hide();
    if(page==1)endReplayDetails();
    auto body=pages[page];
    SetParent(body,desktop.frame(page));
    desktop.attach(page,body);
}

void layoutFoldHost(int page,const RECT& bounds){
    if(page!=foldEmbeddedPage){
        releaseFoldHost();
        if(page<0)return;
        closeToolPage(page);
        desktop.attach(page,nullptr);
        SetParent(pages[page],compactWindow);
        foldEmbeddedPage=page;
        ShowWindow(pages[page],SW_SHOWNA);
        if(page==2){SetPropW(pages[2],L"LiteReplayEditorDock",reinterpret_cast<HANDLE>(1));lr_editor::docked=true;setPageVisible(2,true);}
        if(page==1)beginReplayDetails(pages[page]);
        if(page==4)audioPanel->show(pages[4],-scrollX[4],-scrollPos[4]);
    }
    if(page<0)return;
    const int width=bounds.right-bounds.left,height=bounds.bottom-bounds.top;
    MoveWindow(pages[page],bounds.left,bounds.top,width,height,TRUE);
    if(page==1)arrangeReplayDetails(pages[page]);
    else layoutPage(page,width,height);
}

#include "editor_workspace.hpp"

int initialFoldWidth(int workWidth){
    foldClosedWidth=std::min(workWidth,std::clamp(workWidth-400,445,600));
    return foldClosedWidth;
}

void layoutStack(){
    if(!compactSurface)return;
    RECT area{};GetClientRect(compactWindow,&area);
    // Reserve a stable editing column on wide screens even while switching pages.
    if(editorActive){layoutEditorWorkspace(area);return;}
    const int wideBase=IsZoomed(compactWindow)?std::max(int(area.right)-809,int(area.right)*9/20):int(area.right)-809;
    const int base=std::min(int(area.right),std::max(foldClosedWidth,wideBase));
    const int top=chromeHeight+7,bottom=std::max(top+300,int(area.bottom)-8);
    const int dockHeight=IsZoomed(compactWindow)?stackEqDockHeight:eqDockPixels;
    const int left=19,right=base-112,playerBottom=bottom-dockHeight,controlsY=playerBottom-148;
    const auto place=[](HWND child,int x,int y,int w,int h){
        if(!child)return;
        RECT existing{};GetWindowRect(child,&existing);
        MapWindowPoints(nullptr,compactWindow,reinterpret_cast<POINT*>(&existing),2);
        if(existing.left!=x||existing.top!=y||existing.right-x!=w||existing.bottom-y!=h){
            MoveWindow(child,x,y,w,h,TRUE);
            // A resized child can retain pixels from its previous client area.
            if(existing.right-existing.left!=w||existing.bottom-existing.top!=h)
                InvalidateRect(child,nullptr,TRUE);
        }
    };
    const auto item=[&](int id,int x,int y,int w,int h){place(stackItem(id),x,y,w,h);};
    const auto visible=[](int id,bool show){
        if(HWND child=stackItem(id);child&&bool(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)!=show)
            ShowWindow(child,show?SW_SHOWNA:SW_HIDE);
    };
    stackSections={};
    stackSections[0]={8,top,right+8,playerBottom};
    const int dockBottom=playerBottom+eqDockPixels;
    if(eqDockPixels>5)stackSections[5]={8,playerBottom+5,right+8,dockBottom};
    stackVideoBorder={left-2,top+30,right+2,controlsY-6};
    place(compactSurface,left,top+32,right-left,controlsY-top-40);
    place(compactTitle,left,controlsY,right-left-238,26);
    place(compactClock,right-232,controlsY,232,26);
    place(compactSeek,left,controlsY+28,right-left,20);
    const int row=controlsY+50;
    const int volumeWidth=std::clamp((right-left)*42/100,139,260);
    const int controlsEnd=right-volumeWidth-8;
    const int unit=(controlsEnd-left-12)/5;
    item(CompactPrevious,left,row,unit,28);
    item(CompactPlay,left+unit+4,row,controlsEnd-left-3*unit-12,28);
    item(CompactStop,controlsEnd-2*unit-4,row,unit,28);
    item(CompactNext,controlsEnd-unit,row,unit,28);
    item(PlayerMute,right-volumeWidth,row,32,28);
    item(PlayerVolume,right-volumeWidth+34,row+3,volumeWidth-72,22);
    item(PlayerLevel,right-38,row+2,38,24);
    const int commands[]={CompactPick,CompactPreview,CompactEdit,CompactTools};
    for(int i=0;i<4;++i){
        const int start=left+(right-left+4)*i/4;
        item(commands[i],start,controlsY+81,left+(right-left+4)*(i+1)/4-start-4,28);
    }
    const int bottomButton=std::clamp((right-left)/5,77,94);
    const int toggleX=right-2*bottomButton-4;
    const int eqToggleX=toggleX-bottomButton-4;
    place(compactState,left,controlsY+116,std::max(1,eqToggleX-left-6),22);
    item(StackEqToggle,eqToggleX,controlsY+114,bottomButton,27);
    item(Toggle,toggleX,controlsY+114,bottomButton,27);
    item(Save,right-bottomButton,controlsY+114,bottomButton,27);
    const int eqTop=playerBottom+5,eqWidth=right-left;
    for(int i=0;i<10;++i){
        const int start=left+eqWidth*i/10,next=left+eqWidth*(i+1)/10;
        if(eqDockPixels>0){
            item(StackEqValue+i,start,eqTop+29,next-start,17);
            item(StackEqFirst+i,(start+next)/2-12,eqTop+47,24,55);
            item(StackEqLabel+i,start,eqTop+103,next-start,18);
        }
        visible(StackEqValue+i,eqDockPixels>=51);
        visible(StackEqFirst+i,eqDockPixels>53&&(!IsZoomed(compactWindow)||eqDockPixels>=107));
        visible(StackEqLabel+i,eqDockPixels>=126);
    }
    if(eqDockPixels>0){
        item(StackEqA,right-172,eqTop+2,35,20);
        item(StackEqB,right-134,eqTop+2,35,20);
        item(StackEqApply,right-94,eqTop+2,94,20);
        const int group[]={0,3,7,10};
        for(int i=0;i<3;++i)stackEqGroups[size_t(i)]={left+eqWidth*group[i]/10,eqTop+27,
            left+eqWidth*group[i+1]/10-1,dockBottom-6};
    }
    for(int id:{StackEqA,StackEqB,StackEqApply})visible(id,eqDockPixels>=27);
    const int tabs[]={FoldMedia,FoldEq,FoldMonitor,FoldReplay,FoldKeys,FoldQuick};
    const int railHeight=std::min(600,playerBottom-top);
    for(int i=0;i<6;++i){
        const int y=top+railHeight*i/6;
        const int next=top+railHeight*(i+1)/6;
        item(tabs[i],base-97,y,88,next-y-(i==5?0:5));
        InvalidateRect(stackItem(tabs[i]),nullptr,FALSE);
    }
    const int hinge=base+1;
    const int end=std::min(int(area.right)-8,base+foldWidth(foldAnimating?foldFace:foldPage));
    const bool ready=!foldAnimating&&end-hinge>=245;
    const bool eq=ready&&foldPage==FoldPage::Equalizer, media=ready&&foldPage==FoldPage::Media;
    const bool monitor=ready&&foldPage==FoldPage::Monitor, replay=ready&&foldPage==FoldPage::Replay;
    for(int id:{StackEqPreset,StackEqBypass,StackEqDevice,StackEqStatus,FoldEqMore})visible(id,eq);
    for(int id:{CompactLoad,803,CompactQueue})visible(id,media);
    for(int id:{StackDuration,StackSize,StackFps,StackFormat,StackCaptureApply,FoldReplayMore,
        StackDurationLabel,StackSizeLabel,StackFpsLabel,StackFormatLabel})visible(id,replay);
    visible(StackStats,monitor);visible(StackHardware,monitor);
    visible(StackHardwareText,monitor&&!stackShowStats);
    visible(FoldReplayCommit,replay&&foldReplayExpanded);
    const int a=hinge+11,b=end-11,span=b-a;
    const bool keys=ready&&foldPage==FoldPage::Keys;
    const bool quick=ready&&foldPage==FoldPage::Quick;
    for(int id:quickActions)visible(id,quick);
    for(int id:playerOptions)visible(id,quick);
    for(int id:{PlayerKeys,PlayerHeading})visible(id,quick);
    for(int id:{KeyHint,KeyFixed,KeySave,KeyReset})visible(id,keys);
    for(int i=0;i<5;++i){
        visible(KeyField+i,keys);
        visible(KeyLabel+i,keys);
    }
    const auto pageBottom=[&](FoldPage page){
        if(page==FoldPage::Equalizer)return foldEqExpanded?bottom:std::min(bottom,top+179);
        if(page==FoldPage::Replay)return foldReplayExpanded?bottom:std::min(bottom,top+145);
        if(page==FoldPage::Keys)return std::min(bottom,top+332);
        if(page==FoldPage::Quick)return std::min(bottom,top+322);
        if(page==FoldPage::Monitor)return std::min(bottom,top+187);
        return bottom;
    };
    foldLeaf={};
    if(foldAnimating&&end>hinge+2){
        const int projected=std::min(end-hinge,std::max(3,int(foldWidth(foldFace)*foldProgress)));
        const int lower=pageBottom(foldFace);
        foldForeshorten=int((lower-top)*0.23*std::sqrt(std::max(0.0,1.0-foldProgress*foldProgress)));
        foldLeaf={hinge,top,hinge+projected,lower};
    }
    int embedded=-1;RECT embeddedBounds{};
    if(keys){
        const int lower=pageBottom(FoldPage::Keys);
        stackSections[7]={hinge,top,end,lower};
        item(KeyHint,a,top+29,span,22);
        const int labelWidth=std::min(127,span*2/5);
        for(int i=0;i<5;++i){
            const int y=top+56+i*35;
            item(KeyLabel+i,a,y,labelWidth,27);
            item(KeyField+i,a+labelWidth,y,span-labelWidth,27);
        }
        item(KeyFixed,a,top+238,span,46);
        item(KeyReset,a,lower-39,span/2-3,29);
        item(KeySave,a+span/2+3,lower-39,span-span/2-3,29);
    }else if(quick){
        stackSections[8]={hinge,top,end,pageBottom(FoldPage::Quick)};
        for(int i=0;i<6;++i)item(quickActions[i],a+i%2*(span/2+3),top+33+i/2*38,span/2-3,32);
        item(PlayerHeading,a,top+151,span,23);
        for(int i=0;i<3;++i)item(playerOptions[i],a,top+180+i*35,span,35);
        item(PlayerKeys,a,top+289,span,23);
    }else if(eq){
        stackSections[1]={hinge,top,end,pageBottom(FoldPage::Equalizer)};
        const int segment=span/3;
        item(StackEqPreset,a,top+32,segment-3,150);
        item(StackEqBypass,a+segment,top+31,segment-3,26);
        item(StackEqDevice,a+segment*2,top+31,span-segment*2,26);
        stackEqGraph={a,top+66,b,top+111};
        item(StackEqStatus,a,top+117,span,22);
        item(FoldEqMore,a,top+146,span,25);
        if(foldEqExpanded){embedded=4;embeddedBounds={a,top+176,b,bottom-7};}
    }else if(media){
        stackSections[2]={hinge,top,end,bottom};
        place(compactList,a,top+32,span,bottom-top-74);
        item(803,a,bottom-34,span/2-3,26);
        item(CompactQueue,a+span/2,bottom-34,span-span/2,26);
    }else if(replay){
        stackSections[3]={hinge,top,end,pageBottom(FoldPage::Replay)};
        const int labels[]={StackDurationLabel,StackSizeLabel,StackFpsLabel,StackFormatLabel};
        const int inputs[]={StackDuration,StackSize,StackFps,StackFormat};
        const int half=span/2;
        for(int i=0;i<4;++i){
            const int x=a+(i%2)*half,y=top+33+(i/2)*33;
            item(labels[i],x,y+4,57,23);item(inputs[i],x+58,y,half-62,i?155:26);
        }
        item(StackCaptureApply,a,top+106,half-3,27);
        item(FoldReplayMore,a+half,top+106,span-half,27);
        if(foldReplayExpanded){
            item(FoldReplayCommit,a,bottom-33,span,25);
            embedded=1;embeddedBounds={a,top+141,b,bottom-40};
        }
    }else if(monitor){
        stackSections[4]={hinge,top,end,pageBottom(FoldPage::Monitor)};
        stackSidebar={a-2,top+30,b+2,top+178};
        item(StackStats,a+5,top+36,span/2-8,26);
        item(StackHardware,a+span/2+1,top+36,span-span/2-6,26);
        stackStatsArea={a+6,top+69,b-6,top+169};
        item(StackHardwareText,stackStatsArea.left,stackStatsArea.top,
            stackStatsArea.right-stackStatsArea.left,stackStatsArea.bottom-stackStatsArea.top);
    }
    layoutFoldHost(embedded,embeddedBounds);
    InvalidateRect(compactWindow,nullptr,FALSE);
}

void tickStackEqDock(bool immediate=false){
    const int target=stackEqDockOpen?stackEqDockHeight:0;
    const double duration=std::max(80.0,240.0*std::abs(target-eqDockStartPixels)/stackEqDockHeight);
    const double t=immediate?1.0:std::min(1.0,(GetTickCount64()-eqDockStarted)/duration);
    const int next=eqDockStartPixels+int(std::lround((target-eqDockStartPixels)*t*t*(3-2*t)));
    if(t>=1)KillTimer(compactWindow,eqDockTimer);
    const int delta=next-eqDockPixels;
    if(!delta)return;
    eqDockPixels=next;
    if(IsZoomed(compactWindow)||IsIconic(compactWindow)){
        WINDOWPLACEMENT placement{sizeof(placement)};
        if(GetWindowPlacement(compactWindow,&placement)){
            placement.rcNormalPosition.bottom+=delta;
            SetWindowPlacement(compactWindow,&placement);
        }
    }else{
        RECT frame{};GetWindowRect(compactWindow,&frame);
        SetWindowPos(compactWindow,nullptr,0,0,frame.right-frame.left,frame.bottom-frame.top+delta,
            SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    layoutStack();
}

void toggleStackEqDock(){
    stackEqDockOpen=!stackEqDockOpen;
    labelStackEqToggle();
    eqDockStartPixels=eqDockPixels;
    eqDockStarted=GetTickCount64();
    tickStackEqDock(!playerAnimationsEnabled()||!SetTimer(compactWindow,eqDockTimer,15,nullptr));
}

void tickFold(){
    const bool two=foldOutgoing!=FoldPage::Closed&&foldPage!=FoldPage::Closed;
    const double fraction=std::min(1.0,double(GetTickCount64()-foldStarted)/(two?420.0:240.0));
    const bool opening=foldPage!=FoldPage::Closed&&(!two||fraction>=0.5);
    const double phase=two?(opening?fraction*2-1:fraction*2):fraction;
    const double smooth=phase*phase*(3-2*phase);
    const double angle=(opening?1-smooth:smooth)*1.5707963267948966;
    foldFace=opening?foldPage:foldOutgoing;
    foldProgress=std::cos(angle);
    if(fraction>=1.0){foldAnimating=false;KillTimer(compactWindow,foldTimer);}
    if(!IsZoomed(compactWindow)){
        RECT frame{};GetWindowRect(compactWindow,&frame);
        const int width=foldClosedWidth+int((opening?foldToWidth-foldClosedWidth:
            foldFromWidth-foldClosedWidth)*foldProgress);
        if(frame.right-frame.left!=width)
            SetWindowPos(compactWindow,nullptr,0,0,width,frame.bottom-frame.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    layoutStack();
}

void toggleFold(FoldPage selected){
    if(selected==FoldPage::Closed&&foldPage==FoldPage::Closed)return;
    foldOutgoing=foldPage;
    foldPage=selected==foldPage?FoldPage::Closed:selected;
    RECT frame{};GetWindowRect(compactWindow,&frame);
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(compactWindow,MONITOR_DEFAULTTONEAREST),&monitor);
    const RECT work=monitor.rcWork;
    foldFromWidth=frame.right-frame.left;
    foldToWidth=foldPage==FoldPage::Closed?foldClosedWidth:
        std::max(foldClosedWidth,std::min(foldClosedWidth+foldWidth(foldPage)+9,int(work.right-frame.left)));
    foldStarted=GetTickCount64();
    foldAnimating=playerAnimationsEnabled()&&SetTimer(compactWindow,foldTimer,15,nullptr)!=0;
    if(!foldAnimating)foldStarted-=420;
    tickFold();
    refresh();
}
