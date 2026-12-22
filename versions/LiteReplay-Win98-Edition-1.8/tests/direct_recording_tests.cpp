#include "direct_recording.hpp"
#include "replay_buffer.hpp"
#include <future>
#include <iostream>

using namespace lr;
namespace fs=std::filesystem;

namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}

// Two tiny FFmpeg-encoded elementary-stream samples: a solid 16x16 MPEG-4
// intra frame and a silent mono AAC-LC frame. The capture runtime only ships
// muxers; the external integration check opens the output with the editor's decoders.
struct Fixture {
    std::vector<Params> codecs;
    std::vector<Packet> packets;
    int fps=10;
    int64_t duration=1600000;

    Fixture(){
        auto make=[&](AVMediaType type,AVCodecID id,std::initializer_list<uint8_t> header){
            Params params(avcodec_parameters_alloc(),ParamsDelete{});
            if(!params)throw std::bad_alloc();
            params->codec_type=type;params->codec_id=id;
            params->extradata_size=int(header.size());
            params->extradata=static_cast<uint8_t*>(av_mallocz(header.size()+AV_INPUT_BUFFER_PADDING_SIZE));
            if(!params->extradata)throw std::bad_alloc();
            std::copy(header.begin(),header.end(),params->extradata);
            codecs.push_back(params);return params;
        };
        auto video=make(AVMEDIA_TYPE_VIDEO,AV_CODEC_ID_MPEG4,{
            0,0,1,0xb0,1,0,0,1,0xb5,0x89,0x13,0,0,1,0,0,0,1,0x20,0,0xc4,0x8d,0x88,0,0x55,0,0x84,2,0x14,0x63});
        video->width=video->height=16;video->format=AV_PIX_FMT_YUV420P;
        auto audio=make(AVMEDIA_TYPE_AUDIO,AV_CODEC_ID_AAC,{0x11,0x88,0x56,0xe5,0});
        audio->sample_rate=48000;audio->frame_size=1024;
        av_channel_layout_default(&audio->ch_layout,1);
        auto image=std::make_shared<const std::vector<uint8_t>>(std::initializer_list<uint8_t>{
            0,0,1,0xb3,0,0x10,7,0,0,1,0xb6,0x10,0xc0,0xa3,0x0b,0x8d,0xb0,0xcc,0x11,0xdf});
        auto silence=std::make_shared<const std::vector<uint8_t>>(std::initializer_list<uint8_t>{1,0x18,0x20,7});
        for(int i=0;i<16;i++)packets.push_back({image,0,i*100000,i*100000,100000,true});
        for(int i=0;i<75;i++){
            auto us=[](int n){return av_rescale(n*1024,1000000,48000);};
            packets.push_back({silence,1,us(i),us(i),us(i+1)-us(i),true});
        }
        std::stable_sort(packets.begin(),packets.end(),[](const Packet& a,const Packet& b){return a.pts<b.pts;});
    }
};
using Result=std::pair<std::wstring,std::string>;
struct Completion {
    std::promise<Result> promise;
    auto callback(){return [this](const std::wstring& path,const std::string& error){promise.set_value({path,error});};}
    Result wait(){
        auto future=promise.get_future();
        require(future.wait_for(std::chrono::seconds(8))==std::future_status::ready,"worker timeout");
        return future.get();
    }
};
}

// The integration runner supplies a fresh output directory.
int main(int argc,char** argv){
    try{
        require(argc==2,"usage: direct_recording_tests output-directory");
        Fixture fixture;
        Config config;
        config.folder=fs::absolute(argv[1]).wstring();config.fps=fixture.fps;config.seconds=1;
        // Actual audio/video packets drive the same writer as the production capture loop.
        DirectRecording recording;
        for(const auto& container:{"mp4","mkv"}){
            config.container=container;
            Completion done;
            recording.start(config,done.callback());
            require(recording.active()&&recording.keyRequest()!=0,"recording did not arm");
            bool refused=false;
            try{recording.start(config,{});}catch(const std::exception&){refused=true;}
            require(refused,"duplicate recording accepted");
            const auto epoch=clock100ns();
            // An already buffered frame from before the button click must never be saved.
            for(const auto& p:fixture.packets)recording.accept(p,config,fixture.codecs,epoch-2*fixture.duration*10);
            require(recording.keyRequest()!=0,"old video was accepted");
            ReplayBuffer replay;
            replay.initialize(config);replay.publish(config,fixture.codecs);
            std::shared_ptr<Session> pending;
            size_t pendingBytes=0;
            constexpr int repeats=12;
            for(int i=0;i<repeats;i++){
                if(i==3){
                    pending=replay.current();pendingBytes=pending->ring.bytes();
                    Config game=config;
                    game.folder=(fs::path(config.folder)/"GameB").wstring();game.seconds=2;
                    game.fps=60;game.mbps=100;game.prefix=L"GameB";
                    replay.configure(game);
                    auto next=replay.current();
                    require(pendingBytes>0&&pending!=next&&next->ring.bytes()==0,"game switch retained old replay");
                    require(next->config.folder==game.folder&&next->config.prefix==game.prefix&&next->config.seconds==2,
                        "game replay target did not change");
                    require(next->config.fps==config.fps&&next->config.mbps==config.mbps,"incorrect encoder metadata");
                    auto sample=fixture.packets.front();
                    replay.accept(sample,next->acceptAfter-1);
                    sample.key=false;replay.accept(sample,next->acceptAfter+1);
                    require(next->ring.bytes()==0,"old or dependent video entered new game replay");
                }
                if(i==5)replay.setEnabled(false);
                if(i==7)replay.setEnabled(true);
                for(auto p:fixture.packets){
                    p.pts+=i*fixture.duration;p.dts+=i*fixture.duration;
                    recording.accept(p,config,fixture.codecs,epoch);
                    replay.accept(std::move(p),epoch);
                }
                if(i==5)require(!replay.current(),"standalone recording retained replay data");
            }
            // Stop while packets remain queued. The MKV case simulates capture interruption.
            const std::string interruption=config.container=="mkv"?"test capture interruption":"";
            recording.stop(interruption);
            const auto result=done.wait();
            require(result.second==interruption&&!result.first.empty(),"recording finalization failed");
            require(fs::file_size(result.first)>0,"file is empty");
            require(pending->ring.bytes()==pendingBytes&&pending->config.folder==config.folder,"pending old game save changed");
            require(replay.current()->ring.duration()==2000000,"new game replay length not applied");
            std::cout<<container<<" "<<utf8(result.first)<<"\n";
        }
        Completion early;
        recording.start(config,early.callback());recording.stop();
        const auto result=early.wait();
        require(result.first.empty()&&!result.second.empty(),"stopping before first frame reported success");
        for(const auto& file:fs::directory_iterator(config.folder))
            require(file.path().extension()!=L".partial","unfinished partial file");
        std::cout<<"PASS: keyframe boundary, independent ring, complete MP4/MKV, interruption, early stop\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
