// Arguments: runtime, fresh directory, sample clip or --capture, optionally --player-only.
#include <windows.h>
#include <mfplay.h>
#include <iostream>
#include <cstring>

static std::wstring lastDialog;
static int WINAPI captureDialog(HWND,LPCWSTR message,LPCWSTR,UINT){lastDialog=message;return IDOK;}
static decltype(&MFPCreateMediaPlayer) realCreatePlayer=nullptr;
static IMFPMediaPlayer* previewUnderTest=nullptr;
static HRESULT WINAPI createTestPlayer(LPCWSTR url,BOOL start,MFP_CREATION_OPTIONS options,
                                      IMFPMediaPlayerCallback* callback,HWND target,IMFPMediaPlayer** player){
    if(target)return E_INVALIDARG; // Reject any return to the default Windows video renderer.
    const auto hr=realCreatePlayer(url,start,options,callback,target,player);
    if(SUCCEEDED(hr))previewUnderTest=*player;
    return hr;
}
static FARPROC WINAPI testGetProcAddress(HMODULE module,LPCSTR name){
    const auto proc=GetProcAddress(module,name);
    if(proc&&!IS_INTRESOURCE(name)&&std::strcmp(name,"MFPCreateMediaPlayer")==0){
        realCreatePlayer=reinterpret_cast<decltype(realCreatePlayer)>(proc);
        return reinterpret_cast<FARPROC>(createTestPlayer);
    }
    return proc;
}
#define MessageBoxW captureDialog
#define GetProcAddress testGetProcAddress
#define wWinMain appEntryPoint
#include "../src/app.cpp"
#undef wWinMain
#undef GetProcAddress
#undef MessageBoxW

namespace fs=std::filesystem;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void report(const char* message){std::cout<<"PASS: "<<message<<std::endl;}
std::array<int,size_t(HotkeyAction::Count)> hotkeyMessages{};
bool collectHotkeys=false;
void pump(){
    MSG msg;
    while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
        if(collectHotkeys&&msg.hwnd==window&&msg.message==WM_HOTKEY){
            const auto action=hotkeys.action(msg.wParam,msg.lParam);
            if(action!=HotkeyAction::Count)++hotkeyMessages[size_t(action)];
            continue;
        }
        TranslateMessage(&msg);DispatchMessageW(&msg);
    }
}
void waitUntil(const std::function<bool()>& finished,const char* failure,DWORD timeout=16000){
    const auto until=GetTickCount64()+timeout;
    while(!finished()&&GetTickCount64()<until){pump();Sleep(10);}
    require(finished(),failure);
}
void delay(DWORD duration){
    const auto until=GetTickCount64()+duration;
    while(GetTickCount64()<until){pump();Sleep(10);}
}
void key(WORD vk,bool up=false){
    INPUT input{};input.type=INPUT_KEYBOARD;input.ki.wVk=vk;
    if(up)input.ki.dwFlags=KEYEVENTF_KEYUP;
    require(SendInput(1,&input,sizeof(input))==1,"SendInput failed");
}
struct HeldShortcut {
    WORD vk;
    explicit HeldShortcut(WORD keyCode):vk(keyCode){key(VK_CONTROL);key(VK_SHIFT);key(vk);}
    ~HeldShortcut(){
        INPUT up[3]{};
        const WORD keys[]={vk,VK_SHIFT,VK_CONTROL};
        for(int i=0;i<3;++i){up[i].type=INPUT_KEYBOARD;up[i].ki.wVk=keys[i];up[i].ki.dwFlags=KEYEVENTF_KEYUP;}
        SendInput(3,up,sizeof(INPUT));
    }
};
void setup(const fs::path& runtime,const fs::path& work,bool reloaded){
    executableRoot=runtime;settings=work/L"settings.ini";logPath=work/L"test.log";
    config.folder=(work/(reloaded?L"new-folder":L"captures")).wstring();
    config.backend="mf_sw";config.allowSoftware=true;config.width=1280;config.height=720;
    config.fps=24;config.mbps=2;config.seconds=30;config.systemAudio=false;config.microphone=false;
    if(!reloaded){std::ofstream iniFile(settings,std::ios::binary);iniFile.write("\xff\xfe",2);}
    loadLanguage(false);
    games::load();games::loadActivity();games::eventSounds=false;games::eventWindows=false;
    const auto module=GetModuleHandleW(nullptr);
    INITCOMMONCONTROLSEX common{sizeof common,ICC_STANDARD_CLASSES|ICC_WIN95_CLASSES|ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&common);
    WNDCLASSEXW wc{sizeof wc};wc.lpfnWndProc=proc;wc.hInstance=module;wc.lpszClassName=L"LiteReplayRecordingTest";
    require(RegisterClassExW(&wc)!=0,"register test window");
    window=CreateWindowExW(0,wc.lpszClassName,L"LiteReplay 1.9 recording integration",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
        0,0,1080,720,nullptr,nullptr,module,nullptr);
    require(window!=nullptr,"create test window");
    buildShell();ShowWindow(window,SW_SHOWNOACTIVATE);
    SendMessageW(window,WM_COMMAND,RetroDesktop::ShowDesktop,0);
}
void hotkeyChanges(){
    const auto control=pages[6];
    auto value=[](WORD keyCode){return MAKEWORD(keyCode,HOTKEYF_CONTROL|HOTKEYF_SHIFT);};
    auto proposal=[&](WORD toggle,WORD marker){
        lastDialog.clear();
        SendDlgItemMessageW(control,DirectKey,HKM_SETHOTKEY,value(toggle),0);
        SendDlgItemMessageW(control,MarkerKey,HKM_SETHOTKEY,value(marker),0);
        SendMessageW(window,WM_COMMAND,RecordingKeysApply,0);
    };
    proposal(VK_F6,VK_F5);
    require(lastDialog.empty(),"save default keys");
    for(auto conflict:{VK_F10,VK_F11,VK_F8,VK_F7,VK_F9,VK_F5}){
        proposal(WORD(conflict),VK_F5);
        require(!lastDialog.empty()&&directKey==value(VK_F6)&&markerKey==value(VK_F5),"internal conflict changed bindings");
    }
    require(RegisterHotKey(nullptr,0x6200,MOD_CONTROL|MOD_SHIFT,VK_F3)!=FALSE,"reserve external shortcut");
    proposal(VK_F4,VK_F3);
    UnregisterHotKey(nullptr,0x6200);
    require(!lastDialog.empty()&&directKey==value(VK_F6)&&markerKey==value(VK_F5),"external conflict changed bindings");
    require(RegisterHotKey(nullptr,0x6201,MOD_CONTROL|MOD_SHIFT,VK_F4)!=FALSE,"staged shortcut wasn't released");
    UnregisterHotKey(nullptr,0x6201);
    require(GetPrivateProfileIntW(L"RecordingKeys",L"Toggle",0,settings.c_str())==value(VK_F6)&&
        SendDlgItemMessageW(control,DirectKey,HKM_GETHOTKEY,0,0)==value(VK_F6),"rollback failed to preserve settings and UI");
    proposal(VK_F5,VK_F6);
    require(lastDialog.empty()&&directKey==value(VK_F5)&&markerKey==value(VK_F6),"binding swap failed");
    proposal(VK_F6,VK_F5);
    require(lastDialog.empty(),"restore test shortcuts");
    SendDlgItemMessageW(control,910,HKM_SETHOTKEY,value(VK_F6),0);
    SendMessageW(window,WM_COMMAND,912,0);
    require(!lastDialog.empty()&&quickShot==value(VK_F11),"screenshot took the recording shortcut");
    SendMessageW(controls.at(Hotkey),HKM_SETHOTKEY,value(VK_F5),0);
    lastDialog.clear();
    SendMessageW(window,WM_COMMAND,Apply,0);
    require(!lastDialog.empty()&&config.hotkey==VK_F10,"replay took the marker shortcut");
    SendMessageW(controls.at(Hotkey),HKM_SETHOTKEY,value(VK_F10),0);
    report("conflicts with replay, both screenshots, both HUDs, another app and the other recording key; rollback and swap");
}
void heldKeys(){
    collectHotkeys=true;
    for(auto item:{std::pair<WORD,HotkeyAction>{VK_F6,HotkeyAction::Direct},{VK_F5,HotkeyAction::Marker}}){
        auto& messages=hotkeyMessages[size_t(item.second)];
        {
            HeldShortcut held(item.first);
            waitUntil([&]{return messages>0;},"Windows did not dispatch the global shortcut");
            for(int i=0;i<12;++i){key(held.vk);delay(65);}
            require(messages==1,"Windows dispatched repeated messages for a held shortcut");
        }
        delay(100);
        {HeldShortcut pressedAgain(item.first);waitUntil([&]{return messages>1;},"re-press did not trigger shortcut");}
        require(messages==2,"shortcut dispatched twice on re-press");
    }
    collectHotkeys=false;
    report("both recording shortcuts receive one real WM_HOTKEY while held and fire again after release");
}
void makeInterruptedCopy(const fs::path& complete,const fs::path& work){
    const auto interrupted=work/L"captures"/L"interrupted.mp4.partial";
    fs::copy_file(complete,interrupted);
    fs::resize_file(interrupted,fs::file_size(interrupted)*85/100);
}
void seedFixture(const fs::path& sample,const fs::path& work){
    const auto folder=fs::path(config.folder);
    fs::create_directories(folder);
    recovery::rememberRecordingFolder();
    const auto path=folder/L"sample_Recording_1.mp4";
    std::atomic<bool> cancel{false};
    auto output=lc::run(executableRoot/L"editor-tools"/L"ffmpeg.exe",{"-v","error","-n","-stream_loop","-1","-i",
        lc::utf8(sample.wstring()),"-t","8","-map","0:v:0","-map","0:a?","-c","copy",
        "-movflags","frag_keyframe+empty_moov+default_base_moof+skip_trailer",lc::utf8(path.wstring())},cancel,{},30000);
    if(output.code)throw std::runtime_error(output.output);
    const auto old=folder/L"sample_replay.mp4";
    fs::copy_file(path,old);
    games::recordMedia(old.wstring(),games::MediaKind::Replay,{});
    saveRecordingMarkers(path,{2600,4700},8000);
    games::recordMedia(path.wstring(),games::MediaKind::Recording,{});
    makeInterruptedCopy(path,work);
}
void record(const fs::path& work){
    extras=std::make_unique<Extras>(settings,font);
    engine=std::make_unique<Engine>(logLine,[](const std::wstring& path){
        {std::lock_guard<std::mutex> lock(savedEventsMutex);savedEvents.push_back(path);}
        PostMessageW(window,WM_APP+2,0,0);
    });
    beginReplay(false);
    waitUntil([]{return engine->frames>=16;},"Windows desktop replay failed to encode");
    {
        HeldShortcut held(VK_F6);
        waitUntil([]{return directPending&&engine->directActive();},"global hotkey did not start recording");
        const auto begun=directBegan;
        for(int i=0;i<12;++i){key(held.vk);delay(65);}
        require(directPending&&directBegan==begun&&!engine->directStopping(),"held recording key toggled twice");
    }
    delay(1050);
    {
        HeldShortcut held(VK_F5);
        delay(120);
        for(int i=0;i<10;++i){key(held.vk);delay(65);}
    }
    delay(180);
    {HeldShortcut held(VK_F5);delay(180);}
    delay(450);
    {HeldShortcut held(VK_F10);delay(170);}
    waitUntil([]{return !engine->lastPath().empty()&&std::filesystem::exists(engine->lastPath());},"instant replay did not save while directly recording");
    require(directPending&&replayRequested&&engine->running(),"replay save interrupted direct recording");
    {HeldShortcut held(VK_F6);delay(170);}
    waitUntil([]{return !directPending;},"global hotkey did not stop and save");
    require(replayRequested&&engine->running(),"stopping direct recording stopped replay");
    fs::path path;
    for(const auto& asset:mediaLibrary->assets())if(auto file=wide(asset.path);games::classify(file).kind==games::MediaKind::Recording)path=file;
    require(!path.empty(),"recording did not enter the media library");
    const auto marks=loadRecordingMarkers(path).times;
    require(marks.size()==2&&marks[0]>=1000&&marks[1]>marks[0],"held marker added extra entries or lost a mark");
    require(loadRecordingMarkers(engine->lastPath()).times.empty(),"existing replay gained markers");
    report("real global hotkeys, held-key suppression, direct recording and instant-replay save in parallel");
    makeInterruptedCopy(path,work);
}
void reload(){
    require(mediaLibrary->assets().size()==2,"media index did not survive restart");
    choosePage(3);
    const auto page=pages[3],list=GetDlgItem(page,1104),markers=GetDlgItem(page,1120),seek=GetDlgItem(page,1114);
    const auto saved=mediaLibrary->assets().back();
    const auto stamps=loadRecordingMarkers(wide(saved.path)).times;
    require(stamps.size()==2,"recording marker file did not survive restart");
    ListView_SetItemState(list,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    require(SendMessageW(markers,CB_GETCOUNT,0,0)==2,"reloaded media library did not display markers");
    auto position=[]() -> int64_t {
        PROPVARIANT p{};
        if(!previewUnderTest||FAILED(previewUnderTest->GetPosition(MFP_POSITIONTYPE_100NS,&p)))return -1;
        const auto value=p.vt==VT_I8?p.hVal.QuadPart:p.vt==VT_UI8?int64_t(p.uhVal.QuadPart):-10000;
        PropVariantClear(&p);
        return value/10000;
    };
    SendMessageW(page,WM_COMMAND,MAKEWPARAM(1105,BN_CLICKED),LPARAM(GetDlgItem(page,1105)));
    waitUntil([&]{return position()>80||!lastDialog.empty();},"media library Play did not advance",3300);
    if(!lastDialog.empty())throw std::runtime_error(utf8(lastDialog));
    auto jump=[&](size_t index){
        SendMessageW(markers,CB_SETCURSEL,index,0);
        SendMessageW(page,WM_COMMAND,MAKEWPARAM(1120,CBN_SELCHANGE),LPARAM(markers));
        waitUntil([&]{return std::llabs(position()-stamps[index])<180||!lastDialog.empty();},
            "MFPlay did not reach the selected marker",1800);
        if(!lastDialog.empty())throw std::runtime_error(utf8(lastDialog));
    };
    jump(0);
    waitUntil([&]{return SendMessageW(seek,TBM_GETPOS,0,0)>0;},"seek bar did not reflect the marker",1600);
    const auto first=SendMessageW(seek,TBM_GETPOS,0,0);
    jump(1);
    require(SendMessageW(seek,TBM_GETPOS,0,0)>first+400,"seek bar did not reflect the second marker");
    ListView_SetItemState(list,1,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    require(!IsWindowEnabled(markers),"legacy replay shows recording markers");
    report("media library Play and both saved markers work with the Windows software video output");

    ListView_SetItemState(list,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    previewUnderTest=nullptr;
    NMITEMACTIVATE activate{};activate.hdr.hwndFrom=list;activate.hdr.idFrom=1104;activate.hdr.code=NM_DBLCLK;activate.iItem=0;
    SendMessageW(page,WM_NOTIFY,1104,LPARAM(&activate));
    const auto viewer=FindWindowW(L"LiteReplayMediaViewer",nullptr);
    require(viewer&&GetWindow(viewer,GW_OWNER)==window,"double-click did not open independent media viewer");
    RECT normal{},compact{};GetWindowRect(viewer,&normal);
    SendMessageW(viewer,WM_COMMAND,2106,0);
    GetWindowRect(viewer,&compact);
    require(compact.right-compact.left<normal.right-normal.left&&compact.bottom-compact.top<normal.bottom-normal.top,
        "compact preset did not resize the player");
    const auto viewerMarks=GetDlgItem(viewer,2107);
    require(SendMessageW(viewerMarks,CB_GETCOUNT,0,0)==3,"player lost the existing markers");
    SendMessageW(viewerMarks,CB_SETCURSEL,2,0);
    SendMessageW(viewer,WM_COMMAND,MAKEWPARAM(2107,CBN_SELCHANGE),LPARAM(viewerMarks));
    waitUntil([&]{return std::llabs(position()-stamps[1])<180;},"independent player did not seek to the marker",2300);

    // Two opaque pixels, red and green, encoded as a 2 × 1 PNG.
    static constexpr unsigned char png[]={
        0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A,0x00,0x00,0x00,0x0D,0x49,0x48,0x44,0x52,
        0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x01,0x08,0x02,0x00,0x00,0x00,0x7B,0x40,0xE8,0xDD,
        0x00,0x00,0x00,0x0F,0x49,0x44,0x41,0x54,0x18,0x57,0x63,0xF8,0xCF,0xC0,0xC0,0xF0,0x9F,
        0x01,0x00,0x07,0xFF,0x01,0xFF,0xCE,0xB3,0xEF,0xBA,0x00,0x00,0x00,0x00,0x49,0x45,0x4E,0x44,
        0xAE,0x42,0x60,0x82};
    const auto pngPath=settings.parent_path()/L"viewer-screenshot.png";
    lc::writeFile(pngPath,std::string(reinterpret_cast<const char*>(png),sizeof png));
    mediaLibrary->addSaved(pngPath.wstring());
    ListView_SetItemState(list,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    SendMessageW(page,WM_COMMAND,1121,0);
    wchar_t imageInfo[32];GetDlgItemTextW(viewer,2101,imageInfo,32);
    require(std::wstring(imageInfo)==L"2 × 1"&&!IsWindowVisible(GetDlgItem(viewer,2102)),"PNG did not replace video in the player");
    SendMessageW(viewer,WM_CLOSE,0,0);
    require(!IsWindow(viewer),"player did not close");
    report("desktop player opens each asset, resizes, seeks a marker and decodes a PNG");
}
void recoveryWindow(const fs::path& work){
    const auto source=work/L"captures"/L"interrupted.mp4.partial";
    const auto originalBytes=fs::file_size(source);
    const auto initialAssets=mediaLibrary->assets().size();
    recovery::beginScan(true);
    waitUntil([]{return !recovery::worker.joinable();},"startup recovery scan timeout");
    const auto row=std::find_if(recovery::candidates.begin(),recovery::candidates.end(),[&](const auto& item){return item.path==source;});
    require(row!=recovery::candidates.end(),"startup scan missed the prior recording folder");
    const auto index=size_t(row-recovery::candidates.begin());
    SendMessageW(window,WM_COMMAND,RecoveryCommand,0);
    require(recovery::panel!=nullptr,"recovery entry did not open");
    SendDlgItemMessageW(recovery::panel,recovery::Files,LB_SETCURSEL,index,0);
    SendMessageW(recovery::panel,WM_COMMAND,recovery::Recover,0);
    waitUntil([]{return !recovery::worker.joinable();},"recovery operation timeout");
    if(recovery::candidates[index].state!=recovery::State::Recovered)
        throw std::runtime_error(utf8(recovery::candidates[index].detail));
    require(mediaLibrary->assets().size()==initialAssets+1&&fs::file_size(source)==originalBytes,"recovery changed source or did not index validated output");
    SendMessageW(recovery::panel,WM_COMMAND,recovery::Scan,0);
    waitUntil([]{return !recovery::worker.joinable();},"repeat recovery scan timeout");
    require(recovery::candidates[index].state==recovery::State::Recovered&&mediaLibrary->assets().size()==initialAssets+1,
        "recovery rescan lost result or duplicated library entry");
    report("startup finds a prior folder; recovery window validates and indexes a truncated recording once");
}
int wmain(int argc,wchar_t** argv){
    const bool playerOnly=argc==5&&std::wstring(argv[4])==L"--player-only";
    if(argc!=4&&!playerOnly)return 2;
    int status=1;
    const auto runtime=fs::absolute(argv[1]),work=fs::absolute(argv[2]);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    try{
        const std::wstring mode=argv[3];
        const bool reloaded=mode==L"--reload"||mode==L"--recover";
        setup(runtime,work,reloaded);
        if(mode==L"--recover")recoveryWindow(work);
        else if(reloaded)reload();
        else{
            if(playerOnly){
                for(size_t index=0;index<3;++index){
                    const auto& preset=resolutions[index];
                    SendMessageW(controls.at(Size),CB_SETCURSEL,index,0);
                    apply();
                    require(config.width==preset.width&&config.height==preset.height&&
                        GetPrivateProfileIntW(L"Replay",L"Width",0,settings.c_str())==UINT(preset.width),"low resolution was not applied and saved");
                }
                report("three low-resolution choices apply and persist in the recording UI");
            }else{
                registerStartupHotkeys();
                hotkeyChanges();
                heldKeys();
            }
            if(mode==L"--capture")record(work);
            else seedFixture(fs::absolute(mode),work);
            DestroyWindow(window);window=nullptr;
            wchar_t self[32768];GetModuleFileNameW(nullptr,self,32768);
            std::atomic<bool> cancel{false};
            bool passed=true;
            for(auto action:{"--reload","--recover"}){
                auto child=lc::run(self,{lc::utf8(runtime.wstring()),lc::utf8(work.wstring()),action},cancel,{},90000);
                std::cout<<child.output;
                if(child.code){std::cerr<<action<<" failed with exit code "<<child.code<<"\n";passed=false;}
            }
            require(passed,"restart verification failed");
        }
        status=0;
    }catch(const std::exception& e){
        std::cerr<<"FAIL: "<<e.what()<<"\n";
        if(engine)std::cerr<<engine->statusText()<<" (frames "<<engine->frames.load()<<")\n";
    }
    if(window&&IsWindow(window))DestroyWindow(window);
    CoUninitialize();
    return status;
}
