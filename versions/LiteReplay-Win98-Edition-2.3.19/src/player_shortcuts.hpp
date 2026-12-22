constexpr int KeyField=2250,KeyLabel=2260,KeySave=2270,KeyReset=2271,KeyHint=2272,KeyFixed=2273;
constexpr int quickActions[]={RetroDesktop::DirectToggle,CompactMark,RetroDesktop::QuickScreenshot,
    RetroDesktop::RegionScreenshot,Open,RetroDesktop::GameHistory};
using ShortcutValues=std::array<WORD,5>;

ShortcutValues currentShortcuts(){
    const BYTE mods=((config.modifiers&MOD_CONTROL)?HOTKEYF_CONTROL:0)|
        ((config.modifiers&MOD_SHIFT)?HOTKEYF_SHIFT:0)|((config.modifiers&MOD_ALT)?HOTKEYF_ALT:0);
    return {MAKEWORD(config.hotkey,mods),directKey,markerKey,quickShot,regionShot};
}

void setShortcutFields(const ShortcutValues& values){
    for(int i=0;i<5;++i)SendMessageW(stackItem(KeyField+i),HKM_SETHOTKEY,values[i],0);
}

void saveStackShortcuts(){
    ShortcutValues values{};
    std::array<GlobalKey,5> keys{};
    for(int i=0;i<5;++i){
        values[i]=WORD(SendMessageW(stackItem(KeyField+i),HKM_GETHOTKEY,0,0));
        keys[i]=checkedHotkey(values[i]);
    }
    hotkeys.replace(window,{{HotkeyAction::Replay,keys[0]},{HotkeyAction::Direct,keys[1]},
        {HotkeyAction::Marker,keys[2]},{HotkeyAction::QuickShot,keys[3]},{HotkeyAction::RegionShot,keys[4]}},[&]{
        // Commit the three legacy sections together, preserving unrelated preferences.
        const auto temp=settings.wstring()+L".keys-"+std::to_wstring(GetCurrentProcessId())+L".ini";
        WritePrivateProfileStringW(nullptr,nullptr,nullptr,settings.c_str());
        if(std::filesystem::exists(settings))std::filesystem::copy_file(settings,temp,std::filesystem::copy_options::overwrite_existing);
        try{
            auto put=[&](const wchar_t* section,const wchar_t* name,UINT value){
                if(!WritePrivateProfileStringW(section,name,std::to_wstring(value).c_str(),temp.c_str()))
                    throw std::runtime_error("无法保存快捷键 / Cannot save shortcuts");
            };
            put(L"Replay",L"Hotkey",keys[0].key);
            put(L"Replay",L"Modifiers",keys[0].modifiers);
            put(L"RecordingKeys",L"Toggle",values[1]);
            put(L"RecordingKeys",L"Marker",values[2]);
            put(L"Screenshots",L"Quick",values[3]);
            put(L"Screenshots",L"Region",values[4]);
            WritePrivateProfileStringW(nullptr,nullptr,nullptr,temp.c_str());
            if(!MoveFileExW(temp.c_str(),settings.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
                throw std::runtime_error("无法更新设置文件 / Cannot update settings");
        }catch(...){DeleteFileW(temp.c_str());throw;}
    });
    config.hotkey=keys[0].key;config.modifiers=keys[0].modifiers;
    directKey=values[1];markerKey=values[2];quickShot=values[3];regionShot=values[4];
    SendMessageW(controls.at(Hotkey),HKM_SETHOTKEY,values[0],0);
    const int ids[]={DirectKey,MarkerKey,910,911};
    for(int i=0;i<4;++i)SendDlgItemMessageW(pages[6],ids[i],HKM_SETHOTKEY,values[i+1],0);
    notify(compactLabel(L"快捷键已保存并生效",L"Shortcuts saved and active"));
}

void labelShortcutPages(){
    stackTextAt(FoldKeys,compactLabel(L"快捷键",L"Hotkeys"));
    stackTextAt(FoldQuick,compactLabel(L"快捷操作",L"Actions"));
    const wchar_t* labels[]={compactLabel(L"保存回放",L"Save replay"),compactLabel(L"开始 / 停止录屏",L"Record / stop"),
        compactLabel(L"录屏打点",L"Add marker"),compactLabel(L"全屏截图",L"Screenshot"),compactLabel(L"区域截图",L"Capture area")};
    for(int i=0;i<5;++i)stackTextAt(KeyLabel+i,labels[i]);
    stackTextAt(KeyHint,compactLabel(L"选中输入框，按下新的组合键",L"Select a field and press the shortcut"));
    stackTextAt(KeyFixed,compactLabel(L"固定按键  Ctrl + Shift + F7  性能监视\n                Ctrl + Shift + F9  经典浮窗",
        L"Fixed   Ctrl + Shift + F7   Performance HUD\n             Ctrl + Shift + F9   Classic HUD"));
    stackTextAt(KeySave,compactLabel(L"保存快捷键",L"Save shortcuts"));
    stackTextAt(KeyReset,compactLabel(L"恢复默认",L"Defaults"));
    stackTextAt(CompactMark,compactLabel(L"录屏打点",L"Add marker"));
    stackTextAt(RetroDesktop::QuickScreenshot,compactLabel(L"全屏截图",L"Screenshot"));
    stackTextAt(RetroDesktop::RegionScreenshot,compactLabel(L"区域截图",L"Capture area"));
    stackTextAt(Open,compactLabel(L"录像目录",L"Video folder"));
    stackTextAt(RetroDesktop::GameHistory,compactLabel(L"游戏记录",L"Game history"));
}
