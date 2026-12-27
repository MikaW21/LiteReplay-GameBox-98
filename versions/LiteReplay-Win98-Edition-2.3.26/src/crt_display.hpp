#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace lr {

// A top-down BGRA DIB that can be filled by GDI and then sampled in display coordinates.
class CrtSurface {
    HDC dc_{};
    HBITMAP bitmap_{};
    HGDIOBJ previous_{};
    uint32_t* pixels_{};
    int width_{},height_{};
public:
    CrtSurface()=default;
    CrtSurface(const CrtSurface&)=delete;
    CrtSurface& operator=(const CrtSurface&)=delete;
    ~CrtSurface(){clear();}
    void clear(){
        if(previous_)SelectObject(dc_,previous_);
        if(bitmap_)DeleteObject(bitmap_);
        if(dc_)DeleteDC(dc_);
        previous_=nullptr;bitmap_=nullptr;dc_=nullptr;pixels_=nullptr;width_=height_=0;
    }
    bool create(HDC reference,int width,int height){
        clear();
        if(width<1||height<1)return false;
        BITMAPINFO info{};
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        void* bits=nullptr;
        dc_=CreateCompatibleDC(reference);
        if(dc_)bitmap_=CreateDIBSection(dc_,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(bitmap_)previous_=SelectObject(dc_,bitmap_);
        if(!previous_||previous_==HGDI_ERROR){previous_=nullptr;clear();return false;}
        width_=width;height_=height;pixels_=static_cast<uint32_t*>(bits);return true;
    }
    HDC dc()const{return dc_;}
    int width()const{return width_;}
    int height()const{return height_;}
    uint32_t* line(int y)const{return pixels_+size_t(y)*width_;}
};

class CrtDisplay {
    CrtSurface glass_,scanMask_;
    int requestedWidth_{},requestedHeight_{};
    static constexpr float pi=3.14159265358979323846f;
    static int beamPitch(int height){return std::clamp((height+260)/520,2,6);}
    static unsigned beamEnergy(int phase,int pitch){
        const float angle=2*pi*(phase+.5f)/pitch;
        const float beam=.5f+.5f*std::cos(angle-pi/pitch);
        return static_cast<unsigned>(32*beam);
    }
    static unsigned blendChannels(unsigned a,unsigned b,unsigned fraction){
        // Guard bytes between channels keep the two weighted sums independent.
        const unsigned rb=((a&0xff00ff)*(256-fraction)+(b&0xff00ff)*fraction)>>8;
        const unsigned g=((a&0xff00)*(256-fraction)+(b&0xff00)*fraction)>>8;
        return (rb&0xff00ff)|(g&0xff00);
    }
    static uint32_t bilinear(const CrtSurface& raster,float x,float y){
        x=std::clamp(x,0.f,float(raster.width()-1));y=std::clamp(y,0.f,float(raster.height()-1));
        const int ix=static_cast<int>(x),iy=static_cast<int>(y);
        const int next=std::min(ix+1,raster.width()-1);
        const unsigned fx=unsigned((x-ix)*256),fy=unsigned((y-iy)*256);
        const auto upper=raster.line(iy),lower=raster.line(std::min(iy+1,raster.height()-1));
        return blendChannels(blendChannels(upper[ix],upper[next],fx),blendChannels(lower[ix],lower[next],fx),fy);
    }
    void expose(const CrtSurface& raster,int pitch){
        const int w=glass_.width(),h=glass_.height();
        const float dx=2.f/w,dy=2.f/h;
        const int stripe=std::max(1,pitch/3);
        for(int y=0;y<h;++y){
            auto output=glass_.line(y);
            const float ny=(y+.5f)*dy-1.f, yy=ny*ny;
            const float warpX=(1.f+.027f*yy)*raster.width()*.5f;
            const unsigned scan=beamEnergy(y%pitch,pitch);
            for(int x=0;x<w;++x){
                const float nx=(x+.5f)*dx-1.f,xx=nx*nx;
                // Inverse-map the glass to a virtual low-resolution raster. The slight
                // overscan leaves the source inside the glass even near curved corners.
                const float sx=nx*warpX*.971f+(raster.width()-1)*.5f;
                const float sy=(1.f+.034f*xx)*ny*raster.height()*.482f+(raster.height()-1)*.5f;
                const auto pixel=bilinear(raster,sx,sy);
                const unsigned r=(pixel>>16)&255,g=(pixel>>8)&255,b=pixel&255;
                const unsigned luma=(54*r+183*g+19*b)>>8;
                // Bright phosphors spread into the spaces between adjacent scanlines.
                const unsigned light=247+scan-((32-scan)*(255-luma)>>10);
                const float radius=(xx+yy)*.5f;
                const unsigned shade=unsigned(256-52*radius*radius-15*xx*yy);
                const unsigned gain=light*shade;
                const int triad=(x/stripe)%3;
                auto channel=[gain](unsigned value,bool lit){
                    return std::min(255u,(((value*gain)>>4)*(lit?259u:243u))>>20);
                };
                output[x]=(channel(r,triad==0)<<16)|(channel(g,triad==1)<<8)|channel(b,triad==2);
            }
        }
    }
public:
    void clear(){
        glass_.clear();scanMask_.clear();requestedWidth_=requestedHeight_=0;
    }
    template<class Paint>
    bool paint(HDC dc,int w,int h,int offsetX,int offsetY,bool resizing,const Paint& background){
        if(!glass_.dc()||(!resizing&&(requestedWidth_!=w||requestedHeight_!=h))){
            // Bound the allocation even for a window spanning several UHD monitors.
            constexpr double maximumPixels=16.0*1024*1024;
            double scale=std::min(1.,std::sqrt(maximumPixels/(double(w)*h)));
            int outputWidth=std::max(1,int(w*scale)),outputHeight=std::max(1,int(h*scale));
            int pitch=beamPitch(outputHeight);
            const double rasterScale=std::min({1./pitch,2048./outputWidth,1200./outputHeight});
            const int sourceWidth=std::max(1,int(outputWidth*rasterScale));
            const int sourceHeight=std::max(1,int(outputHeight*rasterScale));
            CrtSurface raster;
            if(!raster.create(dc,sourceWidth,sourceHeight))return false;
            background(raster.dc(),sourceWidth,sourceHeight);
            if(!glass_.create(dc,outputWidth,outputHeight))return false;
            GdiFlush();
            expose(raster,pitch);
            requestedWidth_=w;requestedHeight_=h;
        }
        if(glass_.width()==w&&glass_.height()==h){
            RECT clip{};
            if(GetClipBox(dc,&clip)==NULLREGION)return true;
            RECT target{-offsetX,-offsetY,w-offsetX,h-offsetY};
            if(!IntersectRect(&clip,&clip,&target))return true;
            return BitBlt(dc,clip.left,clip.top,clip.right-clip.left,clip.bottom-clip.top,
                glass_.dc(),clip.left+offsetX,clip.top+offsetY,SRCCOPY)!=FALSE;
        }
        int saved=SaveDC(dc);SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,-offsetX,-offsetY,nullptr);
        BOOL ok=StretchBlt(dc,-offsetX,-offsetY,w,h,glass_.dc(),0,0,glass_.width(),glass_.height(),SRCCOPY);
        RestoreDC(dc,saved);return ok!=FALSE;
    }
    // Shell chrome gets low-contrast beam modulation, without shifting hit targets or text.
    void chrome(HDC dc,RECT r,int screenY,int desktopHeight){
        const int pitch=beamPitch(desktopHeight);
        if(!scanMask_.dc()||scanMask_.height()!=pitch*72){
            if(!scanMask_.create(dc,1,pitch*72))return;
            for(int y=0;y<scanMask_.height();++y)*scanMask_.line(y)=(32-beamEnergy(y%pitch,pitch))<<24;
        }
        const int phase=((screenY%pitch)+pitch)%pitch;
        int height=r.bottom-r.top;
        if(height<=0||r.right<=r.left||height+phase>scanMask_.height())return;
        BLENDFUNCTION blend{AC_SRC_OVER,0,125,AC_SRC_ALPHA};
        GdiAlphaBlend(dc,r.left,r.top,r.right-r.left,height,scanMask_.dc(),0,phase,1,height,blend);
    }
};
}
