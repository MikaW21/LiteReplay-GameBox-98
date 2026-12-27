#include "replay_detail_theme.hpp"

struct ReplayFieldPosition { HWND control;RECT bounds;bool visible;LONG_PTR exStyle;WPARAM priorFont;DWORD margins; };
std::vector<ReplayFieldPosition> originalReplayFields;
int originalReplayScrollX=0,originalReplayScrollY=0,detailReplayScrollY=0;
const struct {int id;const char* key;const wchar_t* zh;const wchar_t* en;} replayShortLabels[]={
    {Encoder,"replay.009",L"编码格式",L"Codec"},
    {Bitrate,"replay.010",L"码率（Mbps）",L"Bitrate (Mbps)"},
    {Monitor,"replay.011",L"屏幕编号",L"Display index"},
    {Memory,"replay.012",L"缓存上限（MiB）",L"Buffer limit (MiB)"},
    {SystemDevice,"audio.device.system",L"播放设备",L"Playback device"},
    {MicDevice,"audio.device.mic",L"输入设备",L"Input device"},
    {Folder,"replay.017",L"保存目录",L"Save folder"}
};

void beginReplayDetails(HWND body){
    originalReplayScrollX=scrollX[1];originalReplayScrollY=scrollPos[1];
    for(HWND child=GetWindow(body,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        if(child==replayDetailRail||child==replayDetailBrowse||child==replayDetailEstimate||
            std::find(replayDetailHeadings.begin(),replayDetailHeadings.end(),child)!=replayDetailHeadings.end())continue;
        RECT rect{};GetWindowRect(child,&rect);
        MapWindowPoints(nullptr,body,reinterpret_cast<POINT*>(&rect),2);
        wchar_t type[32]{};GetClassNameW(child,type,32);
        const bool edit=_wcsicmp(type,L"EDIT")==0;
        originalReplayFields.push_back({child,rect,(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)!=0,
            GetWindowLongPtrW(child,GWL_EXSTYLE),WPARAM(SendMessageW(child,WM_GETFONT,0,0)),
            edit?DWORD(SendMessageW(child,EM_GETMARGINS,0,0)):DWORD(-1)});
        ShowWindow(child,SW_HIDE);
        if(edit||_wcsicmp(type,L"STATIC")==0)SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(playerBody),FALSE);
        if(edit)SendMessageW(child,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(6,6));
        if(GetWindowLongPtrW(child,GWL_STYLE)&WS_TABSTOP)
            SetWindowSubclass(child,replayDetailFocusProc,replaySkinId,0);
    }
    scrollX[1]=0;scrollPos[1]=detailReplayScrollY;
    for(size_t i=0;i<replayDetailHeadings.size();++i){
        auto& heading=replayDetailHeadings[i];
        if(!heading){
            heading=simple(body,L"STATIC",L"",0,0,0,1,1,SS_CENTERIMAGE);
            SetWindowSubclass(heading,replayInfoProc,replaySkinId,i+1);
        }
    }
    if(!replayDetailEstimate){
        replayDetailEstimate=simple(body,L"STATIC",L"",ReplayVideoEstimate,0,0,1,1,SS_CENTERIMAGE);
        SetWindowSubclass(replayDetailEstimate,replayInfoProc,replaySkinId,0);
    }
    if(!replayDetailBrowse){
        replayDetailBrowse=simple(body,L"BUTTON",L"",ReplayBrowseFolder,0,0,1,1,WS_TABSTOP);
        SetWindowSubclass(replayDetailBrowse,replaySkinProc,replaySkinId,DWORD_PTR(ReplaySkin::Button));
        SetWindowSubclass(replayDetailBrowse,replayDetailFocusProc,replaySkinId,0);
    }
    SetWindowSubclass(stackItem(StackDuration),replayDetailFocusProc,replaySkinId,0);
    if(!replayDetailRail){
        replayDetailRail=simple(body,L"STATIC",L"",2240,0,0,1,1,SS_NOTIFY|WS_TABSTOP);
        SetWindowSubclass(replayDetailRail,replayRailProc,replaySkinId,0);
    }
    for(int id:{Backend,Encoder,SystemDevice,MicDevice}){
        const auto combo=controls.at(id);
        SetWindowSubclass(combo,replaySkinProc,replaySkinId,DWORD_PTR(ReplaySkin::Combo));
        themeReplayPopup(combo,true);
    }
    for(int id:{AllowCpu,System,Mic,Separate,Startup})
        SetWindowSubclass(controls.at(id),replaySkinProc,replaySkinId,DWORD_PTR(ReplaySkin::Check));
    for(int id:{RefreshDevices,ApplyVolumes,Open})
        SetWindowSubclass(controls.at(id),replaySkinProc,replaySkinId,DWORD_PTR(ReplaySkin::Button));
    SetWindowSubclass(controls.at(Hotkey),replaySkinProc,replaySkinId,DWORD_PTR(ReplaySkin::Hotkey));
    for(int id:{Bitrate,Monitor,Memory,SystemVolume,MicVolume,Folder,Prefix,Hotkey}){
        HWND h=controls.at(id);
        SetWindowLongPtrW(h,GWL_EXSTYLE,GetWindowLongPtrW(h,GWL_EXSTYLE)&~WS_EX_CLIENTEDGE);
        SetWindowPos(h,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
    }
    replayDetailsActive=true;
}

void endReplayDetails(){
    if(originalReplayFields.empty())return;
    replayDetailsActive=false;
    RemoveWindowSubclass(stackItem(StackDuration),replayDetailFocusProc,replaySkinId);
    ShowWindow(replayDetailEstimate,SW_HIDE);
    ShowWindow(replayDetailBrowse,SW_HIDE);
    if(GetCapture()==replayDetailRail)ReleaseCapture();
    ShowWindow(replayDetailRail,SW_HIDE);
    replayDetailPlacements.clear();
    detailReplayScrollY=scrollPos[1];
    scrollX[1]=originalReplayScrollX;scrollPos[1]=originalReplayScrollY;
    for(HWND heading:replayDetailHeadings)ShowWindow(heading,SW_HIDE);
    for(const auto& label:replayShortLabels)SetWindowTextW(replayDetailLabels.at(label.id),tr(label.key));
    SetWindowTextW(controls.at(System),tr("replay.014"));
    SetWindowTextW(controls.at(Mic),tr("replay.015"));
    SetWindowTextW(controls.at(AllowCpu),tr("compat.fallback"));
    for(const auto& prior:originalReplayFields){
        RemoveWindowSubclass(prior.control,replayDetailFocusProc,replaySkinId);
        if(prior.margins!=DWORD(-1)){
            SendMessageW(prior.control,WM_SETFONT,prior.priorFont,FALSE);
            SendMessageW(prior.control,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,prior.margins);
        }else if(WPARAM(SendMessageW(prior.control,WM_GETFONT,0,0))!=prior.priorFont)
            SendMessageW(prior.control,WM_SETFONT,prior.priorFont,FALSE);
        if(RemoveWindowSubclass(prior.control,replaySkinProc,replaySkinId))themeReplayPopup(prior.control,false);
        if(GetWindowLongPtrW(prior.control,GWL_EXSTYLE)!=prior.exStyle){
            SetWindowLongPtrW(prior.control,GWL_EXSTYLE,prior.exStyle);
            SetWindowPos(prior.control,nullptr,0,0,0,0,
                SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
        }
        const auto& r=prior.bounds;
        MoveWindow(prior.control,r.left,r.top,r.right-r.left,r.bottom-r.top,FALSE);
        ShowWindow(prior.control,prior.visible?SW_SHOWNA:SW_HIDE);
    }
    originalReplayFields.clear();
}

void arrangeReplayDetails(HWND body){
    for(const auto& label:replayShortLabels)
        SetWindowTextW(replayDetailLabels.at(label.id),compactLabel(label.zh,label.en));
    SetWindowTextW(controls.at(System),compactLabel(L"录制系统声音",L"Record system audio"));
    SetWindowTextW(controls.at(Mic),compactLabel(L"录制麦克风",L"Record microphone"));
    SetWindowTextW(controls.at(AllowCpu),compactLabel(L"允许 CPU 备用编码",L"Allow CPU encoding fallback"));
    SetWindowTextW(replayDetailBrowse,compactLabel(L"浏览…",L"Browse…"));
    refreshReplayEstimate();
    ShowScrollBar(body,SB_BOTH,FALSE);
    RECT client{};GetClientRect(body,&client);
    constexpr int inset=10,gap=8;
    const int width=std::max(1,int(client.right)-inset*2-16);
    std::vector<std::pair<HWND,RECT>> layout;
    const auto place=[&](HWND h,int x,int y,int w,int height){
        layout.push_back({h,{x,y,x+w,y+height}});
    };
    int y=5;
    const auto heading=[&](size_t index,const wchar_t* text){
        HWND h=replayDetailHeadings[index];
        SetWindowTextW(h,text);
        place(h,inset,y,width,26);y+=31;
    };
    const auto add=[&](int id,int x,int top,int w,int h){place(controls.at(id),x,top,w,h);};
    const auto field=[&](int id,int height=26){
        place(replayDetailLabels.at(id),inset,y,width,21);
        add(id,inset,y+22,width,height);y+=55;
    };
    const auto pair=[&](int first,int second,int firstHeight=26,int secondHeight=26){
        const int half=(width-gap)/2;
        place(replayDetailLabels.at(first),inset,y,half,21);
        place(replayDetailLabels.at(second),inset+half+gap,y,width-half-gap,21);
        add(first,inset,y+22,half,firstHeight);
        add(second,inset+half+gap,y+22,width-half-gap,secondHeight);
        y+=55;
    };
    heading(0,compactLabel(L"编码与采集",L"Encoding and capture"));
    field(Backend,180);
    pair(Encoder,Bitrate,140);
    pair(Monitor,Memory);
    place(replayDetailEstimate,inset,y,width,27);y+=31;
    add(AllowCpu,inset,y,width,24);y+=31;

    heading(1,compactLabel(L"录制音频 · 音量 %",L"Recording audio · Volume %"));
    const auto audio=[&](int enabled,int volume,int device){
        add(enabled,inset,y,width-68,24);
        add(volume,inset+width-67,y,67,25);
        y+=31;
        field(device,160);
    };
    audio(System,SystemVolume,SystemDevice);
    audio(Mic,MicVolume,MicDevice);
    add(Separate,inset,y,width,24);y+=30;
    add(RefreshDevices,inset,y,(width-gap)/2,28);
    add(ApplyVolumes,inset+(width+gap)/2,y,(width-gap)/2,28);y+=38;

    heading(2,compactLabel(L"保存与快捷键",L"Save location and shortcut"));
    place(replayDetailLabels.at(Folder),inset,y,width,21);
    const int picker=std::min(78,width/3);
    add(Folder,inset,y+22,std::max(1,width-picker-gap),26);
    place(replayDetailBrowse,inset+width-picker,y+22,picker,26);y+=55;
    pair(Prefix,Hotkey);
    add(Startup,inset,y,width,25);y+=33;
    add(Open,inset,y,width,27);y+=36;
    add(Status,inset,y,width,55);y+=58;
    replayDetailExtent=std::max(1,int(client.bottom));
    replayDetailMax=std::max(0,y-replayDetailExtent);
    replayDetailPlacements=std::move(layout);
    MoveWindow(replayDetailRail,std::max(0,int(client.right)-16),2,15,std::max(1,replayDetailExtent-4),TRUE);
    ShowWindow(replayDetailRail,replayDetailMax>0?SW_SHOWNA:SW_HIDE);
    scrollReplayDetails(scrollPos[1]);
    for(const auto& [h,r]:replayDetailPlacements){
        if(!(GetWindowLongPtrW(h,GWL_STYLE)&WS_VISIBLE))ShowWindow(h,SW_SHOWNA);
    }
    InvalidateRect(body,nullptr,TRUE);
}
