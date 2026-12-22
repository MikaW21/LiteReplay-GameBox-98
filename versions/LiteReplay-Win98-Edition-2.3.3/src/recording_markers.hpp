#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace lr {
inline constexpr size_t recordingMarkerLimit=10000;
inline constexpr int64_t maxMarkerMs=INT64_MAX/10000; // Safe conversion to MFPlay's 100 ns units.

struct RecordingMarkers {
    std::vector<int64_t> times;
    int64_t durationMs=0;
};
inline std::filesystem::path recordingMarkerPath(std::filesystem::path video){
    return video+=L".lrmarks";
}
inline std::wstring recordingMarkerTime(int64_t ms){
    const auto seconds=ms/1000;
    wchar_t text[48];
    swprintf_s(text,L"%02lld:%02lld:%02lld.%03lld",static_cast<long long>(seconds/3600),
        static_cast<long long>(seconds/60%60),static_cast<long long>(seconds%60),static_cast<long long>(ms%1000));
    return text;
}
inline RecordingMarkers loadRecordingMarkers(const std::filesystem::path& video){
    const auto file=recordingMarkerPath(video);
    std::error_code ec;
    if(!std::filesystem::exists(file,ec)&&!ec)return {};
    if(std::filesystem::file_size(file,ec)>256*1024||ec)throw std::runtime_error("Cannot read recording markers / 无法读取录像标记");
    std::ifstream in(file,std::ios::binary);
    std::string header;
    size_t count=0;
    RecordingMarkers markers;
    if(!(in>>header>>markers.durationMs>>count)||header!="LRMARKS1"||
        markers.durationMs<=0||markers.durationMs>maxMarkerMs||count>recordingMarkerLimit)
        throw std::runtime_error("Invalid recording markers / 录像标记文件无效");
    markers.times.resize(count);
    for(auto& ms:markers.times)if(!(in>>ms)||ms<0||ms>=markers.durationMs)
        throw std::runtime_error("Invalid recording timestamp / 录像标记时间无效");
    in>>std::ws;
    if(!in.eof()||!std::is_sorted(markers.times.begin(),markers.times.end()))
        throw std::runtime_error("Invalid recording markers / 录像标记文件无效");
    return markers;
}
inline void saveRecordingMarkers(const std::filesystem::path& video,const std::vector<int64_t>& markers,int64_t durationMs){
    if(markers.empty())return;
    const auto file=recordingMarkerPath(video);
    auto temp=file;
    temp+=L".tmp";
    std::ofstream out(temp,std::ios::binary|std::ios::trunc);
    out<<"LRMARKS1 "<<durationMs<<' '<<markers.size()<<'\n';
    for(auto ms:markers)out<<ms<<'\n';
    out.close();
    if(!out||!MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH)){
        DeleteFileW(temp.c_str());
        throw std::runtime_error("Recording saved, but markers could not be written / 录像已保存，但无法写入标记");
    }
}
}
