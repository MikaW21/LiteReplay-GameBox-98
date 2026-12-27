#pragma once
#include "common.hpp"

namespace lr {
struct Session {
    Config config;
    std::vector<Params> codecs;
    PacketRing ring;
    const int64_t acceptAfter;

    Session(Config output,const std::vector<Params>& params,int64_t boundary)
        :config(std::move(output)),codecs(params),ring(config.seconds,config.memoryMiB*1024*1024),acceptAfter(boundary){}
};

// Session references stay alive for saves already accepted by the disk writer.
// Capture publishes its actual codec settings once per encoder initialization.
class ReplayBuffer {
    mutable std::mutex mutex_;
    Config target_,captured_;
    std::vector<Params> codecs_;
    std::shared_ptr<Session> session_;
    bool enabled_=true;
    int64_t boundary_=0;
    std::atomic<uint64_t> generation_{0};

    void reset(){
        session_.reset();
        if(!enabled_||codecs_.empty())return;
        Config output=captured_;
        output.folder=target_.folder;output.prefix=target_.prefix;output.container=target_.container;
        output.seconds=target_.seconds;output.memoryMiB=target_.memoryMiB;
        session_=std::make_shared<Session>(std::move(output),codecs_,boundary_);
        ++generation_;
    }
public:
    void initialize(const Config& target){
        std::lock_guard<std::mutex> lock(mutex_);
        target_=target;boundary_=0;codecs_.clear();session_.reset();
    }
    void publish(const Config& captured,const std::vector<Params>& codecs){
        std::lock_guard<std::mutex> lock(mutex_);
        captured_=captured;codecs_=codecs;reset();
    }
    void unpublish(){
        std::lock_guard<std::mutex> lock(mutex_);
        codecs_.clear();session_.reset();
    }
    void configure(const Config& target){
        std::lock_guard<std::mutex> lock(mutex_);
        target_=target;boundary_=clock100ns();reset();
    }
    void setEnabled(bool enabled){
        std::lock_guard<std::mutex> lock(mutex_);
        if(enabled_==enabled)return;
        enabled_=enabled;boundary_=clock100ns();reset();
    }
    uint64_t keyRequest()const{return generation_.load();}
    std::shared_ptr<Session> current()const{
        std::lock_guard<std::mutex> lock(mutex_);return session_;
    }
    void accept(Packet p,int64_t epoch){
        auto s=current();
        if(s&&epoch+p.pts*10>=s->acceptAfter)s->ring.push(std::move(p));
    }
};
}
