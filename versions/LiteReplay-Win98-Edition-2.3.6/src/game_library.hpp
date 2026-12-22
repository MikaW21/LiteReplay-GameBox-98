// Included in the shell translation unit to reuse its recording configuration and device catalog.
namespace games {
struct Card {
    int id=0;
    std::wstring name,categories,launcher,process,last;
    Config recording;
    int replays=0;
};
std::vector<Card> cards;
int active=0,session=0,sortColumn=0;
bool descending=false;
HWND view{};
std::filesystem::path directory(){return settings.parent_path()/L"GameBox98";}
Card* find(int id){for(auto& c:cards)if(c.id==id)return &c;return nullptr;}
void write(const Card& c){
    auto dir=directory();std::filesystem::create_directories(dir);
    auto file=dir/(std::to_wstring(c.id)+L".game");auto temp=file;temp+=L".tmp";
    std::ofstream out(temp,std::ios::binary|std::ios::trunc);
    auto& r=c.recording;
    for(auto& s:{c.name,c.categories,c.launcher,c.process,c.last,r.systemDeviceId,r.micDeviceId})out<<std::quoted(utf8(s))<<'\n';
    out<<r.seconds<<' '<<r.width<<' '<<r.fps<<' '<<r.mbps<<' '<<r.systemAudio<<' '<<r.microphone<<' '<<c.replays;
    out.close();if(!out||!MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Cannot save game profile");
}
void load(){
    if(!std::filesystem::exists(directory()))return;
    for(auto& e:std::filesystem::directory_iterator(directory())){
        if(e.path().extension()!=L".game")continue;
        Card c;c.recording=config;auto& r=c.recording;
        std::ifstream in(e.path(),std::ios::binary);
        for(auto p:{&c.name,&c.categories,&c.launcher,&c.process,&c.last,&r.systemDeviceId,&r.micDeviceId}){
            std::string s;in>>std::quoted(s);*p=wide(s);
        }
        if(!(in>>r.seconds>>r.width>>r.fps>>r.mbps>>r.systemAudio>>r.microphone>>c.replays))continue;
        c.id=_wtoi(e.path().stem().c_str());if(c.id>0)cards.push_back(c);
    }
}
Config effective(){
    Config next=config;if(auto* c=find(active)){
        auto& r=c->recording;next.seconds=r.seconds;next.width=r.width;next.height=resolutions[resolutionIndex(r.width)].height;
        next.fps=r.fps;next.mbps=r.mbps;next.systemAudio=r.systemAudio;next.microphone=r.microphone;
        next.systemDeviceId=r.systemDeviceId;next.micDeviceId=r.micDeviceId;
        next.folder=(std::filesystem::path(next.folder)/L"GameBox98"/std::to_wstring(c->id)).wstring();
    }return next;
}
std::vector<std::wstring> groups(std::wstring text){
    std::replace(text.begin(),text.end(),L'；',L';');std::wistringstream input(text);std::vector<std::wstring> out;
    for(std::wstring s;std::getline(input,s,L';');){auto a=s.find_first_not_of(L" \t");if(a!=s.npos)out.push_back(s.substr(a,s.find_last_not_of(L" \t")-a+1));}return out;
}
int selected(){
    auto list=GetDlgItem(view,15);LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=ListView_GetNextItem(list,-1,LVNI_SELECTED);
    return item.iItem>=0&&ListView_GetItem(list,&item)?int(item.lParam):0;
}
#include "game_activity.hpp"
Context replayBufferContext;
void start(){
    engine->start(effective());
    session=active;
    replayBufferContext=current();
}
void selectReplayGame(){
    auto game=current();
    if(game.game==replayBufferContext.game&&game.visit==replayBufferContext.visit)return;
    engine->configureReplay(effective());
    replayBufferContext=game;
}

std::wstring recognition(const Card& c);
bool detectionLimited=false;
void render(bool categories=false){
    if(!view)return;
    HWND list=GetDlgItem(view,15),box=GetDlgItem(view,14);
    int filter=int(SendMessageW(box,LB_GETCURSEL,0,0));std::wstring group;
    if(filter>=2){auto n=SendMessageW(box,LB_GETTEXTLEN,filter,0);group.resize(n+1);SendMessageW(box,LB_GETTEXT,filter,(LPARAM)group.data());group.resize(n);}
    if(categories){
        SendMessageW(box,LB_RESETCONTENT,0,0);
        for(auto s:{L"全部游戏",L"最近游玩"})SendMessageW(box,LB_ADDSTRING,0,(LPARAM)s);
        std::set<std::wstring> names;for(auto& c:cards)for(auto& s:groups(c.categories))names.insert(s);
        for(auto& s:names)SendMessageW(box,LB_ADDSTRING,0,(LPARAM)s.c_str());
        if(filter>=2)filter=int(SendMessageW(box,LB_FINDSTRINGEXACT,-1,(LPARAM)group.c_str()));
        filter=std::max(filter,0);SendMessageW(box,LB_SETCURSEL,filter,0);
    }
    int keep=selected();ListView_DeleteAllItems(list);
    std::vector<Card*> rows;for(auto& c:cards){auto tags=groups(c.categories);
        if(filter==1&&c.last.empty())continue;
        if(filter>=2&&std::find(tags.begin(),tags.end(),group)==tags.end())continue;
        rows.push_back(&c);}
    std::sort(rows.begin(),rows.end(),[](Card* a,Card* b){
        int n=0;switch(sortColumn){case 0:n=lstrcmpiW(a->name.c_str(),b->name.c_str());break;
        case 1:n=lstrcmpiW(a->categories.c_str(),b->categories.c_str());break;
        case 2:n=(a->id==active)-(b->id==active);break;case 3:n=a->last.compare(b->last);break;
        case 4:n=a->replays-b->replays;break;}return n?(descending?n>0:n<0):a->id<b->id;});
    for(auto c:rows){LVITEMW item{};item.mask=LVIF_TEXT|LVIF_PARAM;item.iItem=ListView_GetItemCount(list);item.pszText=c->name.data();item.lParam=c->id;
        int i=ListView_InsertItem(list,&item),j=1;for(auto s:{c->categories,recognition(*c),c->last,std::to_wstring(c->replays)}){ListView_SetItemText(list,i,j,s.data());++j;}
        if(c->id==keep)ListView_SetItemState(list,i,LVIS_SELECTED,LVIS_SELECTED);}
    auto section=filter==0?std::wstring(L"全部游戏"):filter==1?std::wstring(L"最近游玩"):group;
    SetDlgItemTextW(view,25,(L" 游戏资料库  \\  "+section).c_str());
    SetDlgItemTextW(view,26,(L" "+std::to_wstring(rows.size())+L" 个游戏").c_str());
    auto c=find(active);auto label=c?(L"当前游戏："+c->name):(std::wstring(L"未识别游戏 · 全局录制设置"));if(manualGame==0)label=L"自动识别已暂停 · 全局录制设置";
    if(detectionLimited&&manualGame<0)label+=L" · 部分进程不可读取";
    SetDlgItemTextW(view,16,label.c_str());
}
std::wstring recognition(const Card& card){
    if(active==card.id)return manualGame>=0?L"手动指定":L"已识别";
    std::error_code ec;
    auto& path=card.process.empty()?card.launcher:card.process;
    return std::filesystem::is_regular_file(path,ec)?L"未匹配":L"路径不可用";
}
Context replayContext,shotContext,exportContext;
void recordMedia(const std::wstring& path,MediaKind kind,Context context){
    try{associate(path,{context,kind});}catch(const std::exception& e){logLine(e.what());SetDlgItemTextW(view,16,L"无法保存素材关联，请检查活动索引");}
    if(mediaLibrary)mediaLibrary->addSaved(path);
}
void savedReplay(const std::wstring& path){
    auto context=replayContext;
    if(!context.game)context=classify(path).context;
    recordMedia(path,MediaKind::Replay,context);
    if(auto card=find(context.game)){++card->replays;try{write(*card);}catch(const std::exception& e){logLine(e.what());}}
    render();event(context.game,L"回放已保存",EventCue::Replay);
}

bool restarting=false,profileDirty=false;
void scan(bool updateRecording=true){
    int match=0,rank=0;DWORD foreground=0;GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
    bool complete=true,restrictedCurrent=false,restricted=false;
    if(manualGame<0&&!cards.empty())for(auto& p:ProcessTarget::list(&complete)){
        for(auto& c:cards)for(auto target:{&c.process,&c.launcher}){
            if(target->empty()||lstrcmpiW(std::filesystem::path(*target).filename().c_str(),p.name.c_str()))continue;
            HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,p.pid);
            if(!h){if(GetLastError()==ERROR_ACCESS_DENIED){restricted=true;restrictedCurrent|=c.id==active;}continue;}
            wchar_t path[32768];DWORD size=32768;bool ok=QueryFullProcessImageNameW(h,0,path,&size);CloseHandle(h);
            int score=1+(target==&c.process?4:0)+(foreground==p.pid?2:0)+(active==c.id?1:0);
            if(ok&&!lstrcmpiW(path,target->c_str())&&score>rank){rank=score;match=c.id;}
        }}
    bool previousLimited=detectionLimited;
    detectionLimited=!complete||restricted;
    if(!complete||(!match&&restrictedCurrent))match=active;
    if(manualGame>=0)match=manualGame;
    if(match!=active){
        auto previous=active;
        try{trackGame(match);}
        catch(const std::exception& e){
            logLine(e.what());active=match;currentVisit=0;
            event(match,L"游戏已识别，会话记录写入失败",EventCue::Warning);
        }
        if(auto c=find(active)){c->last=dateText(now()).substr(0,16);try{write(*c);}catch(const std::exception& e){logLine(e.what());}}
        render();
        if(active)event(active,manualGame>=0?L"已手动指定当前游戏":L"已识别当前游戏",EventCue::Detected);
        else if(previous)event(0,L"游戏会话已结束");
    }else if(detectionLimited!=previousLimited)render();
    if(updateRecording)syncGameReplay();
    if(engine&&replayRequested&&directPending)selectReplayGame();
    if(replayRequested&&!directPending&&engine&&engine->running()&&!captureStopping&&!restarting&&(session!=active||profileDirty)&&!engine->saving()){engine->stop();restarting=true;}
    if(restarting&&replayRequested&&!directPending&&engine&&!engine->running()){restarting=false;profileDirty=false;start();event(active,L"录制配置已切换",EventCue::Profile);}
}

Card draft;
std::wstring field(HWND h,int id){int n=GetWindowTextLengthW(GetDlgItem(h,id));std::wstring v(n+1,0);GetDlgItemTextW(h,id,v.data(),n+1);v.resize(n);return v;}
void page(HWND h){int tab=TabCtrl_GetCurSel(GetDlgItem(h,20));for(int i=30;i<=61;++i)ShowWindow(GetDlgItem(h,i),i/10==3+tab||(tab==2&&i>=60)?SW_SHOW:SW_HIDE);}
void icon(HWND h){
    SHFILEINFOW info{};SHGetFileInfoW(field(h,41).c_str(),0,&info,sizeof(info),SHGFI_ICON|SHGFI_LARGEICON);
    auto old=(HICON)SendDlgItemMessageW(h,34,STM_SETICON,(WPARAM)info.hIcon,0);if(old)DestroyIcon(old);
}
INT_PTR CALLBACK properties(HWND h,UINT m,WPARAM w,LPARAM l){
    try{
    if(m==WM_INITDIALOG){
        COLORREF blue=RGB(0,0,128);DwmSetWindowAttribute(h,35,&blue,sizeof blue);
        int i=0;for(auto s:{L"基本信息",L"识别程序",L"录制设置"}){TCITEMW t{};t.mask=TCIF_TEXT;t.pszText=const_cast<wchar_t*>(s);TabCtrl_InsertItem(GetDlgItem(h,20),i++,&t);}
        auto& r=draft.recording;
        SetDlgItemTextW(h,31,draft.name.c_str());SetDlgItemTextW(h,33,draft.categories.c_str());SetDlgItemTextW(h,41,draft.launcher.c_str());SetDlgItemTextW(h,44,draft.process.c_str());
        SetDlgItemInt(h,51,r.seconds,FALSE);SetDlgItemInt(h,57,r.mbps,FALSE);
        auto add=[&](int id,const std::wstring& s){SendDlgItemMessageW(h,id,CB_ADDSTRING,0,(LPARAM)s.c_str());};
        for(auto f:frameRates)add(53,std::to_wstring(f));for(auto res:resolutions)add(55,res.label);
        SendDlgItemMessageW(h,53,CB_SETCURSEL,fpsIndex(r.fps),0);SendDlgItemMessageW(h,55,CB_SETCURSEL,resolutionIndex(r.width),0);
        for(int id:{59,61}){auto& choices=id==59?systemChoices:micChoices;auto& device=id==59?r.systemDeviceId:r.micDeviceId;
            int idx=-1;for(size_t n=0;n<choices.size();++n){add(id,choices[n].name);if(choices[n].id==device)idx=int(n);}
            if(idx<0){idx=int(choices.size());add(id,device.empty()?L"系统默认设备":L"已保存的设备（离线）");}
            SendDlgItemMessageW(h,id,CB_SETCURSEL,idx,0);}
        CheckDlgButton(h,58,r.systemAudio);CheckDlgButton(h,60,r.microphone);icon(h);page(h);EnableWindow(GetDlgItem(h,62),find(draft.id)!=nullptr);EnableWindow(GetDlgItem(h,63),find(draft.id)!=nullptr);return TRUE;
    }
    if(m==WM_NOTIFY&&((NMHDR*)l)->code==TCN_SELCHANGE){page(h);return TRUE;}
    if(m==WM_DESTROY){auto old=(HICON)SendDlgItemMessageW(h,34,STM_SETICON,0,0);if(old)DestroyIcon(old);}
    if(m!=WM_COMMAND)return FALSE;
    int cmd=LOWORD(w);
    if(cmd==42||cmd==45){wchar_t path[32768]{};OPENFILENAMEW of{sizeof(of)};of.hwndOwner=h;of.lpstrFile=path;of.nMaxFile=32768;of.lpstrFilter=L"应用程序 (*.exe)\0*.exe\0";of.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
        if(GetOpenFileNameW(&of)){SetDlgItemTextW(h,cmd==42?41:44,path);if(cmd==42){icon(h);if(field(h,31).empty())SetDlgItemTextW(h,31,std::filesystem::path(path).stem().c_str());}}return TRUE;}
    if(cmd==62){if(find(draft.id))openActivity(0,draft.id,h);return TRUE;}
    if(cmd==63){if(find(draft.id)){EndDialog(h,0);showGameMedia(draft.id);}return TRUE;}
    if(cmd==IDCANCEL){EndDialog(h,0);return TRUE;}
    if(cmd!=IDOK)return FALSE;
    draft.name=field(h,31);draft.categories=field(h,33);draft.launcher=field(h,41);draft.process=field(h,44);
    auto valid=[](const std::wstring& s){std::filesystem::path p(s);return p.is_absolute()&&!lstrcmpiW(p.extension().c_str(),L".exe")&&std::filesystem::is_regular_file(p);};
    if(draft.name.empty()||!valid(draft.launcher)||(!draft.process.empty()&&!valid(draft.process)))throw std::runtime_error("请填写名称，并选择有效的 EXE 文件");
    auto& r=draft.recording;r.seconds=GetDlgItemInt(h,51,nullptr,FALSE);r.mbps=GetDlgItemInt(h,57,nullptr,FALSE);
    if(r.seconds<30||r.seconds>600||r.mbps<2||r.mbps>100)throw std::runtime_error("时长范围 30–600 秒，码率范围 2–100 Mbps");
    auto index=[&](int id){return size_t(SendDlgItemMessageW(h,id,CB_GETCURSEL,0,0));};
    r.fps=frameRates.at(index(53));r.width=resolutions.at(index(55)).width;r.systemAudio=IsDlgButtonChecked(h,58);r.microphone=IsDlgButtonChecked(h,60);
    if(index(59)<systemChoices.size())r.systemDeviceId=systemChoices[index(59)].id;
    if(index(61)<micChoices.size())r.micDeviceId=micChoices[index(61)].id;
    if(auto c=find(draft.id)){draft.last=c->last;draft.replays=c->replays;}
    write(draft);EndDialog(h,1);return TRUE;
    }catch(const std::exception& e){MessageBoxW(h,wide(e.what()).c_str(),L"游戏属性",MB_ICONWARNING);return TRUE;}
}
#include "game_browser_chrome.hpp"
INT_PTR CALLBACK browser(HWND h,UINT m,WPARAM w,LPARAM l){
    try{
    if(m==WM_INITDIALOG){view=h;browserChrome::initialize(h);auto list=GetDlgItem(h,15);ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES|LVS_EX_DOUBLEBUFFER);
        int i=0;for(auto label:{L"游戏名称",L"分类",L"识别状态",L"最近游玩时间",L"回放数量"}){LVCOLUMNW col{};col.mask=LVCF_TEXT|LVCF_WIDTH;col.pszText=const_cast<wchar_t*>(label);int widths[]={150,110,88,150,80};col.cx=widths[i];ListView_InsertColumn(list,i,&col);++i;}
        HMENU menu=CreateMenu(),file=CreatePopupMenu();for(int id:{10,11,12,13,17,18,19}){auto s=field(h,id);AppendMenuW(file,MF_STRING,id,s.c_str());}AppendMenuW(menu,MF_POPUP,(UINT_PTR)file,L"游戏(&G)");
        HMENU detection=CreatePopupMenu();AppendMenuW(detection,MF_STRING,21,L"指定所选游戏");AppendMenuW(detection,MF_STRING,22,L"结束会话并暂停匹配");AppendMenuW(detection,MF_STRING,23,L"恢复自动识别");AppendMenuW(menu,MF_POPUP,(UINT_PTR)detection,L"识别(&R)");SetMenu(h,menu);
        SendMessageW(h,WM_SETICON,ICON_SMALL,(LPARAM)retroIcon);render(true);browserChrome::layout(h);return TRUE;}
    if(m==WM_SIZE){browserChrome::layout(h);return TRUE;}
    if(m==WM_GETMINMAXINFO){((MINMAXINFO*)l)->ptMinTrackSize={480,330};return TRUE;}
    if(m==WM_DRAWITEM&&l){
        const auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(l);
        if(item.CtlType==ODT_BUTTON){browserChrome::drawTool(item);return TRUE;}
        if(item.CtlType==ODT_LISTBOX){browserChrome::category(item);return TRUE;}
    }
    if(m==WM_CTLCOLORDLG)return (INT_PTR)lr_ui::paintBrushes().surface;
    if(m==WM_CTLCOLORSTATIC){
        HDC dc=(HDC)w;
        if(GetDlgCtrlID((HWND)l)==25){SetBkColor(dc,RGB(255,255,255));return (INT_PTR)GetStockObject(WHITE_BRUSH);}
        SetBkColor(dc,lr_ui::colors().surface);return (INT_PTR)lr_ui::paintBrushes().surface;
    }
    if(m==WM_NOTIFY){auto note=(NMHDR*)l;if(note->idFrom==15&&note->code==LVN_COLUMNCLICK){int col=((NMLISTVIEW*)l)->iSubItem;descending=sortColumn==col?!descending:col>=3;sortColumn=col;render();}
        if(note->idFrom==15&&note->code==NM_DBLCLK)SendMessageW(h,WM_COMMAND,11,0);}
    if(m==WM_CLOSE){DestroyWindow(h);return TRUE;}if(m==WM_DESTROY){RemovePropW(h,L"lrCommandStrip");view=nullptr;return TRUE;}
    if(m!=WM_COMMAND)return FALSE;int id=LOWORD(w);auto c=find(selected());
    if(id==IDCANCEL){DestroyWindow(h);return TRUE;}
    if(id==14&&HIWORD(w)==LBN_SELCHANGE){if(SendDlgItemMessageW(h,14,LB_GETCURSEL,0,0)==1){sortColumn=3;descending=true;}render();return TRUE;}
    if(id==13){scan();render();return TRUE;}
    if(id==17){openActivity(0,c?c->id:-1,h);return TRUE;}
    if(id==18){openActivity(1,c?c->id:-1,h);return TRUE;}
    if(id==19){if(c)showGameMedia(c->id);return TRUE;}
    if(id==21&&c){manualGame=c->id;scan();render();return TRUE;}
    if(id==22){manualGame=0;scan();render();return TRUE;}
    if(id==23){manualGame=-1;scan();render();return TRUE;}
    if(id==11||id==12){if(!c){MessageBoxW(h,L"请先选择一个游戏。",L"游戏资料库",MB_OK);return TRUE;}}
    if(id==12){if(INT_PTR(ShellExecuteW(h,L"open",c->launcher.c_str(),nullptr,std::filesystem::path(c->launcher).parent_path().c_str(),SW_SHOWNORMAL))<=32)throw std::runtime_error("启动游戏失败");return TRUE;}
    if(id==10||id==11){draft=id==10?Card{}:*c;if(id==10){draft.recording=config;draft.id=1;for(auto& row:cards)draft.id=std::max(draft.id,row.id+1);}
        if(DialogBoxW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(7101),h,properties)==1){if(id==10)cards.push_back(draft);else { *find(draft.id)=draft;if(active==draft.id&&engine&&engine->running())profileDirty=true; }scan();render(true);}return TRUE;}
    }catch(const std::exception& e){MessageBoxW(h,wide(e.what()).c_str(),L"游戏资料库",MB_ICONWARNING);}
    return FALSE;
}
#include "game_activity_ui.hpp"

void open(){if(!view)view=CreateDialogW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(7100),window,browser);if(!view)throw std::runtime_error("Cannot open game library");ShowWindow(view,SW_SHOWNORMAL);SetForegroundWindow(view);}
}

