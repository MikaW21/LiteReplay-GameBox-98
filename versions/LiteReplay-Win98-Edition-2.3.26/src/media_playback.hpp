#pragma once
#include "common.hpp"
#include "media_video_surface.hpp"
#include <mfplay.h>
#include <deque>
#include <mutex>
#include <optional>

namespace lr {
// The library preview and the separate player use the same MFPlay session logic.
class MediaPlayback {
    struct Event {MFP_EVENT_TYPE type;HRESULT result;ComPtr<IMFPMediaItem> item;};
    struct Events {std::mutex mutex;std::deque<Event> queue;};
    class Callback:public IMFPMediaPlayerCallback {
        std::atomic<ULONG> refs_{1};
        std::shared_ptr<Events> events_;
    public:
        explicit Callback(std::shared_ptr<Events> events):events_(std::move(events)){}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** value)override{
            if(!value)return E_POINTER;
            *value=nullptr;
            if(iid!=__uuidof(IUnknown)&&iid!=__uuidof(IMFPMediaPlayerCallback))return E_NOINTERFACE;
            *value=static_cast<IMFPMediaPlayerCallback*>(this);AddRef();return S_OK;
        }
        ULONG STDMETHODCALLTYPE AddRef()override{return ++refs_;}
        ULONG STDMETHODCALLTYPE Release()override{auto refs=--refs_;if(!refs)delete this;return refs;}
        void STDMETHODCALLTYPE OnMediaPlayerEvent(MFP_EVENT_HEADER* event)override{
            Event message{event->eEventType,event->hrEvent,{}};
            if(event->eEventType==MFP_EVENT_TYPE_MEDIAITEM_CREATED)
                message.item=reinterpret_cast<MFP_MEDIAITEM_CREATED_EVENT*>(event)->pMediaItem;
            std::lock_guard<std::mutex> lock(events_->mutex);
            if(events_->queue.size()<32)events_->queue.push_back(std::move(message));
        }
    };
    SoftwareMediaOutput output_;
    ComPtr<IMFPMediaPlayer> player_;
    ComPtr<Callback> callback_;
    std::shared_ptr<Events> events_;
    std::optional<LONGLONG> pending_;
    int previewVolume_=-1;
    LONGLONG duration_=0;
    bool ready_=false,playing_=false;

public:
    enum class Update { None, Ready, Ended };
    MediaPlayback()=default;
    MediaPlayback(const MediaPlayback&)=delete;
    MediaPlayback& operator=(const MediaPlayback&)=delete;
    ~MediaPlayback(){stop();}
    bool active()const{return player_.Get()!=nullptr;}
    void setPreviewVolume(int percent){
        previewVolume_=std::clamp(percent,0,100);
        // MFPlay volume is local to this media session. Silent media may have no audio service.
        if(ready_&&player_)player_->SetVolume(previewVolume_/100.f);
    }
    bool ready()const{return ready_;}
    bool playing()const{return playing_;}
    LONGLONG duration()const{return duration_;}
    void stop(){
        output_.detach();
        if(player_)player_->Shutdown();
        player_.Reset();callback_.Reset();events_.reset();output_.clear();pending_.reset();
        duration_=0;ready_=playing_=false;
    }
    void open(HWND target,const std::wstring& path,LONGLONG durationHint,std::optional<LONGLONG> start={}){
        stop();
        duration_=durationHint;pending_=start;
        events_=std::make_shared<Events>();callback_.Attach(new Callback(events_));
        try{
            output_.createPlayer(target,callback_.Get(),&player_);
            check(player_->CreateMediaItemFromURL(path.c_str(),FALSE,0,nullptr),"Open media");
        }catch(...){stop();throw;}
    }
    std::optional<LONGLONG> position()const{
        if(!ready_)return {};
        PROPVARIANT position{};
        const auto hr=player_->GetPosition(MFP_POSITIONTYPE_100NS,&position);
        const auto time=mediaTimeValue(position);PropVariantClear(&position);
        if(FAILED(hr))return {};
        return time;
    }
    SIZE size()const{return output_.size();}
    double displayAspect()const{return output_.displayAspect();}
    bool draw(HDC dc,const RECT& rect,COLORREF background=RGB(0,0,0))const{
        return output_.draw(dc,rect,background);
    }
    LONGLONG seek(LONGLONG time){
        if(!active())return 0;
        if(!ready_){pending_=time;return time;}
        if(duration_>0)time=std::clamp<LONGLONG>(time,0,duration_-1);
        PROPVARIANT target{};target.vt=VT_I8;target.hVal.QuadPart=time;
        output_.beginSeek();
        check(player_->SetPosition(MFP_POSITIONTYPE_100NS,&target),"Seek media");
        return time;
    }
    void play(){
        if(!ready_)return;
        // Stop first so the seek does not drain a second batch in the paused state.
        if(!playing_&&output_.drainedWhilePaused()){
            if(auto at=position()){
                check(player_->Stop(),"Reset paused media");
                seek(*at);
            }
        }
        check(player_->Play(),"Play media");playing_=true;
    }
    void pause(){
        if(!ready_)return;
        check(player_->Pause(),"Pause media");playing_=false;
    }
    Update pump(){
        if(!events_||!player_)return Update::None;
        std::deque<Event> events;
        {std::lock_guard<std::mutex> lock(events_->mutex);events.swap(events_->queue);}
        Update update=Update::None;
        for(auto& event:events){
            check(event.result,"Playback unavailable (check installed Windows codecs) / 播放失败，请检查 Windows 解码器");
            if(event.type==MFP_EVENT_TYPE_MEDIAITEM_CREATED){
                if(!event.item)throw std::runtime_error("Media item could not be opened");
                output_.attach(*event.item.Get());
                check(player_->SetMediaItem(event.item.Get()),"Set media item");
            }else if(event.type==MFP_EVENT_TYPE_MEDIAITEM_SET){
                output_.prepare();
                PROPVARIANT info{};
                if(SUCCEEDED(player_->GetDuration(MFP_POSITIONTYPE_100NS,&info))){
                    if(const auto actual=mediaTimeValue(info);actual>0)duration_=actual;
                }
                PropVariantClear(&info);
                ready_=true;
                if(previewVolume_>=0)setPreviewVolume(previewVolume_);
                if(pending_){seek(*pending_);pending_.reset();}
                play();update=Update::Ready;
            }else if(event.type==MFP_EVENT_TYPE_PLAYBACK_ENDED)return Update::Ended;
        }
        return update;
    }
};

inline void drawMediaBitmap(HDC dc,const RECT& rect,HBITMAP bitmap){
    BITMAP image{};
    if(!bitmap||!GetObjectW(bitmap,sizeof(image),&image)||image.bmWidth<=0||image.bmHeight<=0)return;
    const auto width=rect.right-rect.left,height=rect.bottom-rect.top;
    const double scale=std::min(double(width)/image.bmWidth,double(height)/image.bmHeight);
    const int wide=int(image.bmWidth*scale),high=int(image.bmHeight*scale);
    HDC memory=CreateCompatibleDC(dc);
    if(!memory)return;
    auto previous=SelectObject(memory,bitmap);
    SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,nullptr);
    StretchBlt(dc,rect.left+(width-wide)/2,rect.top+(height-high)/2,wide,high,memory,0,0,image.bmWidth,image.bmHeight,SRCCOPY);
    SelectObject(memory,previous);DeleteDC(memory);
}
}
