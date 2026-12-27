// Included by the shell. Workers access disk and tools, while the UI owns the catalog and dialogs.
namespace recovery {
using namespace lr::recording_recovery;
constexpr UINT Completed=WM_APP+6;
constexpr int Files=10,Details=11,Scan=12,Recover=13,Status=14;
HWND panel=nullptr;
std::thread worker;
std::atomic<bool> cancel{false};
std::vector<Candidate> candidates;
bool started=false,startupScan=false;
struct WorkResult {
    std::vector<Candidate> found;
    std::optional<size_t> selected;
    Output output;
    State state=State::Ready;
    std::wstring error;
};
WorkResult result;
std::wstring scanError;

std::filesystem::path folderHistory(){return games::directory()/L"recording-folders.txt";}
std::filesystem::path receipts(){return games::directory()/L"recording-recovery";}
std::map<std::wstring,std::filesystem::path> recordedRoots(){
    std::map<std::wstring,std::filesystem::path> roots;
    std::ifstream in(folderHistory(),std::ios::binary);
    for(std::string folder;in>>std::quoted(folder);){
        const auto path=std::filesystem::path(wide(folder));
        if(path.is_absolute())roots.emplace(games::key(path.wstring()),path);
    }
    return roots;
}
void rememberRecordingFolder(){
    try{
        const auto folder=std::filesystem::path(config.folder).lexically_normal();
        auto known=recordedRoots();
        if(!known.emplace(games::key(folder.wstring()),folder).second)return;
        const auto dest=folderHistory();
        auto temp=dest;temp+=L".tmp";
        std::filesystem::create_directories(dest.parent_path());
        std::ofstream out(temp,std::ios::binary|std::ios::trunc);
        for(const auto& entry:known)out<<std::quoted(utf8(entry.second.wstring()))<<'\n';
        out.close();
        if(!out||!MoveFileExW(temp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot save recording folder history");
    }catch(const std::exception& e){logLine(e.what());}
}
std::vector<std::filesystem::path> knownDirectories(){
    auto roots=recordedRoots();
    auto add=[&](const std::filesystem::path& path){
        if(path.is_absolute())roots.emplace(games::key(path.wstring()),path.lexically_normal());
    };
    add(config.folder);
    add(settings.parent_path()/L"Replays");
    PWSTR videos=nullptr;
    if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos,KF_FLAG_DONT_VERIFY,nullptr,&videos))&&videos)
        add(std::filesystem::path(videos)/L"LiteReplay");
    CoTaskMemFree(videos);
    for(const auto& entry:games::associations)
        if(entry.second.kind==games::MediaKind::Recording)add(std::filesystem::path(entry.first).parent_path());
    std::vector<std::filesystem::path> paths;
    for(auto& entry:roots)paths.push_back(std::move(entry.second));
    return paths;
}
const wchar_t* stateName(State state){
    switch(state){
    case State::Busy:return tr("recovery.in_use");
    case State::Recovered:return tr("recovery.done");
    case State::Failed:return tr("recovery.failed");
    default:return tr("recovery.ready");
    }
}
int selected(){
    return panel?int(SendDlgItemMessageW(panel,Files,LB_GETCURSEL,0,0)):-1;
}
void selectionChanged(){
    const int row=selected();
    const bool valid=row>=0&&size_t(row)<candidates.size();
    std::wstring detail=scanError;
    if(valid){
        const auto& item=candidates[size_t(row)];
        detail=item.path.wstring()+L"\r\n"+(item.detail.empty()?stateName(item.state):item.detail);
    }
    SetDlgItemTextW(panel,Details,detail.c_str());
    EnableWindow(GetDlgItem(panel,Recover),!worker.joinable()&&valid&&candidates[size_t(row)].state!=State::Recovered);
}
void render(int keep=-1){
    if(!panel)return;
    if(keep<0)keep=selected();
    SetWindowTextW(panel,tr("recovery.open"));
    SetDlgItemTextW(panel,Scan,tr("recovery.scan"));
    SetDlgItemTextW(panel,Recover,tr("recovery.selected"));
    SetDlgItemTextW(panel,IDCANCEL,tr("recovery.close"));
    SetDlgItemTextW(panel,Status,tr(worker.joinable()?(started?"recovery.working":"recovery.scanning"):
        (!scanError.empty()?"recovery.failed":candidates.empty()?"recovery.none":"recovery.instructions")));
    EnableWindow(GetDlgItem(panel,Scan),!worker.joinable());
    SendDlgItemMessageW(panel,Files,LB_RESETCONTENT,0,0);
    for(const auto& item:candidates){
        const auto text=std::wstring(stateName(item.state))+L"  "+item.path.filename().wstring();
        SendDlgItemMessageW(panel,Files,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));
    }
    if(!candidates.empty())SendDlgItemMessageW(panel,Files,LB_SETCURSEL,WPARAM(std::max(0,keep)),0);
    selectionChanged();
}
void beginScan(bool atStartup){
    if(worker.joinable())return;
    auto roots=knownDirectories();
    const auto journal=receipts();
    startupScan=atStartup;started=false;scanError.clear();cancel=false;
    const HWND owner=window;
    worker=std::thread([owner,roots=std::move(roots),journal]{
        WorkResult work;
        try{work.found=recording_recovery::scan(roots,journal,cancel);}
        catch(const std::exception& e){work.error=wide(e.what());}
        result=std::move(work);
        PostMessageW(owner,Completed,0,0);
    });
    render();
}
void beginRecovery(size_t index){
    if(worker.joinable()||index>=candidates.size()||candidates[index].state==State::Recovered)return;
    const auto source=candidates[index].path,journal=receipts(),tools=executableRoot/L"editor-tools";
    wchar_t executable[32768];
    const DWORD length=GetModuleFileNameW(nullptr,executable,DWORD(std::size(executable)));
    if(!length||length>=std::size(executable))throw std::runtime_error("Cannot locate recovery preview helper");
    const auto nativePlayer=std::filesystem::path(executable,executable+length);
    const auto owner=window;
    started=true;cancel=false;
    worker=std::thread([owner,index,source,journal,tools,nativePlayer]{
        WorkResult work;
        work.selected=index;
        try{work.output=recover(source,journal,tools,nativePlayer,cancel);work.state=State::Recovered;}
        catch(const InUse& e){work.state=State::Busy;work.error=wide(e.what());}
        catch(const std::exception& e){work.state=State::Failed;work.error=wide(e.what());}
        result=std::move(work);
        PostMessageW(owner,Completed,0,0);
    });
    render(int(index));
}
games::Context archiveContext(const std::filesystem::path& source,const std::string& comment){
    auto fallback=games::classify(source.wstring()).context;
    if(comment.rfind("LiteReplayRecordingV1;",0)!=0)return fallback;
    int game=-1;uint64_t visit=0;
    std::istringstream fields(comment);
    for(std::string value;std::getline(fields,value,';');){
        try{
            if(value.rfind("game=",0)==0)game=std::stoi(value.substr(5));
            if(value.rfind("visit=",0)==0)visit=std::stoull(value.substr(6));
        }catch(const std::exception&){return fallback;}
    }
    for(const auto& item:games::visits)if(item.id==visit&&item.game==game)return {game,visit};
    if(!visit&&game==fallback.game)return {game,0};
    return fallback;
}
void complete(){
    if(!worker.joinable())return;
    worker.join();
    auto work=std::exchange(result,{});
    if(!work.selected){
        candidates=std::move(work.found);scanError=std::move(work.error);
        if(startupScan&&std::any_of(candidates.begin(),candidates.end(),[](const auto& item){
            return item.state==State::Ready||item.state==State::Failed;
        }))notify(tr("recovery.found"));
        render(0);return;
    }
    auto& item=candidates[*work.selected];
    item.state=work.state;item.detail=std::move(work.error);
    if(!work.output.path.empty()){
        const auto path=work.output.path.wstring();
        try{
            games::associate(path,{archiveContext(item.path,work.output.comment),games::MediaKind::Recording});
            mediaLibrary->addSaved(path);
            rememberRecovery(receipts(),work.output.fingerprint);
            item.detail=std::wstring(tr("recovery.saved"))+L"\r\n"+path;
        }catch(const std::exception& e){
            item.state=State::Failed;
            item.detail=std::wstring(tr("recovery.index_failed"))+L"\r\n"+path+L"\r\n"+wide(e.what());
        }
    }
    if(item.state==State::Failed)logLine("Recovery: "+utf8(item.path.wstring())+" "+utf8(item.detail));
    if(!panel)notify(stateName(item.state));
    render(int(*work.selected));
}
INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM w,LPARAM){
    try{
        switch(msg){
        case WM_INITDIALOG:{
            panel=h;
            COLORREF title=RGB(0,0,128);DwmSetWindowAttribute(h,35,&title,sizeof title);
            SendMessageW(h,WM_SETICON,ICON_SMALL,LPARAM(retroIcon));render();return TRUE;
        }
        case WM_CLOSE:DestroyWindow(h);return TRUE;
        case WM_DESTROY:panel=nullptr;return TRUE;
        case WM_COMMAND:
            switch(LOWORD(w)){
            case IDCANCEL:DestroyWindow(h);return TRUE;
            case Scan:beginScan(false);return TRUE;
            case Recover:{const int row=selected();if(row>=0)beginRecovery(size_t(row));return TRUE;}
            case Files:if(HIWORD(w)==LBN_SELCHANGE)selectionChanged();return TRUE;
            }
        }
    }catch(const std::exception& e){MessageBoxW(h,wide(e.what()).c_str(),tr("recovery.open"),MB_ICONERROR);return TRUE;}
    return FALSE;
}
void open(){
    if(!panel)panel=CreateDialogW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(7106),window,dialog);
    if(!panel)throw std::runtime_error("Cannot open recording recovery / 无法打开录屏恢复");
    ShowWindow(panel,SW_SHOWNORMAL);
    SetForegroundWindow(panel);
}
void shutdown(){
    cancel=true;
    if(worker.joinable())worker.join();
    result={};
}
}
