// Capture commands run on the UI thread. The disk writer only posts its result.
constexpr UINT DirectCompleted=WM_APP+5;
ULONGLONG directBegan=0;
int directGame=0;
struct DirectResult {
    games::Context context;
    std::wstring path;
    std::string error;
};
std::mutex directResultMutex;
std::optional<DirectResult> directResult;

void stopUnusedCapture(){
    if(engine&&!replayRequested&&!directPending&&engine->running()){
        captureStopping=true;
        engine->stop();
    }
}
bool captureBusyStopping(){
    if(!engine->running())captureStopping=false;
    return captureStopping||games::restarting;
}
void beginReplay(bool automatic){
    if(replayRequested||captureBusyStopping())return;
    engine->setReplayBufferEnabled(true);
    if(!engine->running())games::start();
    else games::selectReplayGame();
    replayRequested=true;
    autoReplayOwned=automatic;
    lr_editor::setCaptureActive(true);
}
void endReplay(){
    replayRequested=false;
    autoReplayOwned=false;
    games::restarting=false;
    games::profileDirty=false;
    engine->setReplayBufferEnabled(false);
    stopUnusedCapture();
}
void syncGameReplay(){
    if(!engine||games::shuttingDown)return;
    int game=games::active;
    if(!game||!autoGameReplay){
        handledGame=0;
        if(autoReplayOwned)endReplay();
        return;
    }
    if(games::manualGame>=0||handledGame==game||captureBusyStopping())return;
    handledGame=game;
    if(!replayRequested){
        beginReplay(true);
        games::event(game,tr("game.auto_started"),games::EventCue::Profile);
    }
}
void toggleReplay(){
    if(!engine)return;
    if(replayRequested){
        handledGame=games::active; // A manual stop lasts for this game session.
        endReplay();
    }else if(!captureBusyStopping()){
        if(!engine->running())apply();
        games::scan(false);
        beginReplay(false);
    }
}
const wchar_t* directLabel(){
    if(!directPending)return tr("direct.start");
    return tr(engine&&engine->directActive()&&!engine->directStopping()?"direct.stop":"direct.finishing");
}
bool directActionEnabled(){
    if(!engine||captureBusyStopping())return false;
    return !directPending||(engine->directActive()&&!engine->directStopping());
}
void toggleDirect(){
    if(!directActionEnabled())return;
    if(directPending){engine->stopDirect();return;}
    games::scan();
    if(captureBusyStopping())return;
    auto output=games::effective();
    auto context=games::current();
    recovery::rememberRecordingFolder();
    HWND owner=window;
    engine->setReplayBufferEnabled(replayRequested);
    engine->startDirect(output,[owner,context](const std::wstring& path,const std::string& error){
        {
            std::lock_guard<std::mutex> lock(directResultMutex);
            directResult=DirectResult{context,path,error};
        }
        PostMessageW(owner,DirectCompleted,0,0);
    },";game="+std::to_string(context.game)+";visit="+std::to_string(context.visit));
    directPending=true;
    directGame=context.game;
    directBegan=GetTickCount64();
    try{if(!engine->running())games::start();}
    catch(...){engine->stopDirect();throw;}
    lr_editor::setCaptureActive(true);
}
void markDirect(){
    const auto time=engine?engine->markDirect():std::nullopt;
    if(!time){notify(tr("direct.no_marker"));return;}
    const auto message=std::wstring(tr("direct.marker_added"))+L" "+recordingMarkerTime(*time);
    if(games::eventWindows)games::event(directGame,message,games::EventCue::Marker);
    else notify(message);
}
void finishDirect(){
    std::optional<DirectResult> result;
    {
        std::lock_guard<std::mutex> lock(directResultMutex);
        result.swap(directResult);
    }
    if(!result)return;
    directPending=false;
    stopUnusedCapture();
    if(!result->path.empty()){
        try{
            games::recordMedia(result->path,games::MediaKind::Recording,result->context);
            if(result->error.empty())games::event(result->context.game,tr("direct.saved"),games::EventCue::Replay);
        }catch(const std::exception& e){
            logLine(std::string("Recording library: ")+e.what());
            if(!games::shuttingDown)notify(tr("lib.auto_failed"));
        }
    }
    if(!result->error.empty()){
        logLine("Direct recording: "+result->error);
        if(!games::shuttingDown)notify(std::wstring(tr("direct.error"))+wide(result->error));
    }
}
