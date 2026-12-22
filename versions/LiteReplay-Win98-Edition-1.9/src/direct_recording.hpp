#pragma once
#include "recording_file.hpp"
#include "recording_markers.hpp"
#include <condition_variable>
#include <optional>

namespace lr {
class DirectRecording {
public:
    using Completed=std::function<void(const std::wstring&,const std::string&)>;
private:
    enum class Phase { Idle, Armed, Writing, Stopping };
    std::atomic<Phase> phase_{Phase::Idle};
    std::atomic<uint64_t> generation_{0};
    std::mutex mutex_;
    std::condition_variable ready_;
    std::thread worker_;
    std::deque<Packet> queue_;
    size_t queuedBytes_=0;
    std::vector<Params> codecs_;
    Config captured_;
    std::string interruption_;
    int64_t requestedAt_=0;
    int64_t startedAt_=0;
    std::vector<int64_t> markers_;

    void drain(Config output,Completed completed,std::string archiveContext){
        std::wstring path;
        std::string error;
        RecordingFile file;
        int64_t firstPts=-1;
        int64_t endPts=0;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(12);
        try{
            while(true){
                Packet packet;
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    auto work=[this]{return !queue_.empty()||phase_==Phase::Stopping;};
                    if(firstPts<0){
                        if(!ready_.wait_until(lock,deadline,work)){
                            phase_=Phase::Stopping;
                            throw std::runtime_error("等待视频关键帧超时，请检查录制状态或更换编码器");
                        }
                    }else ready_.wait(lock,work);
                    if(queue_.empty()){
                        error=interruption_;
                        break;
                    }
                    packet=std::move(queue_.front());queue_.pop_front();
                    queuedBytes_-=packet.data->size();
                }
                if(firstPts<0){
                    // Metadata is handed off with the first keyframe and stays immutable.
                    firstPts=packet.pts;file.open(captured_,codecs_,output,true,archiveContext);
                }
                file.append(packet,firstPts);
                if(packet.stream==0&&packet.pts>=firstPts&&packet.dts>=firstPts)
                    endPts=std::max(endPts,packet.pts-firstPts+packet.duration);
            }
            if(firstPts>=0){
                path=file.finish();
                const int64_t durationMs=std::max<int64_t>(1,endPts/1000+(endPts%1000!=0));
                for(auto& marker:markers_)marker=std::min(marker,durationMs-1);
                saveRecordingMarkers(path,markers_,durationMs);
            }
            else if(error.empty())error="未收到可保存的视频帧";
        }catch(const std::exception& e){
            if(!error.empty())error+="；";
            error+=e.what();
            if(auto partial=file.recoveryPath();!partial.empty())error+="；已保留临时文件："+utf8(partial);
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            queue_.clear();queuedBytes_=0;codecs_.clear();phase_=Phase::Idle;
        }
        if(completed)completed(path,error);
    }
public:
    DirectRecording()=default;
    DirectRecording(const DirectRecording&)=delete;
    DirectRecording& operator=(const DirectRecording&)=delete;
    ~DirectRecording(){stop();if(worker_.joinable())worker_.join();}
    bool active()const{return phase_!=Phase::Idle;}
    bool stopping()const{return phase_==Phase::Stopping;}
    uint64_t keyRequest()const{return phase_==Phase::Armed?generation_.load():0;}

    // start is called by the owning UI thread. Producer and worker never wait on disk here.
    void start(const Config& output,Completed completed,std::string archiveContext={}){
        if(active())throw std::runtime_error("直接录屏已开始或正在保存");
        if(output.container!="mp4"&&output.container!="mkv")throw std::runtime_error("直接录屏仅支持 MP4 或 MKV");
        if(!std::filesystem::path(output.folder).is_absolute()||output.prefix.empty()||
           output.prefix.find_first_of(L"<>:\"/\\|?*")!=std::wstring::npos)
            throw std::runtime_error("请设置有效的录制目录和文件前缀");
        if(worker_.joinable())worker_.join();
        std::lock_guard<std::mutex> lock(mutex_);
        interruption_.clear();markers_.clear();requestedAt_=clock100ns();++generation_;phase_=Phase::Armed;
        try{worker_=std::thread(&DirectRecording::drain,this,output,std::move(completed),std::move(archiveContext));}
        catch(...){phase_=Phase::Idle;throw;}
    }
    std::optional<int64_t> mark(){
        std::lock_guard<std::mutex> lock(mutex_);
        if(phase_!=Phase::Armed&&phase_!=Phase::Writing)return {};
        if(markers_.size()>=recordingMarkerLimit)throw std::runtime_error("Recording marker limit reached / 已达到本段录像的标记上限");
        const auto ms=phase_==Phase::Armed?0:std::max<int64_t>(0,(clock100ns()-startedAt_)/10000);
        markers_.push_back(ms);
        return ms;
    }
    void stop(const std::string& interruption={}){
        if(!active())return;
        std::lock_guard<std::mutex> lock(mutex_);
        if(phase_==Phase::Idle||phase_==Phase::Stopping)return;
        phase_=Phase::Stopping;interruption_=interruption;ready_.notify_one();
    }
    void accept(const Packet& packet,const Config& captured,const std::vector<Params>& codecs,int64_t epoch){
        auto phase=phase_.load();
        if(phase!=Phase::Armed&&phase!=Phase::Writing)return;
        std::lock_guard<std::mutex> lock(mutex_);
        if(phase_==Phase::Armed){
            if(packet.stream!=0||!packet.key||packet.pts<0||epoch+packet.pts*10<requestedAt_)return;
            if(codecs.empty()||codecs[0]->extradata_size<=0)return;
            captured_=captured;codecs_=codecs;startedAt_=epoch+packet.pts*10;phase_=Phase::Writing;
        }
        if(phase_!=Phase::Writing)return;
        // Stop with a playable prefix if storage falls behind. Keep RAM independent of recording duration.
        constexpr size_t maxBytes=32*1024*1024,maxPackets=4096;
        if(packet.data->size()>maxBytes-queuedBytes_||queue_.size()>=maxPackets){
            phase_=Phase::Stopping;interruption_="磁盘写入过慢，录屏已提前结束";
        }else{
            queue_.push_back(packet);queuedBytes_+=packet.data->size();
        }
        ready_.notify_one();
    }
};
}

