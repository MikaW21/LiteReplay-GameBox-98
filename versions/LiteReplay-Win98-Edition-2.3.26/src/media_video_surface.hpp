#pragma once
#include "common.hpp"
#include <mfapi.h>
#include <mfidl.h>
#include <mfplay.h>
#include <mutex>

namespace lr {
// The sample grabber supplies NV12. Keep the presentation clock shared with
// the audio renderer, but schedule by PTS here: the default grabber can take
// one coarse timer tick per sample even when it is already behind.
class MediaVideoSurface final:public IMFSampleGrabberSinkCallback {
    std::atomic<ULONG> refs_{1};
    const bool live_;
    std::atomic<HWND> target_;
    const SIZE size_,limit_;
    const double pixelAspect_;
    int stride_=0,codedHeight_=0;
    bool bt709_=false,fullRange_=false;

    // The producer only replaces the pending frame. The UI owns the other
    // buffer throughout conversion and StretchDIBits, without holding mutex_.
    std::mutex mutex_;
    std::vector<BYTE> pending_,front_;
    bool pendingReady_=false,paused_=false,drained_=false;
    LONGLONG lastTime_=-1;
    std::atomic<uint64_t> epoch_{0};
    ComPtr<IMFPresentationClock> clock_;
    HANDLE timer_=nullptr;

    BITMAPINFO bitmap_{};
    std::vector<BYTE> pixels_;
    std::vector<int> columns_;
    bool received_=false;

    // Check for a seek, pause or shutdown between short waits. No presentation
    // clock method is called under the frame lock. A stalled clock must never
    // keep MF waiting for a callback during a state change.
    bool due(IMFPresentationClock& clock,uint64_t epoch,LONGLONG time,LONGLONG& now){
        ULONGLONG changed=GetTickCount64();
        LONGLONG previous=-1;
        while(epoch==epoch_.load()){
            if(FAILED(clock.GetTime(&now)))return false;
            if(now<0||time<=now||time-now<=10000)return true;
            if(now!=previous){previous=now;changed=GetTickCount64();}
            else if(GetTickCount64()-changed>=100)return false;
            LARGE_INTEGER delay{};
            delay.QuadPart=-std::min<LONGLONG>(time-now-5000,150000);
            if(timer_&&SetWaitableTimer(timer_,&delay,0,nullptr,nullptr,FALSE))
                WaitForSingleObject(timer_,25);
            else Sleep(1);
        }
        return false;
    }

    void convert(const BYTE* data,int stride,int codedHeight,int width,int height){
        if(width!=bitmap_.bmiHeader.biWidth){
            for(int x=0;x<width;++x)columns_[x]=x*size_.cx/width;
        }
        bitmap_.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB};
        const int rv=bt709_?(fullRange_?403:459):(fullRange_?359:409);
        const int gu=bt709_?(fullRange_?48:55):(fullRange_?88:100);
        const int gv=bt709_?(fullRange_?120:136):(fullRange_?183:208);
        const int bu=bt709_?(fullRange_?475:541):(fullRange_?454:516);
        auto channel=[](int value){return BYTE(std::clamp((value+128)>>8,0,255));};
        for(int y=0;y<height;++y){
            const int sourceY=y*size_.cy/height;
            const auto* luma=data+size_t(sourceY)*stride;
            const auto* chroma=data+size_t(codedHeight+sourceY/2)*stride;
            auto* dest=pixels_.data()+size_t(y)*width*4;
            for(int x=0;x<width;++x){
                const int sourceX=columns_[x],uv=sourceX&~1;
                const int u=chroma[uv]-128,v=chroma[uv+1]-128;
                const int lum=fullRange_?256*luma[sourceX]:298*std::max(0,int(luma[sourceX])-16);
                dest[4*x]=channel(lum+bu*u);
                dest[4*x+1]=channel(lum-gu*u-gv*v);
                dest[4*x+2]=channel(lum+rv*v);
                dest[4*x+3]=0;
            }
        }
        received_=true;
    }

    SIZE scaled(int w,int h)const{
        const double scale=std::min({1.,double(std::min<int>(w,limit_.cx))/size_.cx,
            double(std::min<int>(h,limit_.cy))/size_.cy});
        return {std::max(1L,LONG(size_.cx*scale)),std::max(1L,LONG(size_.cy*scale))};
    }

    void clockState(bool paused,bool reset){
        std::lock_guard<std::mutex> lock(mutex_);
        ++epoch_;paused_=paused;
        if(reset){pendingReady_=false;lastTime_=-1;drained_=false;}
    }
public:
    MediaVideoSurface(HWND target,SIZE size,double pixelAspect,SIZE limit={1280,720}):
        live_(target!=nullptr),target_(target),size_(size),limit_(limit),pixelAspect_(pixelAspect){
        const SIZE maximum=scaled(limit.cx,limit.cy);
        pixels_.resize(size_t(maximum.cx)*maximum.cy*4);
        columns_.resize(maximum.cx);
        if(live_){
            // High-resolution waitable timer on Windows 10 1803 and later.
            timer_=CreateWaitableTimerExW(nullptr,nullptr,0x00000002,TIMER_ALL_ACCESS);
            if(!timer_)timer_=CreateWaitableTimerW(nullptr,FALSE,nullptr);
        }
    }
    ~MediaVideoSurface(){if(timer_)CloseHandle(timer_);}
    void setFormat(int stride,int codedHeight,bool bt709,bool fullRange){
        if(stride<size_.cx||stride%2||codedHeight<size_.cy||codedHeight%2||stride>32768||codedHeight>16384)
            throw std::runtime_error("The decoder returned an unsupported video layout / 解码器返回了不支持的画面布局");
        std::lock_guard<std::mutex> lock(mutex_);
        if(live_){
            const size_t bytes=size_t((size_.cx+1)&~1)*(size_.cy+(size_.cy+1)/2);
            pending_.resize(bytes);front_.resize(bytes);
        }
        stride_=stride;codedHeight_=codedHeight;bt709_=bt709;fullRange_=fullRange;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out)override{
        if(!out)return E_POINTER;
        *out=nullptr;
        if(iid!=__uuidof(IUnknown)&&iid!=__uuidof(IMFClockStateSink)&&iid!=__uuidof(IMFSampleGrabberSinkCallback))
            return E_NOINTERFACE;
        *out=static_cast<IMFSampleGrabberSinkCallback*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef()override{return ++refs_;}
    ULONG STDMETHODCALLTYPE Release()override{auto refs=--refs_;if(!refs)delete this;return refs;}
    HRESULT STDMETHODCALLTYPE OnClockStart(MFTIME,LONGLONG at)override{
        clockState(false,at!=INT64_MAX);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnClockStop(MFTIME)override{clockState(true,true);return S_OK;}
    HRESULT STDMETHODCALLTYPE OnClockPause(MFTIME)override{clockState(true,false);return S_OK;}
    HRESULT STDMETHODCALLTYPE OnClockRestart(MFTIME)override{clockState(false,false);return S_OK;}
    HRESULT STDMETHODCALLTYPE OnClockSetRate(MFTIME,float)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnSetPresentationClock(IMFPresentationClock* clock)override{
        ComPtr<IMFPresentationClock> next(clock);
        std::lock_guard<std::mutex> lock(mutex_);
        ++epoch_;
        if(!clock||target_)clock_.Swap(next);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnShutdown()override{detach();return S_OK;}
    HRESULT STDMETHODCALLTYPE OnProcessSample(REFGUID,DWORD,LONGLONG time,LONGLONG duration,const BYTE* data,DWORD size)override{
        if(!data)return S_OK;
        std::unique_lock<std::mutex> lock(mutex_);
        if(!stride_)return S_OK;
        int stride=stride_,codedHeight=codedHeight_;
        const int pitch=(size_.cx+1)&~1;
        const int rows=size_.cy+(size_.cy+1)/2;
        if(size<size_t(stride)*codedHeight*3/2){
            // Contiguous MF buffers can omit the negotiated row padding.
            if(size!=size_t(pitch)*rows)return S_OK;
            stride=pitch;codedHeight=size_.cy;
        }
        if(!live_){
            // Hover and paused thumbnails are decoded once on their own worker.
            const SIZE out=scaled(limit_.cx,limit_.cy);
            convert(data,stride,codedHeight,out.cx,out.cy);
            return S_OK;
        }
        if(!target_)return S_OK;
        if(paused_){drained_=true;return S_OK;}
        const auto epoch=epoch_.load();
        auto clock=clock_;
        lock.unlock();
        LONGLONG now=time;
        if(clock&&!due(*clock.Get(),epoch,time,now))return S_OK;
        lock.lock();
        if(epoch!=epoch_.load()||paused_||!target_||time<lastTime_)return S_OK;
        // Catch up after a slow decode, without starving the preview under load.
        if(lastTime_>=0&&time>=0&&now>time&&now-time>std::max<LONGLONG>(duration,200000)
            &&time-lastTime_<1000000)return S_OK;
        if(stride==pitch&&codedHeight==size_.cy)memcpy(pending_.data(),data,pending_.size());
        else for(int row=0;row<rows;++row){
            const int source=row<size_.cy?row:row-size_.cy+codedHeight;
            memcpy(pending_.data()+size_t(row)*pitch,data+size_t(source)*stride,pitch);
        }
        lastTime_=time;pendingReady_=true;
        lock.unlock();
        if(auto target=target_.load())InvalidateRect(target,nullptr,FALSE);
        return S_OK;
    }
    // MFPlay updates GetPosition immediately, before the old sink has drained.
    // Reject those samples until the clock starts at the requested position.
    void beginSeek(){clockState(true,true);}
    bool drainedWhilePaused(){
        std::lock_guard<std::mutex> lock(mutex_);
        return paused_&&drained_;
    }
    void detach(){
        target_=nullptr;
        OnSetPresentationClock(nullptr);
    }
    SIZE sourceSize()const{return size_;}
    double displayAspect()const{return double(size_.cx)*pixelAspect_/size_.cy;}
    bool draw(HDC dc,const RECT& rect,COLORREF background=CLR_INVALID){
        const int width=rect.right-rect.left,height=rect.bottom-rect.top;
        if(width<=0||height<=0)return false;
        const double aspect=displayAspect();
        const int w=std::max(1,int(std::min<double>(width,height*aspect)));
        const int h=std::max(1,int(std::min<double>(height,width/aspect)));
        if(live_){
            bool fresh=false;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if(pendingReady_){
                    front_.swap(pending_);pendingReady_=false;fresh=true;
                }
            }
            const auto out=scaled(w,h);
            if(fresh||(received_&&(bitmap_.bmiHeader.biWidth!=out.cx||-bitmap_.bmiHeader.biHeight!=out.cy)))
                convert(front_.data(),(size_.cx+1)&~1,size_.cy,out.cx,out.cy);
        }
        if(!received_)return false;
        const LONG left=rect.left+(width-w)/2,top=rect.top+(height-h)/2;
        // Never erase the displayed frame. Only the letterbox bars need a fill.
        if(background!=CLR_INVALID&&(w!=width||h!=height)){
            const auto old=SetDCBrushColor(dc,background);
            auto fill=[&](RECT bar){
                if(!IsRectEmpty(&bar))FillRect(dc,&bar,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            };
            fill({rect.left,rect.top,rect.right,top});
            fill({rect.left,top+h,rect.right,rect.bottom});
            fill({rect.left,top,left,top+h});
            fill({left+w,top,rect.right,top+h});
            SetDCBrushColor(dc,old);
        }
        SetStretchBltMode(dc,COLORONCOLOR);
        StretchDIBits(dc,left,top,w,h,0,0,bitmap_.bmiHeader.biWidth,-bitmap_.bmiHeader.biHeight,
            pixels_.data(),&bitmap_,DIB_RGB_COLORS,SRCCOPY);
        return true;
    }
};

inline LONGLONG mediaTimeValue(const PROPVARIANT& time){
    if(time.vt==VT_I8)return std::max<LONGLONG>(0,time.hVal.QuadPart);
    if(time.vt==VT_UI8&&time.uhVal.QuadPart<=uint64_t(INT64_MAX))return LONGLONG(time.uhVal.QuadPart);
    return 0;
}

// All playback views keep MF's audio renderer and use GDI for the video surface.
class SoftwareMediaOutput {
    HMODULE playerModule_=nullptr,foundation_=nullptr,platform_=nullptr;
    ComPtr<MediaVideoSurface> surface_;
    ComPtr<IMFActivate> sink_;
    HWND target_=nullptr;

    static UINT64 streamNumber(IMFPMediaItem& item,DWORD index,const GUID& key){
        PROPVARIANT property{};
        UINT64 result=0;
        if(SUCCEEDED(item.GetStreamAttribute(index,key,&property))&&property.vt==VT_UI8)
            result=property.uhVal.QuadPart;
        PropVariantClear(&property);
        return result;
    }
public:
    SoftwareMediaOutput()=default;
    SoftwareMediaOutput(const SoftwareMediaOutput&)=delete;
    SoftwareMediaOutput& operator=(const SoftwareMediaOutput&)=delete;
    ~SoftwareMediaOutput(){
        clear();
        for(auto module:{playerModule_,platform_,foundation_})if(module)FreeLibrary(module);
    }
    void createPlayer(HWND target,IMFPMediaPlayerCallback* callback,IMFPMediaPlayer** player){
        if(!playerModule_)playerModule_=LoadLibraryExW(L"mfplay.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!playerModule_)throw std::runtime_error("Windows Media Foundation is unavailable / Windows 媒体基础不可用");
        using Create=HRESULT(WINAPI*)(LPCWSTR,BOOL,MFP_CREATION_OPTIONS,IMFPMediaPlayerCallback*,HWND,IMFPMediaPlayer**);
        const auto create=reinterpret_cast<Create>(GetProcAddress(playerModule_,"MFPCreateMediaPlayer"));
        if(!create)throw std::runtime_error("MFPlay is unavailable");
        check(create(nullptr,FALSE,MFP_OPTION_NO_REMOTE_DESKTOP_OPTIMIZATION,callback,nullptr,player),"Create media playback");
        target_=target;
    }
    void attach(IMFPMediaItem& item){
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
            surface_.Attach(new MediaVideoSurface(target_,{LONG(width),LONG(height)},ratio));
            check(createSink(decoded.Get(),surface_.Get(),&sink_),"Create software video output");
            // With no audio renderer a clockless sink can make the whole session
            // run as fast as decoding. Keep MF scheduling for those files.
            BOOL audio=FALSE,selected=FALSE;
            if(SUCCEEDED(item.HasAudio(&audio,&selected))&&audio&&selected)
                check(sink_->SetUINT32(MF_SAMPLEGRABBERSINK_IGNORE_CLOCK,TRUE),"Set timestamp-based video scheduling");
            check(item.SetStreamSink(index,sink_.Get()),"Attach software video output");
            check(item.SetStreamSelection(index,TRUE),"Select video stream");
        }
    }
    void prepare(){
        if(!sink_)return;
        ComPtr<IMFMediaSink> sink;check(sink_->ActivateObject(IID_PPV_ARGS(&sink)),"Read software video sink");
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
    void beginSeek(){if(surface_)surface_->beginSeek();}
    bool drainedWhilePaused()const{return surface_&&surface_->drainedWhilePaused();}
    void detach(){if(surface_)surface_->detach();}
    void clear(){detach();sink_.Reset();surface_.Reset();target_=nullptr;}
    SIZE size()const{return surface_?surface_->sourceSize():SIZE{};}
    double displayAspect()const{return surface_?surface_->displayAspect():0.0;}
    bool draw(HDC dc,const RECT& rect,COLORREF background)const{
        return surface_&&surface_->draw(dc,rect,background);
    }
};
}
