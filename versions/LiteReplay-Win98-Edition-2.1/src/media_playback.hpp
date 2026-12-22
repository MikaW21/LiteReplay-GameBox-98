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
    HMODULE module_=nullptr,foundation_=nullptr,platform_=nullptr;
    ComPtr<MediaVideoSurface> surface_;
    ComPtr<IMFActivate> videoSink_;
    HWND softwareTarget_=nullptr;
    ComPtr<IMFPMediaPlayer> player_;
    ComPtr<Callback> callback_;
    std::shared_ptr<Events> events_;
    std::optional<LONGLONG> pending_;
    LONGLONG duration_=0;
    bool ready_=false,playing_=false;

    static LONGLONG value(const PROPVARIANT& time){
        if(time.vt==VT_I8)return std::max<LONGLONG>(0,time.hVal.QuadPart);
        if(time.vt==VT_UI8&&time.uhVal.QuadPart<=uint64_t(INT64_MAX))return LONGLONG(time.uhVal.QuadPart);
        return 0;
    }
    static UINT64 streamNumber(IMFPMediaItem& item,DWORD index,const GUID& key){
        PROPVARIANT property{};
        UINT64 result=0;
        if(SUCCEEDED(item.GetStreamAttribute(index,key,&property))&&property.vt==VT_UI8)
            result=property.uhVal.QuadPart;
        PropVariantClear(&property);
        return result;
    }
    void setSoftwareFrames(IMFPMediaItem& item){
        if(!foundation_)foundation_=LoadLibraryExW(L"mf.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!platform_)platform_=LoadLibraryExW(L"mfplat.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!foundation_||!platform_)throw std::runtime_error("Windows Media Foundation is unavailable");
        const auto createType=reinterpret_cast<decltype(&MFCreateMediaType)>(GetProcAddress(platform_,"MFCreateMediaType"));
        const auto createSink=reinterpret_cast<decltype(&MFCreateSampleGrabberSinkActivate)>(
            GetProcAddress(foundation_,"MFCreateSampleGrabberSinkActivate"));
        if(!createType||!createSink)throw std::runtime_error("Windows software video output is unavailable");

        DWORD count=0;check(item.GetNumberOfStreams(&count),"Read media streams");
        for(DWORD index=0;index<count;++index){
            PROPVARIANT type{};
            const auto hr=item.GetStreamAttribute(index,MF_MT_MAJOR_TYPE,&type);
            const bool video=SUCCEEDED(hr)&&type.vt==VT_CLSID&&type.puuid&&*type.puuid==MFMediaType_Video;
            PropVariantClear(&type);
            if(!video)continue;
            if(surface_){check(item.SetStreamSelection(index,FALSE),"Deselect additional video stream");continue;}
            const UINT64 dimensions=streamNumber(item,index,MF_MT_FRAME_SIZE);
            const UINT32 width=UINT32(dimensions>>32),height=UINT32(dimensions);
            if(!width||!height||width>16384||height>16384||uint64_t(width)*height>32*1024*1024)
                throw std::runtime_error("Unknown or unsupported video dimensions / 无法读取或处理视频尺寸");
            const UINT64 aspect=streamNumber(item,index,MF_MT_PIXEL_ASPECT_RATIO);
            const double ratio=UINT32(aspect)&&UINT32(aspect>>32)?double(UINT32(aspect>>32))/UINT32(aspect):1.0;
            ComPtr<IMFMediaType> decoded;
            check(createType(&decoded),"Create software video type");
            check(decoded->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video),"Set video type");
            check(decoded->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_NV12),"Set NV12 video format");
            surface_.Attach(new MediaVideoSurface(softwareTarget_,{LONG(width),LONG(height)},ratio));
            check(createSink(decoded.Get(),surface_.Get(),&videoSink_),"Create software video output");
            check(item.SetStreamSink(index,videoSink_.Get()),"Attach software video output");
            check(item.SetStreamSelection(index,TRUE),"Select video stream");
        }
    }
    void readSoftwareFormat(){
        if(!videoSink_)return;
        ComPtr<IMFMediaSink> sink;check(videoSink_->ActivateObject(IID_PPV_ARGS(&sink)),"Read software video sink");
        ComPtr<IMFStreamSink> stream;check(sink->GetStreamSinkByIndex(0,&stream),"Read software video stream");
        ComPtr<IMFMediaTypeHandler> handler;check(stream->GetMediaTypeHandler(&handler),"Read software video format");
        ComPtr<IMFMediaType> decoded;check(handler->GetCurrentMediaType(&decoded),"Read negotiated video type");
        UINT64 dimensions=0;check(decoded->GetUINT64(MF_MT_FRAME_SIZE,&dimensions),"Read decoded frame dimensions");
        UINT32 stride=UINT32(dimensions>>32),matrix=MFVideoTransferMatrix_Unknown,range=MFNominalRange_Unknown;
        if(FAILED(decoded->GetUINT32(MF_MT_DEFAULT_STRIDE,&stride)))stride=UINT32(dimensions>>32);
        decoded->GetUINT32(MF_MT_YUV_MATRIX,&matrix);decoded->GetUINT32(MF_MT_VIDEO_NOMINAL_RANGE,&range);
        surface_->setFormat(INT32(stride),int(UINT32(dimensions)),
            matrix==MFVideoTransferMatrix_BT709||(matrix==MFVideoTransferMatrix_Unknown&&UINT32(dimensions>>32)>=1280),
            range==MFNominalRange_0_255);
    }
public:
    enum class Update { None, Ready, Ended };
    enum class Output { Native, Software };
    MediaPlayback()=default;
    MediaPlayback(const MediaPlayback&)=delete;
    MediaPlayback& operator=(const MediaPlayback&)=delete;
    ~MediaPlayback(){
        stop();
        for(auto module:{module_,platform_,foundation_})if(module)FreeLibrary(module);
    }
    bool active()const{return player_.Get()!=nullptr;}
    bool ready()const{return ready_;}
    bool playing()const{return playing_;}
    LONGLONG duration()const{return duration_;}
    void stop(){
        if(surface_)surface_->detach();
        if(player_)player_->Shutdown();
        player_.Reset();callback_.Reset();events_.reset();videoSink_.Reset();surface_.Reset();pending_.reset();softwareTarget_=nullptr;
        duration_=0;ready_=playing_=false;
    }
    void open(HWND target,const std::wstring& path,LONGLONG durationHint,std::optional<LONGLONG> start={},
              Output output=Output::Native){
        stop();
        if(!module_)module_=LoadLibraryW(L"mfplay.dll");
        if(!module_)throw std::runtime_error("Windows Media Foundation is unavailable / Windows 媒体基础不可用");
        using Create=HRESULT(WINAPI*)(LPCWSTR,BOOL,MFP_CREATION_OPTIONS,IMFPMediaPlayerCallback*,HWND,IMFPMediaPlayer**);
        const auto create=reinterpret_cast<Create>(GetProcAddress(module_,"MFPCreateMediaPlayer"));
        if(!create)throw std::runtime_error("MFPlay is unavailable");
        duration_=durationHint;pending_=start;
        if(output==Output::Software)softwareTarget_=target;
        events_=std::make_shared<Events>();callback_.Attach(new Callback(events_));
        try{
            check(create(nullptr,FALSE,softwareTarget_?MFP_OPTION_NO_REMOTE_DESKTOP_OPTIMIZATION:0,
                callback_.Get(),softwareTarget_?nullptr:target,&player_),"Create media playback");
            check(player_->CreateMediaItemFromURL(path.c_str(),FALSE,0,nullptr),"Open media");
        }catch(...){stop();throw;}
    }
    std::optional<LONGLONG> position()const{
        if(!ready_)return {};
        PROPVARIANT position{};
        const auto hr=player_->GetPosition(MFP_POSITIONTYPE_100NS,&position);
        const auto time=value(position);PropVariantClear(&position);
        if(FAILED(hr))return {};
        return time;
    }
    SIZE size()const{
        SIZE size{};
        if(ready_)player_->GetNativeVideoSize(&size,nullptr);
        return size;
    }
    void paint()const{if(player_)player_->UpdateVideo();}
    void draw(HDC dc,const RECT& rect)const{if(surface_)surface_->draw(dc,rect);}
    LONGLONG seek(LONGLONG time){
        if(!active())return 0;
        if(!ready_){pending_=time;return time;}
        if(duration_>0)time=std::clamp<LONGLONG>(time,0,duration_-1);
        PROPVARIANT target{};target.vt=VT_I8;target.hVal.QuadPart=time;
        check(player_->SetPosition(MFP_POSITIONTYPE_100NS,&target),"Seek media");
        return time;
    }
    void play(){
        if(!ready_)return;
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
                if(softwareTarget_)setSoftwareFrames(*event.item.Get());
                check(player_->SetMediaItem(event.item.Get()),"Set media item");
            }else if(event.type==MFP_EVENT_TYPE_MEDIAITEM_SET){
                readSoftwareFormat();
                PROPVARIANT info{};
                if(SUCCEEDED(player_->GetDuration(MFP_POSITIONTYPE_100NS,&info))){
                    if(const auto actual=value(info);actual>0)duration_=actual;
                }
                PropVariantClear(&info);
                ready_=true;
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
