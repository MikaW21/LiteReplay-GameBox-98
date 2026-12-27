#pragma once
#include "media_video_surface.hpp"
#include <mfreadwrite.h>
#include <condition_variable>
#include <deque>
#include <optional>
#include <utility>

// Preview decoding is entirely separate from the two playback clocks.
namespace lr::hover {
using Frame=Microsoft::WRL::ComPtr<MediaVideoSurface>;
struct Request {
    std::wstring path;
    LONGLONG at=0;
    unsigned id=0;
};
struct Result {
    Frame picture;
    LONGLONG start=0,end=0;
};
class Reader {
    struct Module{
        HMODULE handle;
        explicit Module(const wchar_t* dll):handle(LoadLibraryExW(dll,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)){}
        ~Module(){if(handle)FreeLibrary(handle);}
        template<class T>T function(const char* name){
            auto proc=handle?GetProcAddress(handle,name):nullptr;
            if(!proc)throw std::runtime_error("Media Foundation unavailable");
            return reinterpret_cast<T>(proc);
        }
    } platform{L"mfplat.dll"},media{L"mfreadwrite.dll"};
    decltype(&MFShutdown) shutdown=platform.function<decltype(&MFShutdown)>("MFShutdown");
    decltype(&MFCreateMediaType) createType=platform.function<decltype(&MFCreateMediaType)>("MFCreateMediaType");
    decltype(&MFCreateSourceReaderFromURL) create=media.function<decltype(&MFCreateSourceReaderFromURL)>("MFCreateSourceReaderFromURL");
    static constexpr DWORD stream=MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    ComPtr<IMFSourceReader> reader;
    std::wstring source;
    SIZE size{};
    int pitch=0;
    bool hd=false,full=false;
    double pixelRatio=1.;
    LONGLONG period=333333;
    std::deque<Result> recent;

    void format(){
        ComPtr<IMFMediaType> fmt;
        check(reader->GetCurrentMediaType(stream,&fmt),"Preview format");
        UINT64 dimensions=0,aspect=0,rate=0;
        UINT32 stride=0,matrix=0,range=0;
        check(fmt->GetUINT64(MF_MT_FRAME_SIZE,&dimensions),"Preview dimensions");
        size={LONG(dimensions>>32),LONG(UINT32(dimensions))};
        if(size.cx<2||size.cy<2||size.cx>16384||size.cy>16384||size.cx%2||size.cy%2)
            throw std::runtime_error("Unsupported thumbnail dimensions");
        if(FAILED(fmt->GetUINT32(MF_MT_DEFAULT_STRIDE,&stride)))stride=size.cx;
        if(stride<UINT32(size.cx)||stride>32768||stride%2)throw std::runtime_error("Invalid thumbnail stride");
        pitch=int(stride);
        fmt->GetUINT32(MF_MT_YUV_MATRIX,&matrix);fmt->GetUINT32(MF_MT_VIDEO_NOMINAL_RANGE,&range);
        fmt->GetUINT64(MF_MT_PIXEL_ASPECT_RATIO,&aspect);
        fmt->GetUINT64(MF_MT_FRAME_RATE,&rate);
        hd=matrix==MFVideoTransferMatrix_BT709||(!matrix&&size.cx>=1280);
        full=range==MFNominalRange_0_255;
        pixelRatio=UINT32(aspect)&&UINT32(aspect>>32)?double(UINT32(aspect>>32))/UINT32(aspect):1.;
        period=UINT32(rate)&&UINT32(rate>>32)?std::clamp<LONGLONG>(
            std::llround(10000000.*UINT32(rate)/UINT32(rate>>32)),10000,10000000):333333;
    }
    void open(const std::wstring& path){
        reader.Reset();recent.clear();source.clear();
        if(!std::filesystem::is_regular_file(path))throw std::runtime_error("Video unavailable");
        check(create(path.c_str(),nullptr,&reader),"Open thumbnail source");
        check(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE),"Disable other tracks");
        check(reader->SetStreamSelection(stream,TRUE),"Select video");
        ComPtr<IMFMediaType> type;
        check(createType(&type),"Thumbnail type");
        check(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video),"Set video type");
        check(type->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_NV12),"Set pixel format");
        check(reader->SetCurrentMediaType(stream,nullptr,type.Get()),"Set preview format");
        format();source=path;
    }
    Frame convert(IMFSample* sample){
        ComPtr<IMFMediaBuffer> buffer;
        check(sample->ConvertToContiguousBuffer(&buffer),"Read thumbnail");
        BYTE* bytes=nullptr;DWORD count=0;
        check(buffer->Lock(&bytes,nullptr,&count),"Lock thumbnail");
        struct Unlock{IMFMediaBuffer* buffer;~Unlock(){buffer->Unlock();}} guard{buffer.Get()};
        int stride=pitch;
        if(size_t(count)==size_t(size.cx)*size.cy*3/2)stride=size.cx;
        if(size_t(count)<size_t(stride)*size.cy*3/2)return {};
        Frame picture;
        picture.Attach(new MediaVideoSurface(nullptr,size,pixelRatio,{448,360}));
        picture->setFormat(stride,size.cy,hd,full);
        picture->OnProcessSample(MFMediaType_Video,0,0,0,bytes,count);
        return picture;
    }
public:
    Reader(){
        auto start=platform.function<decltype(&MFStartup)>("MFStartup");
        check(start(MF_VERSION,MFSTARTUP_FULL),"Start thumbnail decoding");
    }
    ~Reader(){reader.Reset();shutdown();}
    Result read(const Request& request,const std::atomic<unsigned>& latest){
        if(source!=request.path)open(request.path);
        auto at=request.at;
        for(auto& saved:recent)if(at>=saved.start&&at<saved.end)return saved;
        // Seek before the requested instant. Select the frame containing it, not a
        // nearby keyframe. Look at the following timestamp for variable frame rates.
        auto deadline=GetTickCount64()+4000;
        for(LONGLONG lead:{period*2,std::max<LONGLONG>(period*4,10000000)}){
            if(latest!=request.id)return {};
            PROPVARIANT pos{};pos.vt=VT_I8;pos.hVal.QuadPart=std::max<LONGLONG>(0,at-lead);
            check(reader->SetCurrentPosition(GUID_NULL,pos),"Seek thumbnail");
            ComPtr<IMFSample> best;
            LONGLONG stamp=0,end=0;
            while(latest==request.id&&GetTickCount64()<deadline){
                DWORD flags=0;LONGLONG pts=0;ComPtr<IMFSample> sample;
                check(reader->ReadSample(stream,0,nullptr,&flags,&pts,&sample),"Decode thumbnail");
                if(flags&MF_SOURCE_READERF_ERROR)return {};
                if(flags&MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)format();
                if(sample){
                    if(pts>at){
                        if(best){end=pts;break;}
                        if(pos.hVal.QuadPart>0)break;
                    }
                    best=sample;stamp=pts;
                    LONGLONG duration=0;
                    if(FAILED(sample->GetSampleDuration(&duration))||duration<=0)duration=period;
                    end=pts+duration;
                    if(pts>=at)break;
                }
                if(flags&MF_SOURCE_READERF_ENDOFSTREAM)break;
            }
            if(latest!=request.id||GetTickCount64()>=deadline)return {};
            if(best){
                Result result{convert(best.Get()),stamp,end};
                if(result.picture){recent.push_front(result);if(recent.size()>16)recent.pop_back();}
                return result;
            }
            if(!pos.hVal.QuadPart)break;
        }
        return {};
    }
};

// Keep just the newest pointer position. Only the worker touches the source reader.
// The UI polls a single delivery slot and never joins a decode while handling hover.
class Worker {
    std::thread thread;
    std::mutex lock;
    std::condition_variable signal;
    std::optional<Request> next;
    std::optional<Result> output;
    std::atomic<unsigned> latest{0};
    bool quitting=false;
    void run(){
        const bool initialized=SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        std::unique_ptr<Reader> reader;
        std::unique_lock<std::mutex> guard(lock);
        for(;;){
            if(!signal.wait_for(guard,std::chrono::seconds(3),[&]{return quitting||next.has_value();})){
                guard.unlock();reader.reset();guard.lock();
                signal.wait(guard,[&]{return quitting||next.has_value();});
            }
            if(quitting)break;
            Request request=std::move(*next);next.reset();
            guard.unlock();
            Result frame;
            try{
                if(initialized&&latest==request.id){
                    if(!reader)reader=std::make_unique<Reader>();
                    frame=reader->read(request,latest);
                }
            }catch(...){reader.reset();}
            guard.lock();
            if(latest==request.id)output=std::move(frame);
        }
        guard.unlock();reader.reset();
        if(initialized)CoUninitialize();
    }
public:
    ~Worker(){stop();}
    void submit(const std::wstring& path,LONGLONG time){
        std::lock_guard<std::mutex> guard(lock);
        if(!thread.joinable())thread=std::thread([this]{run();});
        output.reset();next=Request{path,time,++latest};signal.notify_one();
    }
    std::optional<Result> take(){
        std::lock_guard<std::mutex> guard(lock);
        return std::exchange(output,std::nullopt);
    }
    void cancel(){
        std::lock_guard<std::mutex> guard(lock);
        ++latest;next.reset();output.reset();
    }
    void stop(){
        if(!thread.joinable())return;
        {std::lock_guard<std::mutex> guard(lock);quitting=true;++latest;signal.notify_one();}
        thread.join();
    }
};
}