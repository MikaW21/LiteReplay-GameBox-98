#pragma once
#include "common.hpp"

namespace lr {
// Shared packet muxer for bounded replay snapshots and continuous screen recording.
class RecordingFile {
    AVFormatContext* format_{};
    AVPacket* packet_{};
    std::filesystem::path path_,partial_;
    bool reserved_=false,keepPartial_=false;
public:
    RecordingFile()=default;
    RecordingFile(const RecordingFile&)=delete;
    RecordingFile& operator=(const RecordingFile&)=delete;
    ~RecordingFile(){
        av_packet_free(&packet_);
        if(format_&&format_->pb)avio_closep(&format_->pb);
        avformat_free_context(format_);
        if(reserved_&&!keepPartial_){
            std::error_code ec;std::filesystem::remove(partial_,ec);
        }
    }
    std::wstring recoveryPath()const{return reserved_&&keepPartial_?partial_.wstring():L"";}

    void open(const Config& captured,const std::vector<Params>& codecs,const Config& output,bool continuous,
              const std::string& archiveContext={}){
        if(codecs.empty())throw std::runtime_error("缺少视频编码参数");
        std::filesystem::create_directories(output.folder);
        SYSTEMTIME t;GetLocalTime(&t);
        wchar_t stamp[80];swprintf_s(stamp,L"_%04u%02u%02u_%02u%02u%02u_%03u_%llu",t.wYear,t.wMonth,t.wDay,
            t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,static_cast<unsigned long long>(GetTickCount64()));
        auto name=output.prefix+(continuous?L"_Recording":L"")+stamp+L"."+wide(output.container);
        path_=std::filesystem::path(output.folder)/name;
        partial_=path_;partial_+=L".partial";
        avcheck(avformat_alloc_output_context2(&format_,nullptr,output.container=="mkv"?"matroska":"mp4",nullptr),"output muxer");
        if(!format_)throw std::bad_alloc();
        for(const auto& codec:codecs){
            AVStream* stream=avformat_new_stream(format_,nullptr);if(!stream)throw std::bad_alloc();
            avcheck(avcodec_parameters_copy(stream->codecpar,codec.get()),"muxer stream parameters");
            stream->time_base={1,1000000};stream->codecpar->codec_tag=0;
            if(codec->codec_id==AV_CODEC_ID_HEVC&&output.container=="mp4")stream->codecpar->codec_tag=MKTAG('h','v','c','1');
        }
        auto* video=format_->streams[0];
        video->avg_frame_rate={captured.fps,1};
        auto info="LiteReplayRecordingV1;width="+std::to_string(video->codecpar->width)+";height="+std::to_string(video->codecpar->height)+
            ";fps="+std::to_string(captured.fps)+";mbps="+std::to_string(captured.mbps)+archiveContext;
        av_dict_set(&format_->metadata,"comment",info.c_str(),0);
        if(format_->nb_streams>1)av_dict_set(&format_->streams[1]->metadata,"title",captured.separateMic?"System audio":"System + microphone",0);
        if(format_->nb_streams>2)av_dict_set(&format_->streams[2]->metadata,"title","Microphone",0);
        if(continuous&&output.container=="mp4"){
            // Fragment at keyframes so that interrupted recordings retain completed fragments.
            avcheck(av_opt_set(format_->priv_data,"movflags","frag_keyframe+empty_moov+default_base_moof+skip_trailer",0),"configure fragmented MP4");
        }
        HANDLE reservation=CreateFileW(partial_.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(reservation==INVALID_HANDLE_VALUE)throw std::runtime_error("无法创建录像，请检查路径、权限和可用磁盘空间");
        CloseHandle(reservation);reserved_=true;
        avcheck(avio_open(&format_->pb,utf8(partial_.wstring()).c_str(),AVIO_FLAG_WRITE),"open recording output");
        avcheck(avformat_write_header(format_,nullptr),"write container header");
        packet_=av_packet_alloc();if(!packet_)throw std::bad_alloc();
        keepPartial_=continuous;
    }
    void append(const Packet& p,int64_t start){
        if(p.pts<start||p.dts<start)return;
        avcheck(av_new_packet(packet_,int(p.data->size())),"mux packet allocation");
        memcpy(packet_->data,p.data->data(),p.data->size());packet_->stream_index=p.stream;
        packet_->pts=p.pts-start;packet_->dts=p.dts-start;packet_->duration=p.duration;
        if(p.key)packet_->flags|=AV_PKT_FLAG_KEY;
        av_packet_rescale_ts(packet_,AVRational{1,1000000},format_->streams[p.stream]->time_base);
        avcheck(av_interleaved_write_frame(format_,packet_),"write recording packet (check free disk space)");
        av_packet_unref(packet_);
    }
    std::wstring finish(){
        avcheck(av_write_trailer(format_),"finish container");
        avcheck(avio_closep(&format_->pb),"close recording output");
        if(!MoveFileExW(partial_.c_str(),path_.c_str(),MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("无法完成录像文件重命名，请检查权限或文件名冲突");
        reserved_=false;return path_.wstring();
    }
};
}

