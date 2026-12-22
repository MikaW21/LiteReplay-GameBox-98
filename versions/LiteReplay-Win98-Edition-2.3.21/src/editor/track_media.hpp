#pragma once
#include "../common.hpp"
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
struct Decoder {
    void decode(Strip& data,double duration,std::atomic<bool>& cancel){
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
            consume(bytes,count,timestamp*1e-7);
            buffer->Unlock();return true;
        }
        return false;
    };
    constexpr DWORD audio=MF_SOURCE_READER_FIRST_AUDIO_STREAM,video=MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    if(select(audio,MFMediaType_Audio,MFAudioFormat_PCM)){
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
}