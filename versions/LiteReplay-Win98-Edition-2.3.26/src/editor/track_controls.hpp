// Included inside lr_editor, after the preview and project commands.
struct TrimGesture {
    int index=-1,edge=0,origin=0;
    double secondsPerPixel=0,target=0;
    Clip before;
} trimDrag;

void drawStrip(HDC dc,const Clip& clip,RECT video,RECT audio,bool selected){
    const auto* data=track_media::cache.find(clip.path);
    const int width=video.right-video.left;
    RECT view{};GetClipBox(dc,&view);
    int from=std::max(video.left,view.left),to=std::min(video.right,view.right);
    auto at=[&](int x){return clip.in+(clip.out-clip.in)*(x-video.left)/width;};
    if(data&&!data->tiles.empty()&&video.bottom-video.top>=24){
        BITMAPINFO info{};auto& b=info.bmiHeader;
        b.biSize=sizeof(b);b.biWidth=64;b.biHeight=-36;b.biPlanes=1;b.biBitCount=32;
        int height=video.bottom-video.top-2,step=height*16/9;
        int saved=SaveDC(dc);IntersectClipRect(dc,video.left+1,video.top+1,video.right-1,video.bottom-1);
        for(int x=video.left+(from-video.left)/step*step;x<to;x+=step){
            const auto t=at(x+step/2);
            const auto& best=*std::min_element(data->tiles.begin(),data->tiles.end(),[&](auto& a,auto& b){
                return std::abs(a.time-t)<std::abs(b.time-t);
            });
            StretchDIBits(dc,x,video.top+1,step-1,height,0,0,64,36,best.pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);
        }
        RestoreDC(dc,saved);
    }
    if(data&&data->audio&&clip.volume&&clip.duration>0){
        const int middle=(audio.top+audio.bottom)/2,half=std::max(1,int(audio.bottom-audio.top)/2-2);
        auto bucket=[&](int x){return std::clamp(int(at(x)/clip.duration*data->peaks.size()),0,int(data->peaks.size()-1));};
        for(int x=from+1;x<to-1;x+=2){
            int a=bucket(x),z=bucket(std::min(to,x+2));
            float v=*std::max_element(data->peaks.begin()+a,data->peaks.begin()+z+1);
            int extent=int(half*std::sqrt(std::min(1.f,v*clip.volume/100.f)));
            lr_ui::fill(dc,{x,middle-extent,x+1,middle+extent+1},RGB(95,229,196));
        }
    }
    if(selected&&width>=24){
        for(int x:{int(video.left),int(video.right)-8}){
            lr_ui::fill(dc,{x,video.top,x+8,video.bottom},RGB(255,190,88));
            lr_ui::fill(dc,{x+3,video.top+4,x+5,video.bottom-4},RGB(69,47,28));
        }
    }
}

void commitEdge(){
    auto gesture=std::exchange(trimDrag,TrimGesture{});
    if(GetCapture()==timeline)ReleaseCapture();
    if(gesture.index<0||gesture.index!=current||size_t(current)>=project.clips.size()||busy)return;
    auto& clip=project.clips[current];
    if(clip.path!=gesture.before.path||clip.in!=gesture.before.in||clip.out!=gesture.before.out)return;
    auto next=clip;
    (gesture.edge<0?next.in:next.out)=gesture.target;
    if(next.in==clip.in&&next.out==clip.out)return;
    validate(next);stopPreview();clip=next;
    rebuild();selectClip(current);markDirty();
    previewTime=gesture.edge<0?clip.in:std::max(clip.in,clip.out-.04);
    SendMessageW(ui[50],TBM_SETPOS,TRUE,int(10000*(previewTime-clip.in)/(clip.out-clip.in)));
    SetWindowTextW(ui[62],clockText(previewTime).c_str());
    InvalidateRect(timeline,nullptr,FALSE);seekPreview();
}