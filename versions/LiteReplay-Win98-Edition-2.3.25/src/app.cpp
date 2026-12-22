#include "ui_theme.hpp"
#include "startup_animation.hpp"
#include "retro_extras.hpp"
#include "editor_panel.hpp"
#include "screenshot.hpp"
#include "engine.hpp"
#include "global_hotkeys.hpp"
#include "recording_recovery.hpp"
#include "recovery_preview.hpp"
#include "suite.hpp"
#include "media_library.hpp"
#include "profiles.hpp"
#include "performance.hpp"
#include "desktop_performance.hpp"
#include "extras.hpp"
#include "audio_panel.hpp"
#include "audio_devices.hpp"
#include <shellapi.h>
#include <shlobj.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <psapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <fstream>
#include <map>
#include <optional>
#include <cmath>
#include <tuple>
using namespace lr;
namespace {
constexpr UINT TrayMessage=WM_APP+1;
constexpr int Toggle=100,Save=101,Exit=102,Open=103,Apply=104,ShowPerformance=105,ShowExtras=106,ShowAudio=107,CompatPreset=108;
constexpr int DiskSpace=1593,OverviewTitle=1940;
struct OverviewAction {int command;const char* label;};
constexpr OverviewAction overviewActions[]={
    {Toggle,"replay.004"},{Save,"save"},{RetroDesktop::DirectToggle,"direct.start"},
    {RetroDesktop::QuickScreenshot,"overview.full_shot"},{RetroDesktop::RegionScreenshot,"overview.region_shot"},
    {Open,"overview.folder"},{DiskSpace,"overview.disk"},{RetroDesktop::GameHistory,"overview.sessions"},
    {ShowExtras,"overview.overlay"}
};
struct OverviewGroup {const char* label;int first,count,columns,top,rows;};
constexpr OverviewGroup overviewGroups[]={
    {"overview.capture",0,3,3,10,1},{"overview.screenshots",3,2,2,86,1},{"overview.tools",5,4,2,162,2}
};
constexpr int Seconds=200,Size=201,Fps=202,Encoder=203,Bitrate=204,Monitor=205,Memory=206,
    System=207,Mic=208,Separate=209,Folder=210,Prefix=211,Container=212,Hotkey=213,Startup=214,Status=215,Metrics=216,Backend=217,AllowCpu=218,SystemVolume=219,MicVolume=220,ApplyVolumes=221,SystemDevice=222,MicDevice=223,RefreshDevices=224;
HWND window=nullptr;
RetroDesktop desktop;
StartupAnimation startupAnimation;
constexpr int StartupAnimationToggle=917;
bool startupAnimationEnabled=true;
std::unique_ptr<RetroExtras> retroExtras;
HWND pages[RetroDesktop::Count]{},homeStatus{},homeMetrics{},modeBox{},languageBox{};
HWND homeCpu{},homeGpu{},homeRam{},controlParent{},homeToggle{};
SuiteState suite;
int scrollPos[RetroDesktop::Count]{},scrollX[RetroDesktop::Count]{};
std::filesystem::path executableRoot;
std::map<std::string,std::wstring> language;
const wchar_t* tr(const char* key){auto i=language.find(key);return i==language.end()?L"[missing translation]":i->second.c_str();}
void loadLanguage(bool english){
    Catalog fallback,selected;
    std::ifstream en(executableRoot/L"languages"/L"en-US.lang");
    if(!en)throw std::runtime_error("Missing languages/en-US.lang beside LiteReplay.exe");
    fallback.read(en);
    if(!english){std::ifstream zh(executableRoot/L"languages"/L"zh-CN.lang");if(zh)selected.read(zh);}
    std::map<std::string,std::wstring> next;
    for(auto& entry:fallback.values())next[entry.first]=wide(entry.second);
    for(auto& entry:selected.values())next[entry.first]=wide(entry.second);
    language=std::move(next);
}
void layout();
void choosePage(int page);
void refreshShellLanguage();
void applyMode();
void openToolPage(int page);
void refreshCompact(bool replayReady,bool canDirect);
bool compactPageVisible(int page);
bool compactShellVisible();
bool compactStatsVisible();
void refreshCompactStats(const PerformanceSnapshot& sample);
bool compactShellActive();
void localizeCompact();
HFONT font=nullptr;
std::unique_ptr<Engine> engine;
std::map<int,HWND> controls;
std::map<HWND,std::string> replayLabels;
void updateReplayLabels(){for(auto& entry:replayLabels)SetWindowTextW(entry.first,tr(entry.second.c_str()));}
std::filesystem::path settings,logPath;
std::mutex logMutex;
Config config;std::vector<RecordingDevice> systemChoices,micChoices;
NOTIFYICONDATAW tray{};
HICON retroIcon=nullptr;
UINT taskbarCreated=0;
constexpr int AutoGameReplay=1597;
constexpr int RecoveryCommand=1598, RecordingKeysApply=1599;
constexpr int DirectKey=918, MarkerKey=919, DirectKeyLabel=920, MarkerKeyLabel=921;
bool autoGameReplay=true,autoReplayOwned=false;
int handledGame=0;
bool replayRequested=false,captureStopping=false,directPending=false;
void syncGameReplay();
std::mutex savedEventsMutex;
std::deque<std::wstring> savedEvents;
std::unique_ptr<MediaLibrary> mediaLibrary;
std::unique_ptr<ScreenshotTool> screenshots;
WORD quickShot=MAKEWORD(VK_F11,HOTKEYF_CONTROL|HOTKEYF_SHIFT),regionShot=MAKEWORD(VK_F8,HOTKEYF_CONTROL|HOTKEYF_SHIFT);
WORD directKey=MAKEWORD(VK_F6,HOTKEYF_CONTROL|HOTKEYF_SHIFT),markerKey=MAKEWORD(VK_F5,HOTKEYF_CONTROL|HOTKEYF_SHIFT);
GlobalHotkeys hotkeys;
constexpr GlobalKey classicHudKey{VK_F9,MOD_CONTROL|MOD_SHIFT},performanceHudKey{VK_F7,MOD_CONTROL|MOD_SHIFT};
GlobalKey decodeHotkey(WORD h){
    const auto f=HIBYTE(h);
    return {LOBYTE(h),UINT(((f&HOTKEYF_CONTROL)?MOD_CONTROL:0)|((f&HOTKEYF_SHIFT)?MOD_SHIFT:0)|((f&HOTKEYF_ALT)?MOD_ALT:0))};
}
GlobalKey checkedHotkey(WORD h){
    const auto key=decodeHotkey(h);
    if(!key.valid())throw std::runtime_error("快捷键需要 Ctrl、Shift 或 Alt 加一个按键 / Use Ctrl, Shift or Alt with a key");
    if(key==classicHudKey||key==performanceHudKey)
        throw std::runtime_error("Ctrl+Shift+F7 / F9 已用于性能覆盖层 / Ctrl+Shift+F7 / F9 control the performance overlays");
    return key;
}

void logLine(const std::string& text) {
    std::lock_guard<std::mutex> l(logMutex);
    try {
        std::error_code ec;
        if(std::filesystem::file_size(logPath,ec)>1048576 && !ec) {
            auto old=logPath;old+=L".1";std::filesystem::remove(old,ec);std::filesystem::rename(logPath,old,ec);
        }
        std::ofstream file(logPath,std::ios::app);
        SYSTEMTIME t;GetLocalTime(&t);
        file<<t.wYear<<'-'<<t.wMonth<<'-'<<t.wDay<<' '<<t.wHour<<':'<<t.wMinute<<':'<<t.wSecond<<' '<<text<<'\n';
    }catch(...){}
}
std::wstring text(int id) {
    int n=GetWindowTextLengthW(controls.at(id));std::wstring s(size_t(n)+1,L'\0');
    GetWindowTextW(controls.at(id),s.data(),n+1);s.resize(n);return s;
}
void set(int id,const std::wstring& s){SetWindowTextW(controls.at(id),s.c_str());}
HWND control(const wchar_t* type,const wchar_t* title,DWORD style,int x,int y,int w,int h,int id) {
    HWND item=CreateWindowExW(type==std::wstring(L"EDIT")?WS_EX_CLIENTEDGE:0,type,title,
        WS_CHILD|WS_VISIBLE|style,x,y,w,h,controlParent?controlParent:window,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
    if(!item)throw std::runtime_error("创建界面控件失败");
    for(auto& entry:language)if(entry.second==title){replayLabels[item]=entry.first;break;}
    SendMessageW(item,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);if(id)controls[id]=item;return item;
}
HWND label(const wchar_t* s,int x,int y,int w=180){return control(L"STATIC",s,0,x,y,w,22,0);}
std::map<int,HWND> replayDetailLabels;
std::array<HWND,3> replayDetailHeadings{};
bool replayDetailsActive=false;
std::optional<LRESULT> replayDetailMessage(HWND h,UINT msg,WPARAM w,LPARAM l);
void edit(int id,const std::wstring& s,int x,int y,int w=140){control(L"EDIT",s.c_str(),WS_TABSTOP|ES_AUTOHSCROLL,x,y,w,25,id);}
void combo(int id,const std::vector<std::wstring>& items,int selected,int x,int y,int w=140) {
    auto h=control(WC_COMBOBOXW,L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,x,y,w,240,id);
    for(auto& s:items)SendMessageW(h,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s.c_str()));
    SendMessageW(h,CB_SETCURSEL,selected,0);
}
int selection(int id){return int(SendMessageW(controls.at(id),CB_GETCURSEL,0,0));}
void checkbox(int id,const wchar_t* s,bool checked,int x,int y,int w=280) {
    auto h=control(L"BUTTON",s,WS_TABSTOP|BS_AUTOCHECKBOX,x,y,w,24,id);
    SendMessageW(h,BM_SETCHECK,checked?BST_CHECKED:BST_UNCHECKED,0);
}
bool checked(int id){return SendMessageW(controls.at(id),BM_GETCHECK,0,0)==BST_CHECKED;}
int number(int id,int lo,int hi) {
    auto s=text(id);size_t pos=0;int n;
    try{n=std::stoi(s,&pos);}catch(...){throw std::runtime_error("请输入有效的整数设置");}
    if(pos!=s.size()||n<lo||n>hi)throw std::runtime_error("设置超出允许范围");return n;
}
int ini(const wchar_t* key,int fallback,int lo,int hi){return std::clamp(int(GetPrivateProfileIntW(L"Replay",key,fallback,settings.c_str())),lo,hi);}
std::wstring iniString(const wchar_t* key,const std::wstring& fallback) {
    wchar_t value[32768];GetPrivateProfileStringW(L"Replay",key,fallback.c_str(),value,32768,settings.c_str());return value;
}
void load() {
    PWSTR p=nullptr;check(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&p),"LocalAppData");
    auto root=std::filesystem::path(p)/L"LiteReplay";CoTaskMemFree(p);std::filesystem::create_directories(root);
    auto legacy=root/L"settings.ini";
    root/=L"2.0";std::filesystem::create_directories(root);
    settings=root/L"settings.ini";logPath=root/L"LiteReplay.log";
    if(!std::filesystem::exists(settings)&&std::filesystem::exists(legacy)){
        auto backup=root/L"settings-1.4-backup.ini";
        if(!std::filesystem::exists(backup))std::filesystem::copy_file(legacy,backup);
        auto temp=root/L"migration.tmp";
        std::filesystem::copy_file(legacy,temp,std::filesystem::copy_options::overwrite_existing);
        if(!MoveFileExW(temp.c_str(),settings.c_str(),MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Settings migration failed");
        // A new version never silently registers itself for startup.
        WritePrivateProfileStringW(L"Replay",L"Startup",L"0",settings.c_str());
    }
    wchar_t exe[32768];GetModuleFileNameW(nullptr,exe,32768);executableRoot=std::filesystem::path(exe).parent_path();
    suite.mode=parseMode(int(GetPrivateProfileIntW(L"Suite",L"Mode",0,settings.c_str())));
    autoGameReplay=GetPrivateProfileIntW(L"GameBox",L"AutoReplay",1,settings.c_str())!=0;
    startupAnimationEnabled=GetPrivateProfileIntW(L"Win98",L"StartupAnimation",1,settings.c_str())!=0;
    suite.english=GetPrivateProfileIntW(L"Suite",L"English",0,settings.c_str())!=0;

    loadLanguage(suite.english);
    quickShot=WORD(GetPrivateProfileIntW(L"Screenshots",L"Quick",quickShot,settings.c_str()));
    regionShot=WORD(GetPrivateProfileIntW(L"Screenshots",L"Region",regionShot,settings.c_str()));
    directKey=WORD(GetPrivateProfileIntW(L"RecordingKeys",L"Toggle",directKey,settings.c_str()));
    markerKey=WORD(GetPrivateProfileIntW(L"RecordingKeys",L"Marker",markerKey,settings.c_str()));
    if(!std::filesystem::exists(settings)){
        std::ofstream initial(settings,std::ios::binary);
        initial.write("\xff\xfe",2);
        if(!initial)throw std::runtime_error("无法初始化设置文件");
    }
    // A missing/redirected Videos folder must not prevent the GUI from opening.
    // Saved user settings take precedence, without querying Videos at all.
    config.folder=iniString(L"Folder",L"");
    if(config.folder.empty()){
        PWSTR videos=nullptr;
        const HRESULT hr=SHGetKnownFolderPath(FOLDERID_Videos,0,nullptr,&videos);
        if(SUCCEEDED(hr)&&videos&&*videos){
            config.folder=(std::filesystem::path(videos)/L"LiteReplay").wstring();
        }else{
            config.folder=(root/L"Replays").wstring();
            std::ostringstream message;
            message<<"Videos folder unavailable (0x"<<std::hex<<uint32_t(hr)
                   <<"); using "<<utf8(config.folder);
            logLine(message.str());
        }
        CoTaskMemFree(videos);
    }
    auto backend=iniString(L"Backend",L"auto");
    if(backend==L"nvenc"||backend==L"amf"||backend==L"mf_hw"||backend==L"mf_sw")config.backend=utf8(backend);
    config.allowSoftware=ini(L"AllowSoftware",0,0,1)!=0;
    config.prefix=iniString(L"Prefix",L"LiteReplay");
    config.seconds=ini(L"Seconds",60,30,600);
    config.fps=frameRates[fpsIndex(ini(L"FPS",60,1,1000))];
    auto resolution=resolutions[resolutionIndex(ini(L"Width",1920,1,16384))];
    config.width=resolution.width;config.height=resolution.height;
    config.mbps=ini(L"Mbps",20,2,100);config.monitor=ini(L"Monitor",0,0,15);
    config.memoryMiB=ini(L"MemoryMiB",512,128,4096);
    config.systemAudio=ini(L"SystemAudio",1,0,1)!=0;config.microphone=ini(L"Microphone",0,0,1)!=0;
    config.systemDeviceId=iniString(L"SystemDeviceId",L"");config.micDeviceId=iniString(L"MicDeviceId",L"");
    config.systemVolume=ini(L"SystemVolume",100,0,200);config.micVolume=ini(L"MicVolume",100,0,200);
    config.separateMic=ini(L"SeparateMic",0,0,1)!=0;config.startup=ini(L"Startup",0,0,1)!=0;
    config.hotkey=ini(L"Hotkey",VK_F10,1,254);config.modifiers=ini(L"Modifiers",MOD_CONTROL|MOD_SHIFT,0,7);
    auto codec=iniString(L"Codec",L"h264_nvenc");
    if(codec==L"hevc_nvenc"||codec==L"av1_nvenc")config.codec=utf8(codec);
    config.container=iniString(L"Container",L"mp4")==L"mkv"?"mkv":"mp4";
}
void autostart(bool on) {
    HKEY key;LONG rc=RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr);
    if(rc!=ERROR_SUCCESS)throw std::runtime_error("无法修改当前用户的开机启动设置");
    if(on){wchar_t exe[32768];DWORD n=GetModuleFileNameW(nullptr,exe,32768);
        std::wstring value=L"\""+std::wstring(exe,n)+L"\" --tray --start";
        rc=RegSetValueExW(key,L"LiteReplay",0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),DWORD((value.size()+1)*sizeof(wchar_t)));
    }else {rc=RegDeleteValueW(key,L"LiteReplay");if(rc==ERROR_FILE_NOT_FOUND)rc=ERROR_SUCCESS;}
    RegCloseKey(key);if(rc!=ERROR_SUCCESS)throw std::runtime_error("开机启动设置失败");
}
void persist(const Config& config) {
    auto put=[&](const wchar_t* key,const std::wstring& value){if(!WritePrivateProfileStringW(L"Replay",key,value.c_str(),settings.c_str()))throw std::runtime_error("保存设置失败");};
    put(L"Backend",wide(config.backend));put(L"AllowSoftware",std::to_wstring(config.allowSoftware));
    put(L"Folder",config.folder);put(L"Prefix",config.prefix);put(L"Codec",wide(config.codec));put(L"Container",wide(config.container));
    put(L"Seconds",std::to_wstring(config.seconds));put(L"FPS",std::to_wstring(config.fps));put(L"Width",std::to_wstring(config.width));
    put(L"Mbps",std::to_wstring(config.mbps));put(L"Monitor",std::to_wstring(config.monitor));put(L"MemoryMiB",std::to_wstring(config.memoryMiB));
    put(L"SystemAudio",std::to_wstring(config.systemAudio));put(L"Microphone",std::to_wstring(config.microphone));
    put(L"SystemDeviceId",config.systemDeviceId);put(L"MicDeviceId",config.micDeviceId);
    put(L"SystemVolume",std::to_wstring(config.systemVolume));put(L"MicVolume",std::to_wstring(config.micVolume));
    put(L"SeparateMic",std::to_wstring(config.separateMic));put(L"Startup",std::to_wstring(config.startup));
    put(L"Hotkey",std::to_wstring(config.hotkey));put(L"Modifiers",std::to_wstring(config.modifiers));
}
std::wstring selectedRecordingDevice(int id,const std::vector<RecordingDevice>& choices){int i=selection(id);if(i<0||i>=int(choices.size()))throw std::runtime_error("Select an audio device / 请选择音频设备");return choices[size_t(i)].id;}
void refreshAudioChoices(){
 auto fill=[&](int id,bool mic,std::vector<RecordingDevice>& choices,const std::wstring& saved){std::wstring selected=saved;int previous=selection(id);if(previous>=0&&previous<int(choices.size()))selected=choices[size_t(previous)].id;auto available=recordingDevices(mic);std::vector<RecordingDevice> next{{L"",tr("audio.device.default")}};next.insert(next.end(),available.begin(),available.end());if(!selected.empty()&&std::none_of(next.begin(),next.end(),[&](const auto& d){return d.id==selected;}))next.push_back({selected,tr("audio.device.missing")});SendMessageW(controls.at(id),CB_RESETCONTENT,0,0);int chosen=0;for(size_t i=0;i<next.size();++i){SendMessageW(controls.at(id),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(next[i].name.c_str()));if(next[i].id==selected)chosen=int(i);}choices=std::move(next);SendMessageW(controls.at(id),CB_SETCURSEL,chosen,0);};
 fill(SystemDevice,false,systemChoices,config.systemDeviceId);fill(MicDevice,true,micChoices,config.micDeviceId);
}
void apply() {
    Config next=config;next.systemVolume=number(SystemVolume,0,200);next.micVolume=number(MicVolume,0,200);next.seconds=number(Seconds,30,600);next.mbps=number(Bitrate,2,100);
    next.monitor=number(Monitor,0,15);next.memoryMiB=number(Memory,128,4096);
    const auto resolution=resolutions.at(size_t(selection(Size)));
    next.width=resolution.width;next.height=resolution.height;next.fps=frameRates.at(size_t(selection(Fps)));
    const char* codecs[]={"h264_nvenc","hevc_nvenc","av1_nvenc"};next.codec=codecs[selection(Encoder)];
    const char* backends[]={"auto","nvenc","amf","mf_hw","mf_sw"};
    next.backend=backends[std::clamp(selection(Backend),0,4)];next.allowSoftware=checked(AllowCpu);
    if((next.backend=="mf_sw"||next.backend=="mf_hw")&&selection(Encoder)!=0)throw std::runtime_error("Windows MF compatibility mode currently requires H.264 / MF 兼容模式请选择 H.264");
    next.container=selection(Container)?"mkv":"mp4";next.systemAudio=checked(System);next.microphone=checked(Mic);
    next.systemDeviceId=selectedRecordingDevice(SystemDevice,systemChoices);next.micDeviceId=selectedRecordingDevice(MicDevice,micChoices);
    if(next.systemAudio)validateRecordingDevice(false,next.systemDeviceId);if(next.microphone)validateRecordingDevice(true,next.micDeviceId);
    next.separateMic=checked(Separate);next.startup=checked(Startup);next.folder=text(Folder);next.prefix=text(Prefix);
    if(next.folder.empty()||!std::filesystem::path(next.folder).is_absolute())throw std::runtime_error("保存目录必须是完整路径，例如 G:\\LiteReplay\\Replays");
    if(next.prefix.empty()||next.prefix.size()>64||next.prefix.find_first_of(L"<>:\"/\\|?*")!=std::wstring::npos ||
        std::any_of(next.prefix.begin(),next.prefix.end(),[](wchar_t c){return c<32;}))throw std::runtime_error("文件名前缀无效：请输入 1–64 个字符，不能包含路径或特殊符号");
    const WORD hot=WORD(SendMessageW(controls.at(Hotkey),HKM_GETHOTKEY,0,0));
    const auto key=checkedHotkey(hot);
    next.hotkey=key.key;next.modifiers=key.modifiers;
    auto saveSettings=[&]{if(next.startup!=config.startup)autostart(next.startup);persist(next);};
    if(key==GlobalKey{config.hotkey,config.modifiers})saveSettings();
    else hotkeys.replace(window,{{HotkeyAction::Replay,key}},saveSettings);
    config=std::move(next);if(engine)engine->audioVolumes(config.systemVolume,config.micVolume);
}
#include "game_library.hpp"
std::unique_ptr<Performance> perf;
std::unique_ptr<DesktopPerformance> desktopPerformance;
std::unique_ptr<Extras> extras;
std::unique_ptr<AudioPanel> audioPanel;
void addTray(){tray={};tray.cbSize=sizeof tray;tray.hWnd=window;tray.uID=1;tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
    tray.uCallbackMessage=TrayMessage;tray.hIcon=retroIcon?retroIcon:LoadIconW(nullptr,IDI_APPLICATION);wcscpy_s(tray.szTip,tr("replay.000"));Shell_NotifyIconW(NIM_ADD,&tray);}
void notify(const std::wstring& message){tray.uFlags=NIF_INFO;wcscpy_s(tray.szInfoTitle,L"LiteReplay");wcsncpy_s(tray.szInfo,message.c_str(),_TRUNCATE);tray.dwInfoFlags=NIIF_INFO|NIIF_NOSOUND;Shell_NotifyIconW(NIM_MODIFY,&tray);tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;}
void registerStartupHotkeys(){
    auto bind=[](HotkeyAction action,GlobalKey key,const char* failure){
        try{
            if(!key.valid())throw std::runtime_error("Invalid shortcut");
            hotkeys.replace(window,{{action,key}},[]{});
        }catch(const std::exception& e){logLine(utf8(tr(failure))+" "+e.what());notify(tr(failure));}
    };
    bind(HotkeyAction::ClassicHud,classicHudKey,"replay.032");
    bind(HotkeyAction::PerformanceHud,performanceHudKey,"direct.hud_conflict");
    bind(HotkeyAction::Replay,{config.hotkey,config.modifiers},"replay.033");
    bind(HotkeyAction::QuickShot,decodeHotkey(quickShot),"shot.conflict");
    bind(HotkeyAction::RegionShot,decodeHotkey(regionShot),"shot.conflict");
    bind(HotkeyAction::Direct,decodeHotkey(directKey),"direct.toggle_conflict");
    bind(HotkeyAction::Marker,decodeHotkey(markerKey),"direct.marker_conflict");
}
#include "recording_recovery_ui.hpp"
#include "capture_controls.hpp"
void save(){
    if(!replayRequested||!engine->running()||games::restarting){notify(tr("replay.002"));return;}
    if(engine->saving()){notify(tr("replay.001"));return;}
    SendMessageW(window,WM_APP+2,0,0);
    auto context=games::replayBufferContext;
    if(engine->save())games::replayContext=context;
    else notify(tr("replay.002"));
}
void refresh() {
    const bool mainVisible=IsWindowVisible(window)&&!IsIconic(window);
    const bool monitorVisible=(mainVisible&&desktop.visible(5))||compactPageVisible(5);
    const bool dashboardVisible=mainVisible&&desktop.visible(0);
    const bool inlineMonitor=compactStatsVisible();
    const bool overlayVisible=desktopPerformance&&desktopPerformance->visible();
    const bool capture=desktopPerformance&&desktopPerformance->capturing();
    const bool subscribed=overlayVisible||dashboardVisible||monitorVisible||inlineMonitor||extras->visible();
    if(subscribed&&!perf)perf=std::make_unique<Performance>();
    if(!subscribed)perf.reset();
    if(perf){
        perf->intervalMs=policy(suite.mode).monitorMs;
        perf->extended=monitorVisible||overlayVisible;
        perf->targetPid=desktopPerformance&&(monitorVisible||overlayVisible)?desktopPerformance->target():0;
    }
    if(dashboardVisible||monitorVisible||inlineMonitor||(mainVisible&&(desktop.visible(1)||engine->running()))||
        (compactShellVisible()&&engine->running())||extras->visible()||overlayVisible||capture)
        SetTimer(window,1,capture?std::min(250,policy(suite.mode).uiMs):policy(suite.mode).uiMs,nullptr);
    else KillTimer(window,1);
    const bool active=engine->running();
    if(!active)captureStopping=false;
    lr_editor::setCaptureActive(active);
    const auto replayLabel=tr(replayRequested?"replay.003":"replay.004");
    SetWindowTextW(homeToggle,replayLabel);set(Toggle,replayLabel);
    const bool replayReady=replayRequested&&active&&!games::restarting;
    for(auto page:{pages[0],pages[1]})EnableWindow(GetDlgItem(page,Save),replayReady);
    for(auto page:{pages[0],pages[1]})EnableWindow(GetDlgItem(page,Toggle),replayRequested||!captureStopping);
    SetDlgItemTextW(pages[0],RetroDesktop::DirectToggle,directLabel());
    const bool canDirect=directActionEnabled();
    refreshCompact(replayReady,canDirect);
    EnableWindow(GetDlgItem(pages[0],RetroDesktop::DirectToggle),canDirect);
    desktop.directAction(directLabel(),canDirect);
    auto overview=pages[RetroDesktop::Overview];
    SetDlgItemTextW(overview,Toggle,replayLabel);
    SetDlgItemTextW(overview,RetroDesktop::DirectToggle,directLabel());
    EnableWindow(GetDlgItem(overview,Toggle),replayRequested||!captureStopping);
    EnableWindow(GetDlgItem(overview,Save),replayReady);
    EnableWindow(GetDlgItem(overview,RetroDesktop::DirectToggle),canDirect);
    for(auto [id,h]:controls)if(id>=Seconds&&id<=Startup)EnableWindow(h,!active);
    for(int id:{Backend,AllowCpu,CompatPreset,SystemDevice,MicDevice,RefreshDevices})EnableWindow(controls.at(id),!active);
    EnableWindow(controls.at(Apply),!active);set(Status,suite.english?std::wstring(engine->running()?tr("running"):tr("stopped"))+L"\r\n"+wide(engine->statusText()):wide(engine->statusText()));set(Metrics,L"");
    auto replayStatus=wide(engine->statusText());
    const auto lastName=std::filesystem::path(engine->lastPath()).filename().wstring();
    if(directPending){
        auto seconds=(GetTickCount64()-directBegan)/1000;
        wchar_t elapsed[48];swprintf_s(elapsed,L" %02llu:%02llu:%02llu",seconds/3600,seconds/60%60,seconds%60);
        replayStatus=std::wstring(tr("direct.active"))+elapsed+L"\r\n"+replayStatus;
    }else if(!lastName.empty())replayStatus+=L"\r\n"+lastName;
    SetWindowTextW(homeStatus,replayStatus.c_str());
    auto sample=perf?perf->snapshot():PerformanceSnapshot{};
    if(inlineMonitor)refreshCompactStats(sample);
    if(dashboardVisible){
        auto val=[](double n){return n<0?std::wstring(L"N/A"):std::to_wstring(int(n+0.5))+L"%";};
        std::wstring line=L"CPU "+val(sample.systemCpu)+L"   GPU "+val(sample.systemGpu)+L"   RAM "+(sample.ramValid?std::to_wstring(sample.usedRam/1048576)+L" MiB":L"N/A");
        line+=L"\r\nLiteReplay CPU "+val(sample.processCpu)+L"   Private "+(sample.processRamValid?std::to_wstring(sample.privateRam/1048576)+L" MiB":L"N/A");
        SetWindowTextW(homeCpu,val(sample.systemCpu).c_str());SetWindowTextW(homeGpu,val(sample.systemGpu).c_str());SetWindowTextW(homeRam,(sample.ramValid?std::to_wstring(sample.usedRam/1048576)+L" MiB":L"N/A").c_str());
        SetWindowTextW(homeMetrics,line.substr(line.find(L"\r\n")+2).c_str());
    }
    extras->update(sample,active);
    if(desktopPerformance)desktopPerformance->update(sample,monitorVisible||overlayVisible);
    desktop.indicators(replayRequested,overlayVisible);
    if(monitorVisible)SetDlgItemTextW(pages[5],1194,
        ((suite.english?L"Replay encoded / missed / restarts: ":L"回放已编码帧 / 漏采时间格 / 重建次数：")+
        std::to_wstring(engine->frames.load())+L" / "+std::to_wstring(engine->skipped.load())+
        L" / "+std::to_wstring(engine->restarts.load())).c_str());
}
void showMonitor(){if(!compactShellActive()){ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);}choosePage(5);}
void buildReplayPage() {
    NONCLIENTMETRICSW metrics{};metrics.cbSize=sizeof metrics;SystemParametersInfoW(SPI_GETNONCLIENTMETRICS,sizeof metrics,&metrics,0);
    wcscpy_s(metrics.lfMessageFont.lfFaceName,L"Microsoft YaHei UI");
    if(!font)font=CreateFontIndirectW(&metrics.lfMessageFont);
    label(L"LiteReplay 2.0 · Compatibility",20,15,390);
    control(L"BUTTON",tr("replay.006"),WS_TABSTOP,430,10,190,30,ShowPerformance);
    label(tr("replay.007"),20,55);edit(Seconds,std::to_wstring(config.seconds),220,52);
    label(tr("replay.008"),20,92);
    std::vector<std::wstring> sizes,rates;
    for(const auto& r:resolutions)sizes.emplace_back(r.label);
    for(int rate:frameRates)rates.push_back(std::to_wstring(rate)+L" FPS");
    combo(Size,sizes,int(resolutionIndex(config.width)),220,89,240);
    combo(Fps,rates,int(fpsIndex(config.fps)),480,89,140);
    replayDetailLabels[Encoder]=label(tr("replay.009"),20,129);combo(Encoder,{L"H.264",L"HEVC",L"AV1"},config.codec=="av1_nvenc"?2:config.codec=="hevc_nvenc"?1:0,220,126);
    combo(Container,{L"MP4",L"MKV"},config.container=="mkv",380,126);
    replayDetailLabels[Bitrate]=label(tr("replay.010"),20,166);edit(Bitrate,std::to_wstring(config.mbps),220,163);
    replayDetailLabels[Monitor]=label(tr("replay.011"),20,203);edit(Monitor,std::to_wstring(config.monitor),220,200);
    replayDetailLabels[Memory]=label(tr("replay.012"),20,240);edit(Memory,std::to_wstring(config.memoryMiB),220,237);
    label(tr("replay.013"),20,275,600);
    checkbox(System,tr("replay.014"),config.systemAudio,20,305,330);edit(SystemVolume,std::to_wstring(config.systemVolume),435,305,70);label(tr("audio.record.percent"),515,307,100);
    checkbox(Mic,tr("replay.015"),config.microphone,20,335,330);edit(MicVolume,std::to_wstring(config.micVolume),435,335,70);label(tr("audio.record.percent"),515,337,100);
    checkbox(Separate,tr("replay.016"),config.separateMic,20,365,330);control(L"BUTTON",tr("audio.record.apply"),WS_TABSTOP,430,365,190,28,ApplyVolumes);
    replayDetailLabels[Folder]=label(tr("replay.017"),20,405,600);edit(Folder,config.folder,20,430,600);
    replayDetailLabels[Prefix]=label(tr("replay.018"),20,470);edit(Prefix,config.prefix,220,467,220);
    replayDetailLabels[Hotkey]=label(tr("replay.019"),20,507);auto hot=control(HOTKEY_CLASSW,L"",WS_TABSTOP,220,504,220,25,Hotkey);
    WORD mods=WORD(((config.modifiers&MOD_CONTROL)?HOTKEYF_CONTROL:0)|((config.modifiers&MOD_SHIFT)?HOTKEYF_SHIFT:0)|((config.modifiers&MOD_ALT)?HOTKEYF_ALT:0));
    SendMessageW(hot,HKM_SETHOTKEY,MAKEWORD(config.hotkey,mods),0);
    checkbox(Startup,tr("replay.020"),config.startup,20,540,450);
    control(L"BUTTON",tr("replay.004"),WS_TABSTOP,20,580,140,32,Toggle);
    control(L"BUTTON",tr("replay.021"),WS_TABSTOP,170,580,130,32,Save);
    control(L"BUTTON",tr("replay.022"),WS_TABSTOP,310,580,140,32,Apply);
    control(L"BUTTON",tr("replay.023"),WS_TABSTOP,460,580,140,32,Open);
    control(L"STATIC",tr("replay.024"),0,20,630,600,74,Status);
    control(L"STATIC",L"",0,20,711,600,45,Metrics);
    control(L"BUTTON",tr("replay.025"),WS_TABSTOP,20,770,310,30,ShowExtras);
    control(L"BUTTON",tr("replay.026"),WS_TABSTOP,345,770,275,30,ShowAudio);
    replayDetailLabels[Backend]=label(tr("compat.backend"),20,820,190);
    combo(Backend,{tr("compat.auto"),L"NVIDIA NVENC",L"AMD AMF",tr("compat.mf_hw"),tr("compat.mf_sw")},config.backend=="nvenc"?1:config.backend=="amf"?2:config.backend=="mf_hw"?3:config.backend=="mf_sw"?4:0,220,817,400);
    checkbox(AllowCpu,tr("compat.fallback"),config.allowSoftware,20,855,600);
    control(L"BUTTON",tr("compat.preset"),WS_TABSTOP,20,895,600,32,CompatPreset);
    label(tr("compat.note"),20,940,600);
    // Make room beneath recording levels, preserving every existing replay control.
    EnumChildWindows(controlParent,[](HWND child,LPARAM parent)->BOOL{RECT rc;GetWindowRect(child,&rc);POINT pos{rc.left,rc.top};ScreenToClient(reinterpret_cast<HWND>(parent),&pos);if(pos.y>=405)SetWindowPos(child,nullptr,pos.x,pos.y+180,0,0,SWP_NOSIZE|SWP_NOZORDER);return TRUE;},reinterpret_cast<LPARAM>(controlParent));
    replayDetailLabels[SystemDevice]=label(tr("audio.device.system"),20,405,450);combo(SystemDevice,{tr("audio.device.default")},0,20,432,440);
    replayDetailLabels[MicDevice]=label(tr("audio.device.mic"),20,472,450);combo(MicDevice,{tr("audio.device.default")},0,20,498,440);
    control(L"BUTTON",tr("audio.device.refresh"),WS_TABSTOP,478,432,142,32,RefreshDevices);label(tr("audio.device.note"),20,540,600);
    try{refreshAudioChoices();}catch(const std::exception& e){logLine(e.what());systemChoices={{config.systemDeviceId,tr("audio.device.missing")}};micChoices={{config.micDeviceId,tr("audio.device.missing")}};for(int id:{SystemDevice,MicDevice}){SendMessageW(controls.at(id),CB_RESETCONTENT,0,0);SendMessageW(controls.at(id),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(tr("audio.device.missing")));SendMessageW(controls.at(id),CB_SETCURSEL,0,0);}}
    BOOL dark=TRUE;DwmSetWindowAttribute(window,20,&dark,sizeof dark);
}

const char* navKeys[]={"retro.dashboard","replay","editor","retro.library","audio","performance","retro.control","retro.about","retro.dos","overview.title"};
static_assert(std::size(navKeys)==RetroDesktop::Count);
LRESULT CALLBACK pageProc(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(h==pages[1]&&replayDetailsActive)
        if(auto result=replayDetailMessage(h,msg,w,l))return *result;
    if(h==pages[3]&&mediaLibrary){try{if(mediaLibrary->debounce(msg,w)||mediaLibrary->message(msg,w,l))return 0;}catch(const std::exception& e){logLine(e.what());MessageBoxW(h,wide(e.what()).c_str(),L"LiteReplay Media",MB_ICONERROR);return 0;}}
    if(msg==WM_ERASEBKGND){lr_ui::paint(h,reinterpret_cast<HDC>(w));return 1;}
    if(msg==WM_COMMAND)return SendMessageW(window,msg,w,l);
    if(h==pages[8]&&retroExtras){
        if(auto brush=retroExtras->terminalColor(msg,w,l))return reinterpret_cast<LRESULT>(brush);
    }
    if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX||msg==WM_CTLCOLORBTN)return lr_ui::color(h,msg,w,l);
    if(msg==WM_MOUSEWHEEL||msg==WM_VSCROLL||msg==WM_HSCROLL){
        int page=0;while(page<RetroDesktop::Count&&pages[page]!=h)++page;
        if(page==RetroDesktop::Count)return 0;
        bool horizontal=msg==WM_HSCROLL;int bar=horizontal?SB_HORZ:SB_VERT;
        SCROLLINFO si{sizeof si,SIF_ALL};GetScrollInfo(h,bar,&si);int next=si.nPos;
        if(msg==WM_MOUSEWHEEL)next-=GET_WHEEL_DELTA_WPARAM(w)/WHEEL_DELTA*60;
        else switch(LOWORD(w)){case SB_LINEUP:next-=30;break;case SB_LINEDOWN:next+=30;break;case SB_PAGEUP:next-=int(si.nPage);break;case SB_PAGEDOWN:next+=int(si.nPage);break;case SB_TOP:next=0;break;case SB_BOTTOM:next=si.nMax;break;case SB_THUMBPOSITION:case SB_THUMBTRACK:next=si.nTrackPos;break;}
        next=std::clamp(next,0,std::max(0,si.nMax-int(si.nPage)+1));
        int delta=si.nPos-next;si.fMask=SIF_POS;si.nPos=next;SetScrollInfo(h,bar,&si,TRUE);if(horizontal)scrollX[page]=next;else scrollPos[page]=next;
        ScrollWindowEx(h,horizontal?delta:0,horizontal?0:delta,nullptr,nullptr,nullptr,nullptr,SW_SCROLLCHILDREN|SW_INVALIDATE|SW_ERASE);return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}
void layoutPage(int page,int width,int height){
    HWND body=pages[page];
    if(!body)return;
    constexpr int maxW[]={324,640,584,420,790,813,630,482,646,360};
    constexpr int maxH[]={546,1170,520,368,680,801,910,375,390,278};
    auto syncScroll=[&](int bar,int maximum,int extent,int& offset){
        SCROLLINFO info{sizeof info,SIF_RANGE|SIF_PAGE|SIF_POS,0,maximum-1,UINT(std::max(1,extent)),offset};
        SetScrollInfo(body,bar,&info,TRUE);
        const int current=GetScrollPos(body,bar);
        if(current!=offset){
            ScrollWindowEx(body,bar==SB_HORZ?offset-current:0,bar==SB_VERT?offset-current:0,
                nullptr,nullptr,nullptr,nullptr,SW_SCROLLCHILDREN|SW_INVALIDATE|SW_ERASE);
            offset=current;
        }
    };
    // Both scroll bars consume client space; adding either can make the other necessary.
    bool vertical=height<maxH[page];
    bool horizontal=width-(vertical?GetSystemMetrics(SM_CXVSCROLL):0)<maxW[page];
    vertical=height-(horizontal?GetSystemMetrics(SM_CYHSCROLL):0)<maxH[page];
    int clientWidth=width-(vertical?GetSystemMetrics(SM_CXVSCROLL):0);
    int clientHeight=height-(horizontal?GetSystemMetrics(SM_CYHSCROLL):0);
    syncScroll(SB_HORZ,maxW[page],clientWidth,scrollX[page]);
    syncScroll(SB_VERT,maxH[page],clientHeight,scrollPos[page]);
    RECT viewport{};GetClientRect(body,&viewport);
    width=std::max(maxW[page],int(viewport.right));
    height=std::max(maxH[page],int(viewport.bottom));
    if(page==2&&lr_editor::mainWindow)
        MoveWindow(lr_editor::mainWindow,-scrollX[2],-scrollPos[2],width,height,TRUE);
    if(page==3&&mediaLibrary)
        mediaLibrary->layout(width,height,scrollX[3],scrollPos[3]);
    if(page==RetroDesktop::Overview){
        constexpr int left=20,gap=8,buttonHeight=36,rowStep=41;
        auto place=[&](int id,int x,int y,int w,int h){
            MoveWindow(GetDlgItem(body,id),x-scrollX[page],y-scrollPos[page],w,h,TRUE);
        };
        auto& cards=lr_ui::sections[body];
        cards.clear();
        for(size_t i=0;i<std::size(overviewGroups);++i){
            const auto& group=overviewGroups[i];
            const int buttonWidth=(width-2*left-(group.columns-1)*gap)/group.columns;
            cards.push_back({8,group.top,width-8,group.top+29+(group.rows-1)*rowStep+buttonHeight+8});
            place(OverviewTitle+int(i),left,group.top+6,width-2*left,20);
            for(int n=0;n<group.count;++n){
                const int command=overviewActions[group.first+n].command;
                place(command,left+(n%group.columns)*(buttonWidth+gap),group.top+29+(n/group.columns)*rowStep,
                    buttonWidth,buttonHeight);
            }
        }
    }
    if(page==0&&homeStatus){
        const int content=std::max(294,width-30);
        lr_ui::sections[body]={{16,14,content,199},{16,213,content,367},{16,381,content,490}};
        auto place=[&](HWND h,int x,int y,int w,int hgt){MoveWindow(h,x-scrollX[0],y-scrollPos[0],w,hgt,TRUE);};
        place(GetDlgItem(body,920),34,35,content-55,26);
        place(homeStatus,34,69,content-55,58);
        const int actionWidth=(content-68)/3;
        const int actions[]={Toggle,Save,RetroDesktop::DirectToggle};
        for(int i=0;i<3;++i)place(GetDlgItem(body,actions[i]),34+i*(actionWidth+9),138,actionWidth,40);
        place(GetDlgItem(body,921),34,233,content-55,24);
        place(homeMetrics,34,338,content-55,22);
        int column=(content-55)/3;
        HWND values[]={homeCpu,homeGpu,homeRam};
        for(int i=0;i<3;++i){
            place(GetDlgItem(body,924+i),34+i*column,266,column-12,22);
            place(values[i],34+i*column,289,column-12,38);
        }
        place(GetDlgItem(body,922),34,397,content-55,24);
        const int tools[]={802,803,801};
        for(int i=0;i<3;++i)place(GetDlgItem(body,tools[i]),34+i*(actionWidth+9),435,actionWidth,34);
        place(GetDlgItem(body,916),34,512,content-55,24);
    }
    InvalidateRect(body,nullptr,TRUE);
}
void layout(){desktop.layout();startupAnimation.resize(window);}
HWND simple(HWND parent,const wchar_t* cls,const wchar_t* title,int id,int x,int y,int w,int h,DWORD style=0){
    HWND c=CreateWindowExW(0,cls,title,WS_CHILD|WS_VISIBLE|style,x,y,w,h,parent,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
    if(!c)throw std::runtime_error("Cannot create shell control");SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);return c;
}
void refreshShellLanguage(){
    lr_editor::localize(suite.english);
    if(desktopPerformance)desktopPerformance->localize(suite.english);
    std::array<std::wstring,RetroDesktop::Count> names;
    for(int i=0;i<RetroDesktop::Count;++i)names[i]=tr(navKeys[i]);
    desktop.localize(suite.english,names);
    if(retroExtras)retroExtras->localize(suite.english);
    const auto overview=pages[RetroDesktop::Overview];
    for(size_t i=0;i<std::size(overviewGroups);++i)
        SetDlgItemTextW(overview,OverviewTitle+int(i),tr(overviewGroups[i].label));
    for(const auto& action:overviewActions)SetDlgItemTextW(overview,action.command,tr(action.label));
    for(int i:{0,2,3,5,6})SetDlgItemTextW(pages[i],990,tr(navKeys[i]));
    SetDlgItemTextW(pages[0],991,tr("welcome"));
    SetDlgItemTextW(pages[0],Save,tr("save"));SetDlgItemTextW(pages[0],801,tr("replay"));
    SetDlgItemTextW(pages[2],991,tr("editor_pending"));if(mediaLibrary)mediaLibrary->localize();
    SetDlgItemTextW(pages[6],992,tr("mode"));SetDlgItemTextW(pages[6],993,tr("language"));SetDlgItemTextW(pages[6],994,tr("policy_note"));
    SetDlgItemTextW(pages[6],1980,tr("retro.links"));
    SetDlgItemTextW(pages[6],AutoGameReplay,tr("game.auto_replay"));
    SetDlgItemTextW(pages[6],StartupAnimationToggle,tr("retro.startup_animation"));
    for(int i:{1,4,5})SetDlgItemTextW(pages[6],800+i,tr(navKeys[i]));
    SendMessageW(modeBox,CB_RESETCONTENT,0,0);for(auto key:{"balanced","low","fast"})SendMessageW(modeBox,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(tr(key)));
    SendMessageW(modeBox,CB_SETCURSEL,int(suite.mode),0);
    // Replay controls retain unsaved values. Only their labels are translated below.
    for(auto item:{std::pair<int,const char*>{913,"shot.quick"},{914,"shot.region"},{912,"shot.apply"},{915,"shot.note"},{916,"credits"}})SetDlgItemTextW(pages[6],item.first,tr(item.second));
    for(auto item:{std::pair<int,const char*>{DirectKeyLabel,"direct.toggle_key"},{MarkerKeyLabel,"direct.marker_key"},
        {RecordingKeysApply,"direct.apply_keys"},{RecoveryCommand,"recovery.open"}})SetDlgItemTextW(pages[6],item.first,tr(item.second));
    recovery::render();
    localizeCompact();
    SetDlgItemTextW(pages[0],916,tr("credits"));

    for(auto entry:{std::pair<int,const char*>{920,"ui.record"},{921,"ui.hardware"},{922,"ui.workspace"},{923,"ui.start"},{802,"editor"},{803,"library"}})SetDlgItemTextW(pages[0],entry.first,tr(entry.second));
    updateReplayLabels();
    if(controls.count(Backend)){int selected=selection(Backend);auto h=controls.at(Backend);SendMessageW(h,CB_RESETCONTENT,0,0);for(auto value:{tr("compat.auto"),L"NVIDIA NVENC",L"AMD AMF",tr("compat.mf_hw"),tr("compat.mf_sw")})SendMessageW(h,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(value));SendMessageW(h,CB_SETCURSEL,selected,0);}
}
void refreshAppearance(){
    lr_ui::caption(window);lr_ui::apply(window);layout();lr_ui::redraw(window);
    if(desktopPerformance)desktopPerformance->refreshAppearance();
    if(audioPanel)audioPanel->refreshAppearance();
}
void applyMode(){
    auto p=policy(suite.mode);
    lr_editor::exportThreads=p.exportThreads;lc::processPriority=suite.mode==RunMode::Performance?BELOW_NORMAL_PRIORITY_CLASS:IDLE_PRIORITY_CLASS;
    if(mediaLibrary)mediaLibrary->thumbnailBudget(p.thumbnailMiB*1024*1024);
    if(perf)perf->intervalMs=p.monitorMs;
    KillTimer(window,1);SetTimer(window,1,p.uiMs,nullptr);
    if(!WritePrivateProfileStringW(L"Suite",L"Mode",std::to_wstring(int(suite.mode)).c_str(),settings.c_str()))throw std::runtime_error("Cannot save mode");
    if(!WritePrivateProfileStringW(L"Suite",L"Schema",L"2",settings.c_str()))throw std::runtime_error("Cannot save schema");
}
void pauseHiddenPanels(){
    lr_editor::hide();
    if(mediaLibrary){mediaLibrary->hide();mediaLibrary->closeViewer();}
    if(audioPanel)audioPanel->hide();
    if(retroExtras)retroExtras->promptVisibility(false);
}
void setPageVisible(int page,bool visible){
    if(!visible){
        if(page==2)lr_editor::hide();
        if(page==3&&mediaLibrary)mediaLibrary->hide();
        if(page==4&&audioPanel)audioPanel->hide();
    }else{
        if(page==2){
            lr_editor::initialize(pages[2],settings.parent_path(),executableRoot/L"editor-tools",suite.english,
                [](const std::wstring& path){
                    if(retroExtras)retroExtras->addEvent(RetroExtras::Exports);
                    try{games::recordMedia(path,games::MediaKind::Export,games::exportContext);}
                    catch(const std::exception& e){logLine(e.what());notify(tr("lib.auto_failed"));}
                });
            lr_editor::exportRequested=[](const std::wstring& destination){
                games::exportContext=games::current();
                if(!games::exportContext.game&&!lr_editor::project.clips.empty()){
                    int game=games::classify(wide(lr_editor::project.clips.front().path)).context.game;
                    for(auto& clip:lr_editor::project.clips)if(games::classify(wide(clip.path)).context.game!=game){game=0;break;}
                    games::exportContext={game,0};
                }
                games::checkDirectory(std::filesystem::path(destination).parent_path(),games::exportContext.game);
            };
            RECT r{};GetWindowRect(pages[2],&r);layoutPage(2,r.right-r.left,r.bottom-r.top);
        }
        if(page==4&&audioPanel&&((IsWindowVisible(window)&&!IsIconic(window))||compactPageVisible(4)))
            audioPanel->show(pages[4],-scrollX[4],-scrollPos[4]);
        if(page==3&&mediaLibrary)mediaLibrary->show();
    }
    if(page==RetroDesktop::Prompt&&retroExtras)retroExtras->promptVisibility(visible);
    if(engine&&extras)refresh();
}
void choosePage(int page){
    if(page<0||page>=RetroDesktop::Count)return;
    if(page==RetroDesktop::Prompt&&!(retroExtras&&retroExtras->unlocked()))return;
    if(compactShellActive()){openToolPage(page);return;}
    desktop.show(page);
}
void buildShell(){
    lr_ui::current=lr_ui::Theme::Classic98;
    if(!lr_ui::init())throw std::runtime_error("Cannot initialize appearance");
    font=lr_ui::makeFont(15,FW_NORMAL,L"Tahoma");
    if(!font)throw std::runtime_error("Cannot initialize Retro font");
    desktop.init(window,font,setPageVisible,layoutPage,settings.wstring());
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=pageProc;
    wc.lpszClassName=L"LiteReplayRetroPage";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if(!RegisterClassW(&wc))throw std::runtime_error("Cannot register suite page");
    for(int i=0;i<RetroDesktop::Count;++i){
        pages[i]=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|WS_VSCROLL|WS_HSCROLL,
            0,0,1,1,desktop.frame(i),nullptr,wc.hInstance,nullptr);
        if(!pages[i])throw std::runtime_error("Cannot create suite page");
        desktop.attach(i,pages[i]);
    }
    controlParent=pages[1];buildReplayPage();controlParent=nullptr;
    for(int i:{0,3,5,6}){auto title=simple(pages[i],L"STATIC",tr(navKeys[i]),990,20,25,550,35);ShowWindow(title,SW_HIDE);}
    simple(pages[0],L"STATIC",tr("ui.record"),920,36,36,600,26);
    homeStatus=simple(pages[0],L"STATIC",L"",0,36,70,640,64);
    homeToggle=simple(pages[0],L"BUTTON",tr("replay.004"),Toggle,36,154,180,40,WS_TABSTOP);
    simple(pages[0],L"BUTTON",tr("save"),Save,232,154,180,40,WS_TABSTOP);
    simple(pages[0],L"BUTTON",tr("direct.start"),RetroDesktop::DirectToggle,428,154,180,40,WS_TABSTOP);
    simple(pages[0],L"BUTTON",tr("replay"),801,428,474,180,40,WS_TABSTOP);
    simple(pages[0],L"STATIC",tr("ui.hardware"),921,36,252,600,26);
    homeMetrics=simple(pages[0],L"STATIC",L"",0,36,354,640,24);
    const wchar_t* names[]={L"CPU",L"GPU",L"RAM"};HWND* values[]={&homeCpu,&homeGpu,&homeRam};for(int i=0;i<3;++i){simple(pages[0],L"STATIC",names[i],924+i,36+i*216,286,200,22);*values[i]=simple(pages[0],L"STATIC",L"N/A",0,36+i*216,309,200,36);SendMessageW(*values[i],WM_SETFONT,reinterpret_cast<WPARAM>(lr_ui::heading),TRUE);}
    simple(pages[0],L"STATIC",tr("ui.workspace"),922,36,426,600,26);
    simple(pages[0],L"BUTTON",tr("editor"),802,36,474,240,40,WS_TABSTOP);
    simple(pages[0],L"BUTTON",tr("library"),803,292,474,240,40,WS_TABSTOP);
    mediaLibrary=std::make_unique<MediaLibrary>(pages[3],font,settings.parent_path()/L"media.library",tr,[](const std::wstring& path){choosePage(2);lr_editor::importVideos({std::filesystem::path(path)});});
    lr_editor::librarySource=[]()->std::vector<lr::MediaAsset>{return mediaLibrary?mediaLibrary->assets():std::vector<lr::MediaAsset>{};};
    desktopPerformance=std::make_unique<DesktopPerformance>(window,pages[5],font,settings,executableRoot,suite.english);
    simple(pages[5],L"STATIC",L"",1194,24,769,760,24);
    simple(pages[6],L"STATIC",tr("retro.links"),1980,24,26,488,23);
    simple(pages[6],L"BUTTON",tr("replay"),801,24,61,164,35,WS_TABSTOP);
    simple(pages[6],L"BUTTON",tr("audio"),804,205,61,164,35,WS_TABSTOP);
    simple(pages[6],L"BUTTON",tr("performance"),805,386,61,164,35,WS_TABSTOP);
    retroExtras=std::make_unique<RetroExtras>(pages[7],pages[8],font,settings,choosePage,[]{
        PostMessageW(window,WM_COMMAND,1600+RetroDesktop::Count+RetroDesktop::Prompt,0);
    });
    simple(pages[6],L"STATIC",tr("mode"),992,24,155,220,25);
    modeBox=simple(pages[6],WC_COMBOBOXW,L"",900,250,150,300,200,CBS_DROPDOWNLIST|WS_TABSTOP);
    simple(pages[6],L"STATIC",tr("language"),993,24,210,220,25);
    languageBox=simple(pages[6],WC_COMBOBOXW,L"",901,250,205,300,200,CBS_DROPDOWNLIST|WS_TABSTOP);
    for(auto value:{L"简体中文",L"English"})SendMessageW(languageBox,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(value));
    SendMessageW(languageBox,CB_SETCURSEL,suite.english?1:0,0);
    HWND animationToggle=simple(pages[6],L"BUTTON",tr("retro.startup_animation"),StartupAnimationToggle,
        24,236,520,24,BS_AUTOCHECKBOX|WS_TABSTOP);
    SendMessageW(animationToggle,BM_SETCHECK,startupAnimationEnabled?BST_CHECKED:BST_UNCHECKED,0);
    HWND autoReplay=simple(pages[6],L"BUTTON",tr("game.auto_replay"),AutoGameReplay,24,278,530,26,BS_AUTOCHECKBOX|WS_TABSTOP);
    SendMessageW(autoReplay,BM_SETCHECK,autoGameReplay?BST_CHECKED:BST_UNCHECKED,0);
    simple(pages[6],L"STATIC",tr("policy_note"),994,24,315,530,96);
    simple(pages[6],L"STATIC",tr("shot.quick"),913,24,446,230,28);
    simple(pages[6],HOTKEY_CLASSW,L"",910,260,446,285,28,WS_TABSTOP);
    simple(pages[6],L"STATIC",tr("shot.region"),914,24,491,230,28);
    simple(pages[6],HOTKEY_CLASSW,L"",911,260,491,285,28,WS_TABSTOP);
    SendDlgItemMessageW(pages[6],910,HKM_SETHOTKEY,quickShot,0);SendDlgItemMessageW(pages[6],911,HKM_SETHOTKEY,regionShot,0);
    simple(pages[6],L"BUTTON",tr("shot.apply"),912,24,537,240,32,WS_TABSTOP);
    simple(pages[6],L"STATIC",tr("shot.note"),915,24,583,530,80);
    HWND sounds=simple(pages[6],L"BUTTON",L"播放游戏状态提示音",1594,24,672,255,24,BS_AUTOCHECKBOX|WS_TABSTOP);
    HWND alerts=simple(pages[6],L"BUTTON",L"显示游戏状态通知",1595,289,672,255,24,BS_AUTOCHECKBOX|WS_TABSTOP);
    SendMessageW(sounds,BM_SETCHECK,games::eventSounds?BST_CHECKED:BST_UNCHECKED,0);
    SendMessageW(alerts,BM_SETCHECK,games::eventWindows?BST_CHECKED:BST_UNCHECKED,0);
    simple(pages[6],L"BUTTON",L"磁盘空间与素材",1593,24,704,220,30,WS_TABSTOP);
    simple(pages[6],L"BUTTON",tr("recovery.open"),RecoveryCommand,259,704,286,30,WS_TABSTOP);
    simple(pages[6],L"STATIC",tr("direct.toggle_key"),DirectKeyLabel,24,755,230,28);
    simple(pages[6],HOTKEY_CLASSW,L"",DirectKey,260,755,285,28,WS_TABSTOP);
    simple(pages[6],L"STATIC",tr("direct.marker_key"),MarkerKeyLabel,24,793,230,28);
    simple(pages[6],HOTKEY_CLASSW,L"",MarkerKey,260,793,285,28,WS_TABSTOP);
    SendDlgItemMessageW(pages[6],DirectKey,HKM_SETHOTKEY,directKey,0);
    SendDlgItemMessageW(pages[6],MarkerKey,HKM_SETHOTKEY,markerKey,0);
    simple(pages[6],L"BUTTON",tr("direct.apply_keys"),RecordingKeysApply,24,831,240,32,WS_TABSTOP);
    simple(pages[6],L"STATIC",tr("credits"),916,24,878,550,24);
    simple(pages[0],L"STATIC",tr("credits"),916,36,570,600,24);
    const auto overview=pages[RetroDesktop::Overview];
    for(size_t i=0;i<std::size(overviewGroups);++i)
        simple(overview,L"STATIC",tr(overviewGroups[i].label),OverviewTitle+int(i),0,0,1,1);
    for(const auto& action:overviewActions)
        simple(overview,L"BUTTON",tr(action.label),action.command,0,0,1,1,WS_TABSTOP|BS_MULTILINE);
    EnableWindow(GetDlgItem(overview,Save),FALSE);
    lr_ui::sections[pages[1]]={{8,42,636,292},{8,298,636,578},{8,582,636,752},{8,802,636,940},{8,988,636,1158}};
    lr_ui::sections[pages[6]]={{8,12,580,124},{8,135,580,265},{8,268,580,419},{8,428,580,668},{8,670,580,743},{8,745,580,870}};
    lr_ui::sections[pages[5]]={{8,12,802,67},{8,69,387,512},{392,69,802,512},{8,575,802,801}};
    lr_ui::primary(homeToggle);lr_ui::primary(controls.at(Toggle));lr_ui::primary(controls.at(Apply));
    lr_ui::primary(GetDlgItem(pages[5],1100));
    refreshShellLanguage();layout();refreshAppearance();
}
void saveShortcutPair(bool recording){
    const int first=recording?DirectKey:910,second=recording?MarkerKey:911;
    WORD& previousFirst=recording?directKey:quickShot;
    WORD& previousSecond=recording?markerKey:regionShot;
    const auto a=WORD(SendDlgItemMessageW(pages[6],first,HKM_GETHOTKEY,0,0));
    const auto b=WORD(SendDlgItemMessageW(pages[6],second,HKM_GETHOTKEY,0,0));
    try{
        const auto firstAction=recording?HotkeyAction::Direct:HotkeyAction::QuickShot;
        const auto secondAction=recording?HotkeyAction::Marker:HotkeyAction::RegionShot;
        hotkeys.replace(window,{{firstAction,checkedHotkey(a)},{secondAction,checkedHotkey(b)}},[&]{
            std::wstring values=(recording?L"Toggle=":L"Quick=")+std::to_wstring(a);values.push_back(0);
            values+=(recording?L"Marker=":L"Region=")+std::to_wstring(b);values.push_back(0);values.push_back(0);
            if(!WritePrivateProfileSectionW(recording?L"RecordingKeys":L"Screenshots",values.c_str(),settings.c_str()))
                throw std::runtime_error("Cannot save shortcut settings / 无法保存快捷键设置");
        });
        previousFirst=a;previousSecond=b;
    }catch(const std::exception& e){
        SendDlgItemMessageW(pages[6],first,HKM_SETHOTKEY,previousFirst,0);
        SendDlgItemMessageW(pages[6],second,HKM_SETHOTKEY,previousSecond,0);
        throw std::runtime_error(utf8(tr("direct.keys_unchanged"))+"\n"+e.what());
    }
    notify(tr(recording?"direct.keys_applied":"shot.applied"));
}
void takeScreenshot(bool region){
    if(!screenshots)return;
    screenshots->start(region,std::filesystem::path(games::effective().folder)/L"Screenshots",suite.english,[]{
        SendMessageW(window,WM_APP+4,0,0);
        games::shotContext=games::current();
    });
}
#include "compact_shell.hpp"
LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    if(taskbarCreated&&msg==taskbarCreated){addTray();return 0;}
    try {
        switch(msg) {
        case WM_DRAWITEM:if(desktop.draw(*reinterpret_cast<DRAWITEMSTRUCT*>(l)))return TRUE;break;
        case WM_CONTEXTMENU:
            if(desktop.contextMenu(reinterpret_cast<HWND>(w),l))return 0;
            break;
        case WM_MEASUREITEM:if(desktop.measure(*reinterpret_cast<MEASUREITEMSTRUCT*>(l)))return TRUE;break;
        case WM_ERASEBKGND:desktop.paint(reinterpret_cast<HDC>(w));return 1;
        case WM_SHOWWINDOW:
            if(w){desktop.tick();SetTimer(h,RetroDesktop::ClockTimer,30000,nullptr);}
            else{KillTimer(h,RetroDesktop::ClockTimer);pauseHiddenPanels();}
            break;
        case WM_ENTERSIZEMOVE:desktop.interactiveResize(true);break;
        case WM_EXITSIZEMOVE:desktop.interactiveResize(false);break;
        case WM_TIMECHANGE:desktop.tick();return 0;
        case WM_CLOSE:ShowWindow(h,SW_HIDE);refresh();notify(tr("replay.027"));return 0;
        case WM_HOTKEY:
            switch(hotkeys.action(w,l)){
            case HotkeyAction::Replay:save();break;
            case HotkeyAction::ClassicHud:extras->toggle();refresh();break;
            case HotkeyAction::QuickShot:takeScreenshot(false);break;
            case HotkeyAction::RegionShot:takeScreenshot(true);break;
            case HotkeyAction::PerformanceHud:desktopPerformance->toggle();refresh();break;
            case HotkeyAction::Direct:toggleDirect();refresh();break;
            case HotkeyAction::Marker:markDirect();break;
            default:break;
            }
            return 0;
        case MM_MCINOTIFY:if(startupAnimation.audioNotification(w,l))return 0;break;
        case OverlayChanged:refresh();return 0;
        case WM_SIZE:
            if(w==SIZE_MINIMIZED){KillTimer(h,RetroDesktop::ClockTimer);pauseHiddenPanels();}
            else{
                layout();
                if(IsWindowVisible(h)){
                    desktop.tick();SetTimer(h,RetroDesktop::ClockTimer,30000,nullptr);
                    if(audioPanel&&desktop.visible(4)&&!audioPanel->showing())audioPanel->show(pages[4],-scrollX[4],-scrollPos[4]);
                }
            }
            if(engine&&extras)refresh();
            return 0;
        case WM_GETMINMAXINFO:reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize={640,420};return 0;
        case WM_TIMER:
            if(w==85){games::scan();games::checkDisk();if(engine&&extras)refresh();return 0;}
            if(w==76){if(screenshots)screenshots->pumpClipboard();return 0;}
            if(w==RetroDesktop::ClockTimer){desktop.tick();return 0;}
            if(engine&&extras)refresh();
            return 0;
        case WM_APP+2:{
            std::deque<std::wstring> completed;{std::lock_guard<std::mutex> lock(savedEventsMutex);completed.swap(savedEvents);}
            for(auto& path:completed){
                if(retroExtras)retroExtras->addEvent(RetroExtras::Replays);
                try{
                    games::savedReplay(path);
                    if(compactMode&&!compactPlayback.active())loadCompact(path,false);
                }catch(const std::exception& e){logLine(std::string("Media import failed: ")+utf8(path)+": "+e.what());notify(tr("lib.auto_failed"));}}
            refresh();return 0;}
        case WM_APP+3:refresh();return 0;
        case DirectCompleted:finishDirect();if(engine&&extras)refresh();return 0;
        case recovery::Completed:recovery::complete();return 0;
        case WM_APP+4:if(screenshots){auto result=screenshots->takeResult();if(!result.empty()){logLine(utf8(result));notify(result);}for(auto& path:screenshots->takeSavedPaths()){
                    if(retroExtras)retroExtras->addEvent(RetroExtras::Screenshots);
                    try{games::recordMedia(path,games::MediaKind::Screenshot,games::shotContext);}catch(const std::exception& e){logLine(std::string("Screenshot library import: ")+e.what());notify(tr("lib.auto_failed"));}}}return 0;
        case WM_COMMAND:
            if(LOWORD(w)==CompactMode){switchCompact(!compactMode);return 0;}
            if(LOWORD(w)==DiskSpace){games::openActivity(1,-1);return 0;}
            if(LOWORD(w)==RecoveryCommand){recovery::open();return 0;}
            if((LOWORD(w)==1594||LOWORD(w)==1595)&&HIWORD(w)==BN_CLICKED){
                bool sound=LOWORD(w)==1594;auto item=GetDlgItem(pages[6],LOWORD(w));
                auto& enabled=sound?games::eventSounds:games::eventWindows;
                bool next=SendMessageW(item,BM_GETCHECK,0,0)==BST_CHECKED;
                try{games::settingsValue(sound?L"Sounds":L"Windows",next);}
                catch(...){SendMessageW(item,BM_SETCHECK,enabled?BST_CHECKED:BST_UNCHECKED,0);throw;}
                enabled=next;
                if(!next){if(sound)PlaySoundW(nullptr,nullptr,0);else if(games::noticeWindow)DestroyWindow(games::noticeWindow);}
                return 0;
            }
            if(LOWORD(w)==1592){games::open();return 0;}
            if(desktop.command(LOWORD(w)))return 0;
            if(retroExtras&&retroExtras->command(LOWORD(w),HIWORD(w)))return 0;
            if(desktopPerformance&&desktopPerformance->command(LOWORD(w),HIWORD(w))){refresh();return 0;}
            if(LOWORD(w)==912||LOWORD(w)==RecordingKeysApply){saveShortcutPair(LOWORD(w)==RecordingKeysApply);return 0;}
            if(LOWORD(w)==StartupAnimationToggle&&HIWORD(w)==BN_CLICKED){
                HWND toggle=GetDlgItem(pages[6],StartupAnimationToggle);
                const bool enabled=SendMessageW(toggle,BM_GETCHECK,0,0)==BST_CHECKED;
                if(!WritePrivateProfileStringW(L"Win98",L"StartupAnimation",enabled?L"1":L"0",settings.c_str())){
                    SendMessageW(toggle,BM_SETCHECK,startupAnimationEnabled?BST_CHECKED:BST_UNCHECKED,0);
                    throw std::runtime_error("Cannot save startup animation setting");
                }
                startupAnimationEnabled=enabled;return 0;
            }

            if(LOWORD(w)>=800&&LOWORD(w)<800+RetroDesktop::Count){choosePage(LOWORD(w)-800);return 0;}
            if(LOWORD(w)==900&&HIWORD(w)==CBN_SELCHANGE){
                suite.mode=parseMode(int(SendMessageW(modeBox,CB_GETCURSEL,0,0)));applyMode();return 0;}
            if(LOWORD(w)==901&&HIWORD(w)==CBN_SELCHANGE){
                bool next=SendMessageW(languageBox,CB_GETCURSEL,0,0)==1;
                loadLanguage(next);suite.english=next;
                if(!WritePrivateProfileStringW(L"Suite",L"English",next?L"1":L"0",settings.c_str()))throw std::runtime_error("Cannot save language");
                refreshShellLanguage();refresh();return 0;}
            switch(LOWORD(w)) {
            case ApplyVolumes:{int sys=number(SystemVolume,0,200),mic=number(MicVolume,0,200);config.systemVolume=sys;config.micVolume=mic;persist(config);engine->audioVolumes(sys,mic);notify(tr("audio.record.saved"));return 0;}
            case RefreshDevices:if(!engine->running())refreshAudioChoices();return 0;
            case CompatPreset:
                if(engine->running())return 0;
                SendMessageW(controls.at(Size),CB_SETCURSEL,resolutionIndex(1280),0);
                SendMessageW(controls.at(Fps),CB_SETCURSEL,fpsIndex(30),0);
                SendMessageW(controls.at(Encoder),CB_SETCURSEL,0,0);SendMessageW(controls.at(Backend),CB_SETCURSEL,0,0);
                SendMessageW(controls.at(AllowCpu),BM_SETCHECK,BST_CHECKED,0);
                set(Monitor,L"0");set(Bitrate,L"6");set(Memory,L"128");set(Seconds,L"60");
                notify(tr("compat.preset_ready"));return 0;
            case Toggle:toggleReplay();refresh();return 0;
            case RetroDesktop::DirectToggle:toggleDirect();refresh();return 0;
            case RetroDesktop::GameHistory:games::openActivity(0,-1);return 0;
            case RetroDesktop::QuickScreenshot:takeScreenshot(false);return 0;
            case RetroDesktop::RegionScreenshot:takeScreenshot(true);return 0;
            case AutoGameReplay:{
                auto check=GetDlgItem(pages[6],AutoGameReplay);
                bool next=SendMessageW(check,BM_GETCHECK,0,0)==BST_CHECKED;
                try{games::settingsValue(L"AutoReplay",next);}catch(...){SendMessageW(check,BM_SETCHECK,autoGameReplay?BST_CHECKED:BST_UNCHECKED,0);throw;}
                autoGameReplay=next;handledGame=0;games::scan();refresh();return 0;
            }
            case Save:save();return 0;
            case Apply:apply();notify(tr("replay.028"));return 0;
            case ShowPerformance:showMonitor();return 0;
            case ShowExtras:extras->show();return 0;
            case ShowAudio:if(!compactMode){ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);}choosePage(4);return 0;
            case Open:std::filesystem::create_directories(config.folder);ShellExecuteW(h,L"open",config.folder.c_str(),nullptr,nullptr,SW_SHOWNORMAL);return 0;
            case RetroDesktop::CaptureTray:SendMessageW(h,WM_COMMAND,Toggle,0);return 0;
            case RetroDesktop::OverlayTray:desktopPerformance->toggle();refresh();return 0;
            case 1590:case Exit:DestroyWindow(h);return 0;
            }break;
        case TrayMessage:
            if(l==WM_LBUTTONDBLCLK){
                showShell(compactMode?compactWindow:h);
                if(!compactMode&&audioPanel&&desktop.visible(4)&&!audioPanel->showing())audioPanel->show(pages[4],-scrollX[4],-scrollPos[4]);
                refresh();
            }
            if(l==WM_RBUTTONUP){HMENU m=CreatePopupMenu();AppendMenuW(m,MF_STRING,Toggle,replayRequested?tr("replay.003"):tr("replay.004"));
                AppendMenuW(m,MF_STRING|(directActionEnabled()?MF_ENABLED:MF_GRAYED),RetroDesktop::DirectToggle,directLabel());
                AppendMenuW(m,MF_STRING|(replayRequested?MF_ENABLED:MF_GRAYED),Save,tr("replay.021"));AppendMenuW(m,MF_STRING,Open,tr("replay.023"));AppendMenuW(m,MF_STRING,RecoveryCommand,tr("recovery.open"));AppendMenuW(m,MF_STRING,ShowPerformance,tr("replay.029"));AppendMenuW(m,MF_STRING,ShowExtras,tr("replay.030"));AppendMenuW(m,MF_STRING,ShowAudio,tr("replay.026"));AppendMenuW(m,MF_STRING,Exit,tr("replay.031"));
                InsertMenuW(m,Exit,MF_BYCOMMAND|MF_STRING,CompactMode,compactMode?compactLabel(L"切换到 Win98 桌面",L"Switch to Win98 desktop"):compactLabel(L"切换到播放器",L"Switch to player"));
                POINT p;GetCursorPos(&p);SetForegroundWindow(h);TrackPopupMenu(m,TPM_RIGHTBUTTON,p.x,p.y,0,h,nullptr);DestroyMenu(m);PostMessageW(h,WM_NULL,0,0);}
            return 0;
        case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:return lr_ui::color(h,msg,w,l);
        case WM_DESTROY:
            games::shuttingDown=true;KillTimer(h,85);
            destroyCompact();
            recovery::shutdown();
            startupAnimation.stopAudio();
            lr_editor::shutdown();if(engine){engine->stop();engine.reset();}finishDirect();
            {std::deque<std::wstring> pending;{std::lock_guard<std::mutex> lock(savedEventsMutex);pending.swap(savedEvents);}
            for(auto& path:pending){
                if(retroExtras)retroExtras->addEvent(RetroExtras::Replays);
                try{games::savedReplay(path);}catch(const std::exception& e){logLine(std::string("Shutdown media import failed: ")+utf8(path)+": "+e.what());}}}
            if(screenshots){screenshots->finish();for(auto& path:screenshots->takeSavedPaths()){
                    if(retroExtras)retroExtras->addEvent(RetroExtras::Screenshots);
                    try{games::recordMedia(path,games::MediaKind::Screenshot,games::shotContext);}catch(const std::exception& e){logLine(std::string("Shutdown screenshot import: ")+e.what());}}}
            try{games::trackGame(0);}catch(const std::exception& e){logLine(e.what());}
            desktopPerformance.reset();screenshots.reset();hotkeys.clear(h);mediaLibrary.reset();audioPanel.reset();extras.reset();KillTimer(h,1);KillTimer(h,RetroDesktop::ClockTimer);Shell_NotifyIconW(NIM_DELETE,&tray);PostQuitMessage(0);return 0;
        }
    }catch(const std::exception& e){logLine(e.what());MessageBoxW(h,wide(e.what()).c_str(),L"LiteReplay",MB_ICONERROR);}
    return DefWindowProcW(h,msg,w,l);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR args,int show) {
    int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(argv&&argc>=2&&wcscmp(argv[1],L"--thumbnail-worker")==0){int code=argc==4?lr::thumbnailWorker(argv[2],argv[3]):2;LocalFree(argv);return code;}
    if(argv&&argc==3&&wcscmp(argv[1],L"--verify-recovered")==0){
        int code=0;
        try{verifyRecoveryPreview(argv[2]);}
        catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());code=1;}
        LocalFree(argv);return code;
    }
    if(argv)LocalFree(argv);
    SetProcessDPIAware();
    HANDLE single=CreateMutexW(nullptr,TRUE,L"Local\\LiteReplay.Singleton");
    if(!single)return 1;
    if(GetLastError()==ERROR_ALREADY_EXISTS){MessageBoxW(nullptr,L"LiteReplay 已在运行，请查看系统托盘。",L"LiteReplay",MB_OK);CloseHandle(single);return 0;}
    HRESULT co=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    int result=0;
    HICON windowIcon=nullptr;
    try {
        load();INITCOMMONCONTROLSEX ic{sizeof(ic),ICC_STANDARD_CLASSES|ICC_WIN95_CLASSES|ICC_LISTVIEW_CLASSES};InitCommonControlsEx(&ic);
        WNDCLASSEXW wc{sizeof(wc)};wc.lpfnWndProc=proc;wc.hInstance=instance;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        const auto iconResource=MAKEINTRESOURCEW(IDI_LITEREPLAY);
        windowIcon=reinterpret_cast<HICON>(LoadImageW(instance,iconResource,IMAGE_ICON,
            GetSystemMetrics(SM_CXICON),GetSystemMetrics(SM_CYICON),LR_DEFAULTCOLOR));
        retroIcon=reinterpret_cast<HICON>(LoadImageW(instance,iconResource,IMAGE_ICON,
            GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_DEFAULTCOLOR));
        const auto fallbackIcon=LoadIconW(nullptr,IDI_APPLICATION);
        wc.lpszClassName=L"LiteReplayWindow";wc.hIcon=windowIcon?windowIcon:fallbackIcon;
        wc.hIconSm=retroIcon?retroIcon:wc.hIcon;
        if(!RegisterClassExW(&wc))throw std::runtime_error("注册窗口失败");
        window=CreateWindowExW(0,wc.lpszClassName,L"LiteReplay Win98 Edition 2.3.25 — Yuzi_Lj",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
            CW_USEDEFAULT,CW_USEDEFAULT,1360,920,nullptr,nullptr,instance,nullptr);
        if(!window)throw std::runtime_error("创建窗口失败");
        games::load();games::loadActivity();
        buildShell();
        mediaLibrary->chooseGame=games::pickMediaGame;
        mediaLibrary->renamed=[](const std::wstring& from,const std::wstring& to){
            try{games::changePath(from,to);}catch(const std::exception& e){logLine(e.what());notify(L"文件已重命名，游戏关联更新失败");}
        };
        screenshots=std::make_unique<ScreenshotTool>(window);engine=std::make_unique<Engine>(logLine,[](const std::wstring& path){{std::lock_guard<std::mutex> lock(savedEventsMutex);savedEvents.push_back(path);}PostMessageW(window,WM_APP+2,0,0);});extras=std::make_unique<Extras>(settings,font);audioPanel=std::make_unique<AudioPanel>(settings,font);
        std::wstring cmd=args;
        compactMode=GetPrivateProfileIntW(L"Win98",L"CompactUI",1,settings.c_str())!=0;
        if(cmd.find(L"--desktop")!=std::wstring::npos)compactMode=false;
        if(cmd.find(L"--compact")!=std::wstring::npos)compactMode=true;
        makeCompactShell();
        simple(pages[6],L"BUTTON",compactLabel(L"切换到播放器",L"Switch to player"),CompactMode,24,855,230,31,WS_TABSTOP);
        taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");addTray();applyMode();refresh();
        if(cmd.find(L"--tray")==std::wstring::npos){
            ShowWindow(compactMode?compactWindow:window,show);
            if(!compactMode&&startupAnimationEnabled&&IsWindowVisible(window)&&!IsIconic(window)){
                const auto sound=executableRoot/L"assets"/L"startup.wav";
                startupAnimation.show(window,suite.english,sound.c_str());
            }
        }
        if(cmd.find(L"--start")!=std::wstring::npos){games::scan(false);beginReplay(false);}
        games::scan();SetTimer(window,85,3000,nullptr);refresh();
        registerStartupHotkeys();
        recovery::beginScan(true);
        MSG msg;
        while(GetMessageW(&msg,nullptr,0,0)>0){
            if(startupAnimation.handleKey(window,msg))continue;
            if(!compactMode&&(msg.message==WM_LBUTTONDOWN||msg.message==WM_RBUTTONDOWN||msg.message==WM_KEYDOWN))desktop.activateFrom(msg.hwnd);
            if(retroExtras&&retroExtras->key(msg))continue;
            if(!(games::view&&IsDialogMessageW(games::view,&msg))&&!(recovery::panel&&IsDialogMessageW(recovery::panel,&msg))&&
                !(mediaLibrary&&mediaLibrary->playerDialog(msg))&&!lr_editor::dialog(&msg)&&!(audioPanel&&audioPanel->dialog(&msg))&&
                !compactDialog(msg)&&!(IsWindowVisible(window)&&IsDialogMessageW(window,&msg))){
                TranslateMessage(&msg);DispatchMessageW(&msg);
            }
        }
    }catch(const std::exception& e){MessageBoxW(nullptr,wide(e.what()).c_str(),L"LiteReplay 启动错误",MB_ICONERROR);result=1;}
    lr::hover::preview.shutdown();
    if(compactWindow)destroyCompact();
    recovery::shutdown();lr_editor::shutdown();desktopPerformance.reset();screenshots.reset();mediaLibrary.reset();audioPanel.reset();extras.reset();retroExtras.reset();perf.reset();engine.reset();if(font)DeleteObject(font);lr_ui::shutdown();
    if(retroIcon)DestroyIcon(retroIcon);
    if(windowIcon)DestroyIcon(windowIcon);
    if(SUCCEEDED(co))CoUninitialize();CloseHandle(single);return result;
}
