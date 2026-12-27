#pragma once
#include "editor/process.hpp"
#include "common.hpp"
#include <map>
#include <set>

namespace lr {
namespace recording_recovery {
namespace fs=std::filesystem;

struct InUse:std::runtime_error {
    InUse():std::runtime_error("The source is still open for writing / 原文件仍在写入或被占用"){}
};
inline HANDLE openSource(const fs::path& path){
    // A live writer's write access is incompatible with this sharing mode.
    // Allow renaming so a writer in its final close/rename interval can finish.
    HANDLE source=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(source!=INVALID_HANDLE_VALUE)return source;
    const DWORD error=GetLastError();
    if(error==ERROR_SHARING_VIOLATION||error==ERROR_LOCK_VIOLATION)throw InUse();
    throw std::runtime_error("Cannot open the source / 无法打开原文件 (Win32 "+std::to_string(error)+")");
}
inline std::string fingerprint(HANDLE source){
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(source,&info))throw std::runtime_error("Cannot identify the source / 无法读取原文件信息");
    std::ostringstream value;
    value<<std::hex<<std::setfill('0');
    for(DWORD part:{info.dwVolumeSerialNumber,info.nFileIndexHigh,info.nFileIndexLow,info.nFileSizeHigh,
        info.nFileSizeLow,info.ftLastWriteTime.dwHighDateTime,info.ftLastWriteTime.dwLowDateTime})
        value<<std::setw(8)<<part;
    return value.str();
}
inline bool isRecovered(const fs::path& receipts,const std::string& id){
    return fs::exists(receipts/wide(id));
}
inline void rememberRecovery(const fs::path& receipts,const std::string& id){
    fs::create_directories(receipts);
    lc::Handle receipt(CreateFileW((receipts/wide(id)).c_str(),GENERIC_WRITE,FILE_SHARE_READ,
        nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(receipt.h==INVALID_HANDLE_VALUE&&GetLastError()!=ERROR_FILE_EXISTS)
        throw std::runtime_error("Cannot save the recovery record / 无法保存恢复记录");
}
inline bool isPartialRecording(const fs::path& path){
    const auto format=path.stem().extension().wstring();
    return !_wcsicmp(path.extension().c_str(),L".partial")&&
        (!_wcsicmp(format.c_str(),L".mp4")||!_wcsicmp(format.c_str(),L".mkv"));
}

enum class State { Ready, Busy, Recovered, Failed };
struct Candidate {
    fs::path path;
    State state=State::Ready;
    std::wstring detail;
};
inline std::vector<Candidate> scan(const std::vector<fs::path>& roots,const fs::path& receipts,const std::atomic<bool>& cancel){
    std::map<std::wstring,fs::path> files;
    auto collect=[&](const fs::path& folder){
        std::error_code ec;
        for(fs::directory_iterator it(folder,ec),end;!cancel&&!ec&&it!=end;it.increment(ec)){
            if(!isPartialRecording(it->path()))continue;
            std::error_code check;
            if(!it->is_regular_file(check))continue;
            auto key=it->path().lexically_normal().wstring();
            CharLowerBuffW(key.data(),DWORD(key.size()));
            files.emplace(std::move(key),it->path());
        }
    };
    for(const auto& root:roots){
        if(cancel)break;
        collect(root);
        std::error_code ec;
        for(fs::directory_iterator it(root/L"GameBox98",ec),end;!cancel&&!ec&&it!=end;it.increment(ec)){
            const auto group=it->path().filename().wstring();
            if(group.empty()||group.find_first_not_of(L"0123456789")!=group.npos)continue;
            std::error_code check;
            if(it->is_directory(check))collect(it->path());
        }
    }
    std::vector<Candidate> results;
    for(const auto& entry:files){
        if(cancel)break;
        Candidate item{entry.second,State::Ready,{}};
        try{
            lc::Handle source(openSource(item.path));
            if(isRecovered(receipts,fingerprint(source.h)))item.state=State::Recovered;
        }catch(const InUse&){item.state=State::Busy;}
        catch(const std::exception& e){item.state=State::Failed;item.detail=wide(e.what());}
        results.push_back(std::move(item));
    }
    return results;
}

struct Output { fs::path path; std::string fingerprint,comment; };
struct Stream { int index; std::string type,codec; };
inline std::string field(const std::string& line,const std::string& name){
    for(size_t begin=0;begin<line.size();){
        const auto end=line.find('|',begin);
        if(line.compare(begin,name.size(),name)==0&&begin+name.size()<line.size()&&line[begin+name.size()]=='=')
            return line.substr(begin+name.size()+1,end==line.npos?end:end-begin-name.size()-1);
        if(end==line.npos)break;
        begin=end+1;
    }
    return {};
}
inline std::string checkedTool(const lc::Result& result,const char* failure){
    if(result.code==ERROR_CANCELLED)throw std::runtime_error("Recovery canceled / 恢复已取消");
    if(result.code)throw std::runtime_error(std::string(failure)+(result.output.empty()?"":"\n"+result.output.substr(0,2000)));
    return result.output;
}
inline std::string verify(const fs::path& path,const std::string& id,const fs::path& tools,const fs::path& nativePlayer,
                          std::atomic<bool>& cancel){
    const auto name=utf8(path.wstring());
    const auto probe=tools/L"ffprobe.exe";
    std::istringstream info(checkedTool(lc::run(probe,{"-v","error","-show_entries",
        "stream=index,codec_name,codec_type:format_tags=comment,recovery_source","-of","compact=p=0",name},cancel,{},30000),
        "Cannot open the recovered file / 无法打开恢复后的文件"));
    std::vector<Stream> streams;
    std::string line,comment;
    bool matches=false;
    while(std::getline(info,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        const auto index=field(line,"index");
        if(!index.empty())streams.push_back({std::stoi(index),field(line,"codec_type"),field(line,"codec_name")});
        if(auto recovered=field(line,"tag:recovery_source");recovered==id||field(line,"tag:RECOVERY_SOURCE")==id)matches=true;
        if(auto value=field(line,"tag:comment");!value.empty())comment=std::move(value);
        else if(auto upper=field(line,"tag:COMMENT");!upper.empty())comment=std::move(upper);
    }
    if(!matches)throw std::runtime_error("A different file already occupies the recovery destination / 恢复文件名已被其他文件占用");
    const auto video=std::find_if(streams.begin(),streams.end(),[](auto& s){return s.type=="video";});
    if(video==streams.end())throw std::runtime_error("No playable video stream / 未找到可播放的视频流");
    const bool useNative=video->codec=="av1";
    if(useNative)checkedTool(lc::run(nativePlayer,{"--verify-recovered",name},cancel,{},30000),
        "Windows could not decode AV1. Check the installed AV1 codec / Windows 无法解码 AV1，请检查已安装的 AV1 解码器");

    if(!useNative||std::any_of(streams.begin(),streams.end(),[](auto& s){return s.type=="audio";})){
        std::vector<std::string> args{"-v","error","-read_intervals","%+3",
            "-show_entries","frame=media_type,stream_index","-of","compact=p=0"};
        if(useNative)args.insert(args.end(),{"-select_streams","a"});
        args.push_back(name);
        std::istringstream frames(checkedTool(lc::run(probe,args,cancel,{},60000),
            "Cannot decode recovered media / 无法解码恢复后的媒体"));
        std::set<int> decoded;
        while(std::getline(frames,line)){
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            const auto index=field(line,"stream_index");
            if(!index.empty())decoded.insert(std::stoi(index));
        }
        for(const auto& stream:streams)
            if((stream.type=="audio"||(!useNative&&stream.type=="video"))&&!decoded.count(stream.index))
                throw std::runtime_error("No decoded "+stream.type+" frames in stream "+std::to_string(stream.index)+
                    " / 恢复文件中有轨道无法解码");
    }
    return comment;
}
inline Output recover(const fs::path& source,const fs::path& receipts,const fs::path& tools,const fs::path& nativePlayer,
                      std::atomic<bool>& cancel){
    if(!isPartialRecording(source))throw std::runtime_error("Expected .mp4.partial or .mkv.partial");
    lc::Handle lock(openSource(source));
    const auto id=fingerprint(lock.h);
    if(isRecovered(receipts,id))return {{},id,{}};
    LARGE_INTEGER bytes{};
    if(!GetFileSizeEx(lock.h,&bytes)||!bytes.QuadPart)throw std::runtime_error("Source file is empty or unreadable / 原文件为空或无法读取");
    const auto file=source.stem();
    const auto ext=file.extension().wstring();
    const auto output=source.parent_path()/(file.stem().wstring()+L"_Recovered"+ext);
    // An earlier run may have published the file before the library transaction completed.
    if(fs::exists(output))return {output,id,verify(output,id,tools,nativePlayer,cancel)};

    struct TemporaryOutput {
        fs::path path;
        ~TemporaryOutput(){DeleteFileW(path.c_str());}
    } temp{source.parent_path()/(L".LiteReplay-recovery-"+std::to_wstring(GetCurrentProcessId())+
        L"-"+std::to_wstring(GetTickCount64())+ext)};
    std::vector<std::string> args{"-hide_banner","-nostdin","-n","-v","error",
        "-fflags","+discardcorrupt","-i",utf8(source.wstring()),"-map","0:v:0","-map","0:a?",
        "-c","copy","-map_metadata","0","-metadata","recovery_source="+id};
    if(!_wcsicmp(ext.c_str(),L".mp4"))args.insert(args.end(),{"-movflags","+faststart+use_metadata_tags"});
    args.push_back(utf8(temp.path.wstring()));
    checkedTool(lc::run(tools/L"ffmpeg.exe",args,cancel),"Cannot remux the source / 无法封装原录像");
    auto comment=verify(temp.path,id,tools,nativePlayer,cancel);
    if(cancel)throw std::runtime_error("Recovery canceled / 恢复已取消");
    lc::Handle current(openSource(source));
    if(fingerprint(current.h)!=id)throw std::runtime_error("The source changed during recovery / 恢复期间原文件已变化");
    if(!MoveFileExW(temp.path.c_str(),output.c_str(),MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Cannot finalize recovered file / 无法完成恢复文件重命名");
    return {output,id,std::move(comment)};
}
}
}
