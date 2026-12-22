#pragma once
#include "common.hpp"
#include <mfapi.h>
#include <mfidl.h>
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
    MediaVideoSurface(HWND target,SIZE size,double pixelAspect):target_(target),size_(size),pixelAspect_(pixelAspect){
        const double scale=std::min({1.,1280.0/size.cx,720.0/size.cy});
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
}
