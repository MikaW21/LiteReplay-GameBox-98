#pragma once
#include "common.hpp"
#include <mfapi.h>
#include <mfidl.h>
#include <mfplay.h>
#include <mutex>

namespace lr {
// Convert presentation-clocked NV12 frames to a bounded RGB preview for GDI.
class MediaVideoSurface final:public IMFSampleGrabberSinkCallback {
    std::atomic<ULONG> refs_{1};
    std::atomic<HWND> target_;
    const SIZE size_;
    const double pixelAspect_;
    BITMAPINFO bitmap_{};
    mutable std::mutex mutex_;
    std::vector<BYTE> pixels_;
    int stride_=0,codedHeight_=0;
    bool bt709_=false,fullRange_=false;
    bool received_=false;
public:
    MediaVideoSurface(HWND target,SIZE size,double pixelAspect,SIZE limit={1280,720}):target_(target),size_(size),pixelAspect_(pixelAspect){
        const double scale=std::min({1.,double(limit.cx)/size.cx,double(limit.cy)/size.cy});
        const auto width=std::max(1L,LONG(size.cx*scale)),height=std::max(1L,LONG(size.cy*scale));
        bitmap_.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB};
        pixels_.resize(size_t(width)*height*4);
    }
    void setFormat(int stride,int codedHeight,bool bt709,bool fullRange){
        if(stride<size_.cx||stride%2||codedHeight<size_.cy||codedHeight%2||stride>32768||codedHeight>16384)
            throw std::runtime_error("The decoder returned an unsupported video layout / 解码器返回了不支持的画面布局");
        std::lock_guard<std::mutex> lock(mutex_);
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
    HRESULT STDMETHODCALLTYPE OnClockStart(MFTIME,LONGLONG)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnClockStop(MFTIME)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnClockPause(MFTIME)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnClockRestart(MFTIME)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnClockSetRate(MFTIME,float)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnSetPresentationClock(IMFPresentationClock*)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnShutdown()override{return S_OK;}
    HRESULT STDMETHODCALLTYPE OnProcessSample(REFGUID,DWORD,LONGLONG,LONGLONG,const BYTE* data,DWORD size)override{
        if(!data)return S_OK;
        {
            std::unique_lock<std::mutex> lock(mutex_,std::try_to_lock);
            if(!lock.owns_lock())return S_OK; // Keep the audio clock moving while a previous frame is painted.
            const size_t lumaSize=size_t(stride_)*codedHeight_;
            if(!stride_||size<lumaSize+lumaSize/2)return S_OK;
            const int width=bitmap_.bmiHeader.biWidth,height=-bitmap_.bmiHeader.biHeight;
            const int rv=bt709_?(fullRange_?403:459):(fullRange_?359:409);
            const int gu=bt709_?(fullRange_?48:55):(fullRange_?88:100);
            const int gv=bt709_?(fullRange_?120:136):(fullRange_?183:208);
            const int bu=bt709_?(fullRange_?475:541):(fullRange_?454:516);
            auto channel=[](int value){return BYTE(std::clamp((value+128)>>8,0,255));};
            for(int y=0;y<height;++y){
                const int sourceY=y*size_.cy/height;
                const auto* luma=data+size_t(sourceY)*stride_;
                const auto* chroma=data+lumaSize+size_t(sourceY/2)*stride_;
                auto* dest=pixels_.data()+size_t(y)*width*4;
                for(int x=0;x<width;++x){
                    const int sourceX=x*size_.cx/width;
                    const int uv=sourceX&~1;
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
        if(auto target=target_.load())InvalidateRect(target,nullptr,FALSE);
        return S_OK;
    }
    void detach(){target_=nullptr;}
    SIZE sourceSize()const{return size_;}
    double displayAspect()const{return double(size_.cx)*pixelAspect_/size_.cy;}
    void draw(HDC dc,const RECT& rect)const{
        std::lock_guard<std::mutex> lock(mutex_);
        if(!received_)return;
        const int width=rect.right-rect.left,height=rect.bottom-rect.top;
        const double displayWidth=size_.cx*pixelAspect_;
        const double scale=std::min(width/displayWidth,double(height)/size_.cy);
        const int w=int(displayWidth*scale),h=int(size_.cy*scale);
        SetStretchBltMode(dc,COLORONCOLOR);
        StretchDIBits(dc,rect.left+(width-w)/2,rect.top+(height-h)/2,w,h,0,0,
            bitmap_.bmiHeader.biWidth,-bitmap_.bmiHeader.biHeight,
            pixels_.data(),&bitmap_,DIB_RGB_COLORS,SRCCOPY);
    }
};

inline LONGLONG mediaTimeValue(const PROPVARIANT& time){
    if(time.vt==VT_I8)return std::max<LONGLONG>(0,time.hVal.QuadPart);
    if(time.vt==VT_UI8&&time.uhVal.QuadPart<=uint64_t(INT64_MAX))return LONGLONG(time.uhVal.QuadPart);
    return 0;
}

// All playback views opt out of the default D3D9 video renderer. MF still schedules
// audio and video on its normal presentation clock while GDI paints the video surface.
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
    void detach(){if(surface_)surface_->detach();}
    void clear(){detach();sink_.Reset();surface_.Reset();target_=nullptr;}
    SIZE size()const{return surface_?surface_->sourceSize():SIZE{};}
    double displayAspect()const{return surface_?surface_->displayAspect():0.0;}
    void draw(HDC dc,const RECT& rect)const{if(surface_)surface_->draw(dc,rect);}
};
}
