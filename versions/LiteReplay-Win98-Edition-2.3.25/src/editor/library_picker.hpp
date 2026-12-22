// Included inside lr_editor after importVideos. The main application supplies a fresh
// catalog snapshot. Filtering or cancelling never changes the library or the project.
constexpr UINT_PTR libraryTimer=63;
std::function<std::vector<lr::MediaAsset>()> librarySource;
namespace picker {
struct Entry {
    std::wstring path,name,date,details;
};
std::vector<Entry> videos;
std::vector<size_t> matches;
std::map<size_t,lr::hover::Frame> pictures;
lr::hover::Worker thumbnails;
int pending=-1;
bool visible=false,resetting=false;

void summary(const std::wstring& message){
    SetWindowTextW(ui.at(LibrarySummary),message.c_str());
}
void selection(){
    int count=int(SendMessageW(ui.at(LibraryList),LB_GETSELCOUNT,0,0));
    EnableWindow(ui.at(LibraryAdd),count>0&&!busy);
    auto add=std::wstring(tr(L"加入工程",L"Add to project"));
    if(count>0)add+=L" ("+std::to_wstring(count)+L")";
    SetWindowTextW(ui.at(LibraryAdd),add.c_str());
    if(videos.empty())summary(tr(L"暂无录像，可用「导入视频」",L"No videos. Try Import."));
    else if(matches.empty())summary(tr(L"未找到匹配视频",L"No matching videos"));
    else if(count>1)summary(tr(L"将按列表顺序添加到时间轴末尾",L"Appends in list order"));
    else if(count==1){
        int index=-1;
        SendMessageW(ui.at(LibraryList),LB_GETSELITEMS,1,reinterpret_cast<LPARAM>(&index));
        if(index>=0&&size_t(index)<matches.size())summary(videos[matches[index]].path);
    }else summary(tr(L"双击加入 · Ctrl / Shift 多选",L"Double-click to add · Ctrl / Shift for more"));
}
bool contains(const std::wstring& text,const std::wstring& q){
    return q.empty()||FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,FIND_FROMSTART|NORM_IGNORECASE,
        text.c_str(),-1,q.c_str(),-1,nullptr,nullptr,nullptr,0)>=0;
}
void filter(){
    if(!visible||resetting)return;
    const auto query=value(LibrarySearch);
    HWND list=ui.at(LibraryList);
    SendMessageW(list,WM_SETREDRAW,FALSE,0);
    SendMessageW(list,LB_RESETCONTENT,0,0);
    matches.clear();
    for(size_t i=0;i<videos.size();++i){
        const auto& v=videos[i];
        if(!contains(v.path,query)&&!contains(v.date,query))continue;
        if(SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(v.name.c_str()))<0)break;
        matches.push_back(i);
    }
    SendMessageW(list,WM_SETREDRAW,TRUE,0);
    InvalidateRect(list,nullptr,TRUE);
    const auto text=std::wstring(tr(L"素材库  /  ",L"Library  /  "))+std::to_wstring(matches.size())+tr(L" 个视频",L" videos");
    SetWindowTextW(ui.at(LibraryHeader),text.c_str());
    selection();
}
void reload(){
    auto assets=librarySource?librarySource():std::vector<lr::MediaAsset>{};
    std::sort(assets.begin(),assets.end(),[](const auto& a,const auto& b){
        if(a.date!=b.date)return a.date>b.date;
        if(a.stamp!=b.stamp)return a.stamp>b.stamp;
        return a.id>b.id;
    });
    thumbnails.cancel();pending=-1;pictures.clear();videos.clear();
    for(const auto& asset:assets){
        if(asset.type!="mp4"&&asset.type!="mkv"&&asset.type!="mov")continue;
        const auto path=wide(asset.path);
        wchar_t size[48]{};
        if(asset.bytes<1048576)swprintf_s(size,L"%llu KiB",asset.bytes/1024);
        else swprintf_s(size,L"%.1f MiB",double(asset.bytes)/1048576);
        auto date=wide(asset.date);
        videos.push_back({path,std::filesystem::path(path).filename().wstring(),date,date+L"   "+size});
    }
    filter();
}
void localize(){
    SetWindowTextW(ui.at(LibraryButton),tr(L"素材库",L"Library"));
    SetWindowTextW(ui.at(LibraryRefresh),tr(L"刷新",L"Refresh"));
    SetWindowTextW(ui.at(LibrarySearchLabel),tr(L"搜索",L"Search"));
    SetWindowTextW(ui.at(LibraryBack),tr(L"返回",L"Back"));
    SendMessageW(ui.at(LibrarySearch),EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(
        tr(L"搜索文件名、日期或目录",L"Search name, date or folder")));
    if(visible)filter();
}
void close(bool focus=true){
    if(!visible)return;
    KillTimer(mainWindow,libraryTimer);thumbnails.cancel();pending=-1;
    visible=false;layout();
    videos.clear();matches.clear();pictures.clear();
    SendMessageW(ui.at(LibraryList),LB_RESETCONTENT,0,0);
    if(focus)SetFocus(ui.at(LibraryButton));
}
void open(){
    if(visible){close();return;}
    if(busy)return;
    resetting=true;SetWindowTextW(ui.at(LibrarySearch),L"");resetting=false;
    visible=true;layout();reload();
    SetTimer(mainWindow,libraryTimer,75,nullptr);
    SetFocus(ui.at(LibrarySearch));
}
void addSelection(){
    if(!visible||busy)return;
    HWND list=ui.at(LibraryList);
    int count=int(SendMessageW(list,LB_GETSELCOUNT,0,0));
    if(count<=0){summary(tr(L"请先选择视频",L"Select a video first"));return;}
    if(project.clips.size()+size_t(count)>256){
        summary(tr(L"工程最多包含 256 个片段",L"A project can have up to 256 clips"));return;
    }
    std::vector<int> selected(count);
    if(SendMessageW(list,LB_GETSELITEMS,count,reinterpret_cast<LPARAM>(selected.data()))!=count)return;
    std::vector<std::filesystem::path> paths;
    for(int row:selected){
        if(row<0||size_t(row)>=matches.size())return;
        const auto& entry=videos[matches[row]];
        std::error_code ec;
        if(!std::filesystem::is_regular_file(entry.path,ec)){
            summary(std::wstring(tr(L"文件丢失或不可读 · ",L"File missing or unreadable · "))+entry.name);
            return;
        }
        paths.emplace_back(entry.path);
    }
    // Empty paths would invoke the legacy file dialog. This entry point never does so.
    if(paths.empty())return;
    showingExport=false;
    close(false);
    importVideos(std::move(paths));
    SetFocus(ui.at(20));
}
void position(int left,int top,int width,int bottom){
    for(int id=LibrarySearch;id<=LibrarySearchLabel;++id)ShowWindow(ui.at(id),visible?SW_SHOWNA:SW_HIDE);
    lr_ui::active(ui.at(LibraryButton),visible);
    if(!visible)return;
    auto move=[&](int id,int x,int y,int w,int h){MoveWindow(ui.at(id),left+x,y,w,h,TRUE);};
    const int back=std::min(96,width/3);
    move(LibraryHeader,0,top,width-76,24);
    move(LibraryRefresh,width-72,top,72,24);
    const int searchLabel=english?58:40;
    move(LibrarySearchLabel,0,top+29,searchLabel,26);
    move(LibrarySearch,searchLabel,top+29,width-searchLabel,26);
    move(LibraryList,0,top+60,width,std::max(1,bottom-top-118));
    move(LibrarySummary,0,bottom-56,width,23);
    move(LibraryBack,0,bottom-30,back,28);
    move(LibraryAdd,back+5,bottom-30,width-back-5,28);
}

// Only decode visible rows, one at a time. Keep memory bounded while scrolling a large library.
constexpr int rowHeight=56;
void pump(){
    if(!visible)return;
    HWND list=ui.at(LibraryList);
    if(pending>=0){
        auto result=thumbnails.take();
        if(!result)return;
        pictures[size_t(pending)]=std::move(result->picture);
        pending=-1;InvalidateRect(list,nullptr,FALSE);
    }
    if(matches.empty()||!IsWindowVisible(list))return;
    RECT bounds{};GetClientRect(list,&bounds);
    int first=std::clamp(int(SendMessageW(list,LB_GETTOPINDEX,0,0)),0,int(matches.size()));
    int last=std::min(int(matches.size()),first+int(bounds.bottom)/rowHeight+2);
    if(pictures.size()>size_t(std::max(20,last-first+4))){
        for(auto it=pictures.begin();it!=pictures.end();){
            if(std::find(matches.begin()+first,matches.begin()+last,it->first)==matches.begin()+last)it=pictures.erase(it);
            else ++it;
        }
    }
    for(int i=first;i<last;++i){
        auto index=matches[i];
        if(pictures.count(index))continue;
        try{
            thumbnails.submit(videos[index].path,5000000);
            pending=int(index);
        }catch(...){
            // Thumbnail failure must not prevent choosing files.
            pictures.try_emplace(index);
        }
        break;
    }
}
void draw(const DRAWITEMSTRUCT& item){
    if(item.itemID>=matches.size())return;
    const auto index=matches[item.itemID];
    if(index>=videos.size())return;
    auto& entry=videos[index];
    HDC dc=item.hDC;int state=SaveDC(dc);
    RECT r=item.rcItem;
    bool selected=(item.itemState&ODS_SELECTED)!=0;
    const auto mint=RGB(112,229,206);
    lr_ui::fill(dc,r,selected?RGB(28,75,80):RGB(14,24,34));
    lr_ui::fill(dc,{r.left,r.bottom-1,r.right,r.bottom},RGB(47,65,78));
    if(selected)lr_ui::fill(dc,{r.left,r.top,r.left+3,r.bottom-1},mint);
    RECT frame{r.left+7,r.top+6,r.left+83,r.bottom-7};
    lr_ui::fill(dc,frame,RGB(5,11,16));
    auto found=pictures.find(index);
    if(found!=pictures.end()&&found->second)found->second->draw(dc,frame);
    else{
        for(int i=0;i<9;++i)lr_ui::fill(dc,{frame.left+34+i,frame.top+15+i*2/3,
            frame.left+35+i,frame.top+28-i*2/3},RGB(105,139,158));
    }
    SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,selected?mint:RGB(230,239,246));
    RECT file{frame.right+8,r.top+4,r.right-6,r.top+27};
    DrawTextW(dc,entry.name.c_str(),-1,&file,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    RECT info{file.left,r.top+27,file.right,r.bottom-3};
    SelectObject(dc,lr_ui::small);SetTextColor(dc,RGB(162,193,206));
    DrawTextW(dc,entry.details.c_str(),-1,&info,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    if(item.itemState&ODS_FOCUS){InflateRect(&r,-2,-2);DrawFocusRect(dc,&r);}
    RestoreDC(dc,state);
}
}