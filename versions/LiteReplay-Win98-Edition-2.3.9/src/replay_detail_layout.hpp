struct ReplayFieldPosition { HWND control;RECT bounds;bool visible; };
std::vector<ReplayFieldPosition> originalReplayFields;
int originalReplayScrollX=0,originalReplayScrollY=0,detailReplayScrollY=0;
const struct {int id;const char* key;const wchar_t* zh;const wchar_t* en;} replayShortLabels[]={
    {Encoder,"replay.009",L"编码格式",L"Codec"},
    {Bitrate,"replay.010",L"码率（Mbps）",L"Bitrate (Mbps)"},
    {Monitor,"replay.011",L"屏幕编号",L"Display index"},
    {Memory,"replay.012",L"缓存上限（MiB）",L"Buffer limit (MiB)"}
};

void beginReplayDetails(HWND body){
    originalReplayScrollX=scrollX[1];originalReplayScrollY=scrollPos[1];
    for(HWND child=GetWindow(body,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        if(std::find(replayDetailHeadings.begin(),replayDetailHeadings.end(),child)!=replayDetailHeadings.end())continue;
        RECT rect{};GetWindowRect(child,&rect);
        MapWindowPoints(nullptr,body,reinterpret_cast<POINT*>(&rect),2);
        originalReplayFields.push_back({child,rect,(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)!=0});
        ShowWindow(child,SW_HIDE);
    }
    scrollX[1]=0;scrollPos[1]=detailReplayScrollY;
    for(auto& heading:replayDetailHeadings)
        if(!heading)heading=simple(body,L"STATIC",L"",0,0,0,1,1,SS_CENTERIMAGE);
}

void endReplayDetails(){
    if(originalReplayFields.empty())return;
    detailReplayScrollY=scrollPos[1];
    scrollX[1]=originalReplayScrollX;scrollPos[1]=originalReplayScrollY;
    for(HWND heading:replayDetailHeadings)ShowWindow(heading,SW_HIDE);
    for(const auto& label:replayShortLabels)SetWindowTextW(replayDetailLabels.at(label.id),tr(label.key));
    SetWindowTextW(controls.at(AllowCpu),tr("compat.fallback"));
    for(const auto& prior:originalReplayFields){
        const auto& r=prior.bounds;
        MoveWindow(prior.control,r.left,r.top,r.right-r.left,r.bottom-r.top,FALSE);
        ShowWindow(prior.control,prior.visible?SW_SHOWNA:SW_HIDE);
    }
    originalReplayFields.clear();
}

void arrangeReplayDetails(HWND body){
    for(const auto& label:replayShortLabels)
        SetWindowTextW(replayDetailLabels.at(label.id),compactLabel(label.zh,label.en));
    SetWindowTextW(controls.at(AllowCpu),compactLabel(L"允许 CPU 备用编码",L"Allow CPU encoding fallback"));
    ShowScrollBar(body,SB_HORZ,FALSE);ShowScrollBar(body,SB_VERT,TRUE);
    RECT client{};GetClientRect(body,&client);
    constexpr int inset=10,gap=8;
    const int width=std::max(1,int(client.right)-inset*2);
    std::vector<std::pair<HWND,RECT>> layout;
    const auto place=[&](HWND h,int x,int y,int w,int height){
        layout.push_back({h,{x,y,x+w,y+height}});
    };
    int y=5;
    const auto heading=[&](size_t index,const wchar_t* text){
        HWND h=replayDetailHeadings[index];
        SetWindowTextW(h,text);
        place(h,inset,y,width,23);y+=27;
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
    field(Folder);
    pair(Prefix,Hotkey);
    add(Startup,inset,y,width,25);y+=33;
    add(Open,inset,y,width,27);y+=36;
    add(Status,inset,y,width,55);y+=58;
    SCROLLINFO scroll{sizeof(scroll),SIF_RANGE|SIF_PAGE|SIF_POS,0,y-1,
        UINT(std::max(1L,client.bottom)),scrollPos[1]};
    SetScrollInfo(body,SB_VERT,&scroll,TRUE);
    scrollPos[1]=GetScrollPos(body,SB_VERT);
    for(const auto& [h,r]:layout){
        MoveWindow(h,r.left,r.top-scrollPos[1],r.right-r.left,r.bottom-r.top,TRUE);
        if(!(GetWindowLongPtrW(h,GWL_STYLE)&WS_VISIBLE))ShowWindow(h,SW_SHOWNA);
    }
}
