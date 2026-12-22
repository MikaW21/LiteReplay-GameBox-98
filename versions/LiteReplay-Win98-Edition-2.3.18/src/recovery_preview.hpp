#pragma once
#include "common.hpp"
#include <mfapi.h>
#include <mfreadwrite.h>

namespace lr {
// Run in a supervised helper process so a stalled Windows decoder can be stopped.
inline void verifyRecoveryPreview(const wchar_t* path){
    check(CoInitializeEx(nullptr,COINIT_MULTITHREADED),"Initialize recovery preview");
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
    check(start(MF_VERSION,MFSTARTUP_FULL),"Start Media Foundation");
    struct MfScope {decltype(&MFShutdown) finish;~MfScope(){finish();}} mf{finish};
    ComPtr<IMFSourceReader> reader;
    check(createReader(path,nullptr,&reader),"Open video with Windows");
    check(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE),"Deselect preview streams");
    check(reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM,TRUE),"Select preview video");
    ComPtr<IMFMediaType> type;
    check(createType(&type),"Create decoded video type");
    check(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video),"Set decoded video type");
    check(type->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_NV12),"Set decoded pixel format");
    check(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM,nullptr,type.Get()),"Open Windows video decoder");
    for(;;){
        DWORD flags=0;ComPtr<IMFSample> sample;
        check(reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM,0,nullptr,&flags,nullptr,&sample),"Decode Windows preview");
        if(flags&MF_SOURCE_READERF_ERROR)throw std::runtime_error("Windows video decoder reported an error");
        DWORD size=0;
        if(sample&&SUCCEEDED(sample->GetTotalLength(&size))&&size)return;
        if(flags&MF_SOURCE_READERF_ENDOFSTREAM)throw std::runtime_error("No decoded Windows video frames");
    }
}
}
