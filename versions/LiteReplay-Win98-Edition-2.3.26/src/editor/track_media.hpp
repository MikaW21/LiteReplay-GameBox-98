#pragma once
#include "../common.hpp"
#include "../media_video_surface.hpp"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <array>
#include <memory>
#include <cmath>
#include <vector>
namespace track_media {
struct Tile {
    double time;
    std::array<unsigned,64*36> pixels{};
};
struct Strip {
    std::string path;
    std::vector<Tile> tiles;
    std::array<float,8192> peaks{};
    bool audio=false;
};
using Still=Microsoft::WRL::ComPtr<lr::MediaVideoSurface>;
struct Decoder {
    void decode(Strip& data,double duration,std::atomic<bool>& cancel,Still* still=nullptr,double seconds=0){
    using Microsoft::WRL::ComPtr;
    const std::filesystem::path path=lc::wide(data.path);
    if(!path.is_absolute()||!std::filesystem::is_regular_file(path)||duration<=0)return;
    lr::check(CoInitializeEx(nullptr,COINIT_MULTITHREADED),"Initialize timeline analysis");
    struct ComScope {~ComScope(){CoUninitialize();}} com;
    struct Module {
        HMODULE handle;
        ~Module(){if(handle)FreeLibrary(handle);}
    } platform{LoadLibraryW(L"mfplat.dll")},media{LoadLibraryW(L"mfreadwrite.dll")};
    if(!platform.handle||!media.handle)throw std::runtime_error("Media Foundation is unavailable");
    const auto start=reinterpret_cast<decltype(&MFStartup)>(GetProcAddress(platform.handle,"MFStartup"));
    const auto finish=reinterpret_cast<decltype(&MFShutdown)>(GetProcAddress(platform.handle,"MFShutdown"));
    const auto createType=reinterpret_cast<decltype(&MFCreateMediaType)>(GetProcAddress(platform.handle,"MFCreateMediaType"));
    const auto createReader=reinterpret_cast<decltype(&MFCreateSourceReaderFromURL)>(GetProcAddress(media.handle,"MFCreateSourceReaderFromURL"));
    if(!start||!finish||!createType||!createReader)throw std::runtime_error("Media Foundation APIs are unavailable");
    lr::check(start(MF_VERSION,MFSTARTUP_FULL),"Start Media Foundation");
    struct MfScope {decltype(&MFShutdown) finish;~MfScope(){finish();}} mf{finish};
    Microsoft::WRL::ComPtr<IMFSourceReader> reader;
    lr::check(createReader(path.c_str(),nullptr,&reader),"Open video with Windows");
    lr::check(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE),"Deselect preview streams");

    auto select=[&](DWORD stream,GUID major,GUID subtype){
        ComPtr<IMFMediaType> type;
        return SUCCEEDED(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE))&&
            SUCCEEDED(reader->SetStreamSelection(stream,TRUE))&&SUCCEEDED(createType(&type))&&
            SUCCEEDED(type->SetGUID(MF_MT_MAJOR_TYPE,major))&&SUCCEEDED(type->SetGUID(MF_MT_SUBTYPE,subtype))&&
            SUCCEEDED(reader->SetCurrentMediaType(stream,nullptr,type.Get()));
    };
    const auto deadline=GetTickCount64()+18000;
    auto sample=[&](DWORD stream,auto consume){
        while(!cancel&&GetTickCount64()<deadline){
            DWORD flags=0;LONGLONG timestamp=0;ComPtr<IMFSample> item;
            if(FAILED(reader->ReadSample(stream,0,nullptr,&flags,&timestamp,&item))||
                flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_ENDOFSTREAM|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))return false;
            if(!item)continue;
            ComPtr<IMFMediaBuffer> buffer;BYTE* bytes=nullptr;DWORD count=0;
            if(FAILED(item->ConvertToContiguousBuffer(&buffer))||FAILED(buffer->Lock(&bytes,nullptr,&count)))return false;
            struct Unlock {IMFMediaBuffer* p;~Unlock(){p->Unlock();}} unlock{buffer.Get()};
            consume(bytes,count,timestamp*1e-7);
            return true;
        }
        return false;
    };
    constexpr DWORD audio=MF_SOURCE_READER_FIRST_AUDIO_STREAM,video=MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    if(!still&&select(audio,MFMediaType_Audio,MFAudioFormat_PCM)){
        ComPtr<IMFMediaType> fmt;UINT32 channels=0,rate=0,bits=0;
        if(SUCCEEDED(reader->GetCurrentMediaType(audio,&fmt))){
            fmt->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&channels);fmt->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&rate);
            fmt->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,&bits);
        }
        if(channels&&rate&&bits==16){
            while(sample(audio,[&](BYTE* bytes,DWORD count,double t){
                auto p=reinterpret_cast<const int16_t*>(bytes);
                for(unsigned i=0;i<count/2;++i){
                    double f=(t+double(i/channels)/rate)/duration;
                    if(f>=0&&f<1){
                        auto& peak=data.peaks[size_t(f*data.peaks.size())];
                        peak=std::max(peak,std::abs(p[i]/32768.f));
                    }
                }
                data.audio=true;
            })){}
        }
    }
    if(cancel||!select(video,MFMediaType_Video,MFVideoFormat_NV12))return;
    ComPtr<IMFMediaType> fmt;UINT64 size=0;UINT32 stride=0;
    if(FAILED(reader->GetCurrentMediaType(video,&fmt))||FAILED(fmt->GetUINT64(MF_MT_FRAME_SIZE,&size)))return;
    int width=int(size>>32),height=int(UINT32(size));
    if(width<2||height<2||width>16384||height>16384)return;
    if(FAILED(fmt->GetUINT32(MF_MT_DEFAULT_STRIDE,&stride)))stride=width;
    if(stride<unsigned(width)||stride>65536)return;
    if(still){
        PROPVARIANT at{};at.vt=VT_I8;at.hVal.QuadPart=LONGLONG(seconds*1e7);
        if(seconds>0&&FAILED(reader->SetCurrentPosition(GUID_NULL,at)))return;
        UINT32 matrix=0,range=0;UINT64 aspect=0;
        fmt->GetUINT32(MF_MT_YUV_MATRIX,&matrix);fmt->GetUINT32(MF_MT_VIDEO_NOMINAL_RANGE,&range);
        fmt->GetUINT64(MF_MT_PIXEL_ASPECT_RATIO,&aspect);
        double ratio=UINT32(aspect)&&UINT32(aspect>>32)?double(UINT32(aspect>>32))/UINT32(aspect):1.;
        const auto until=GetTickCount64()+2000;
        // A source reader can return a preceding keyframe. Step forward until the requested time.
        for(int n=0;n<240&&!cancel&&GetTickCount64()<until;++n){
            bool found=false;
            bool read=sample(video,[&](BYTE* bytes,DWORD count,double t){
                if(size_t(stride)*height*3/2>count||stride%2||height%2||stride>32768)return;
                if(t+.001<seconds&&t+.045<duration&&n<239)return;
                Still frame;frame.Attach(new lr::MediaVideoSurface(nullptr,{width,height},ratio));
                frame->setFormat(int(stride),height,matrix==MFVideoTransferMatrix_BT709||(!matrix&&width>=1280),
                    range==MFNominalRange_0_255);
                frame->OnProcessSample(MFMediaType_Video,0,0,0,bytes,count);
                *still=frame;found=true;
            });
            if(found||!read)break;
        }
        return;
    }
    data.tiles.reserve(16);
    for(int i=0;i<16&&!cancel&&GetTickCount64()<deadline;++i){
        PROPVARIANT at{};at.vt=VT_I8;at.hVal.QuadPart=LONGLONG(duration*i/16*1e7);
        if(FAILED(reader->SetCurrentPosition(GUID_NULL,at)))break;
        if(!sample(video,[&](BYTE* bytes,DWORD count,double t){
            if(size_t(stride)*(height+(height+1)/2)>count)return;
            auto& tile=data.tiles.emplace_back();tile.time=t;
            double scale=std::min(64./width,36./height);
            for(int y=0;y<36;++y)for(int x=0;x<64;++x){
                int u=int((x-32)/scale)+width/2,v=int((y-18)/scale)+height/2;
                if(u<0||v<0||u>=width||v>=height||(u|1)>=int(stride))continue;
                int l=298*(bytes[v*stride+u]-16);
                const BYTE* uv=bytes+(height+v/2)*stride+(u&~1);
                int cb=uv[0]-128,cr=uv[1]-128;
                auto byte=[](int n){return unsigned(std::clamp(n/256,0,255));};
                tile.pixels[y*64+x]=(byte(l+409*cr)<<16)|(byte(l-100*cb-208*cr)<<8)|byte(l+516*cb);
            }
        }))break;
    }
    }
};
// Single background job, bounded cache. The UI never waits on a running decoder during paint.
class Cache {
    std::atomic<bool> cancel{false},done{true};
    std::thread job;
    std::string requested;
    std::shared_ptr<Strip> result;
    std::vector<std::shared_ptr<Strip>> ready;
public:
    ~Cache(){stop();}
    void stop(){cancel=true;if(job.joinable())job.join();requested.clear();result.reset();ready.clear();}
    const Strip* find(const std::string& path)const{
        for(auto& entry:ready)if(entry->path==path)return entry.get();
        return nullptr;
    }
    void request(HWND h,const std::string& path,double duration){
        if(!done){if(path!=requested)cancel=true;return;}
        if(job.joinable())job.join();
        if(result&&!cancel){if(ready.size()>=6)ready.erase(ready.begin());ready.push_back(std::move(result));}
        if(find(path)||duration>600)return;
        cancel=false;requested=path;done=false;
        try{
            result=std::make_shared<Strip>();result->path=path;
            job=std::thread([this,h,duration]{
                SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_LOWEST);
                try{Decoder{}.decode(*result,duration,cancel);}catch(...){}
                done=true;PostMessageW(h,WM_APP+84,0,0);
            });
        }catch(...){done=true;result.reset();}
    }
};
inline Cache cache;

// Decode one frame without starting playback or unmuting audio. Discard stale requests.
class PausedPreview {
    std::thread job;
    std::atomic<bool> cancel{false},done{true};
    std::string source;
    LONGLONG requested=-1;
    Still frame,last;
    std::string lastSource;
public:
    ~PausedPreview(){stop();}
    void stop(){
        cancel=true;if(job.joinable())job.join();
        frame.Reset();last.Reset();source.clear();lastSource.clear();requested=-1;
    }
    bool drawLast(HDC dc,const RECT& rect,const lc::Clip& clip){
        return last&&lastSource==clip.path&&last->draw(dc,rect,RGB(7,13,19));
    }
    bool paint(HWND h,HDC dc,const RECT& rect,const lc::Clip& clip,double seconds){
        auto target=std::llround(seconds*1000);
        bool same=clip.path==source&&requested==target;
        if(!done){if(!same)cancel=true;return false;}
        if(job.joinable())job.join();
        if(!same||cancel){
            source=clip.path;requested=target;frame.Reset();cancel=false;done=false;
            try{
                job=std::thread([this,h,seconds,duration=clip.duration]{
                    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
                    try{
                        Strip strip;strip.path=source;
                        Decoder{}.decode(strip,duration,cancel,&frame,seconds);
                    }catch(...){}
                    done=true;PostMessageW(h,WM_APP+85,0,0);
                });
            }catch(...){done=true;}
            return false;
        }
        if(!frame)return false;
        if(last.Get()!=frame.Get()){last=frame;lastSource=source;}
        return drawLast(dc,rect,clip);
    }
};
inline PausedPreview still;
}
