#pragma once
#include "media_playback.hpp"
#include "absolute_trackbar.hpp"
#include "recording_markers.hpp"
#include "ui_theme.hpp"
#include <wincodec.h>

namespace lr {
class MediaViewer {
    enum { Video=2100,Clock,Seek,Play,Pause,Stop,SizePreset,Markers };
    static constexpr UINT_PTR tick=1;
    HWND owner_,window_{},video_{},clock_{},seek_{},markersBox_{};
    HFONT font_;
    std::function<const wchar_t*(const char*)> translate_;
    std::filesystem::path path_;
    MediaPlayback playback_;
    RecordingMarkers markers_;
    HBITMAP image_{};
    SIZE originalSize_{};
    bool imageMode_=false,compact_=false,dragging_=false;

    const wchar_t* tr(const char* key)const{return translate_(key);}
    void status(const std::wstring& value){SetWindowTextW(clock_,value.c_str());}
    static LRESULT CALLBACK videoProc(HWND window,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
        auto& viewer=*reinterpret_cast<MediaViewer*>(data);
        if(msg==WM_ERASEBKGND)return 1;
        if(msg==WM_PAINT){
            PAINTSTRUCT ps{};HDC dc=BeginPaint(window,&ps);
            RECT rect{};GetClientRect(window,&rect);
            if(!viewer.playback_.draw(dc,rect)){
                FillRect(dc,&rect,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
                drawMediaBitmap(dc,rect,viewer.image_);
            }
            EndPaint(window,&ps);return 0;
        }
        return DefSubclassProc(window,msg,w,l);
    }
    static LRESULT CALLBACK proc(HWND window,UINT msg,WPARAM w,LPARAM l){
        if(msg==WM_NCCREATE){
            auto* self=static_cast<MediaViewer*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));self->window_=window;
        }
        auto* self=reinterpret_cast<MediaViewer*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if(!self)return DefWindowProcW(window,msg,w,l);
        try{
            switch(msg){
            case WM_GETMINMAXINFO:reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize={350,255};return 0;
            case WM_ERASEBKGND:lr_ui::paint(window,reinterpret_cast<HDC>(w));return 1;
            case WM_CTLCOLORSTATIC:case WM_CTLCOLORLISTBOX:return lr_ui::color(window,msg,w,l);
            case WM_SIZE:self->layout();return 0;
            case WM_HSCROLL:
                if(reinterpret_cast<HWND>(l)==self->seek_&&self->playback_.ready()&&self->playback_.duration()>0){
                    self->dragging_=LOWORD(w)==TB_THUMBTRACK;
                    const auto fraction=SendMessageW(self->seek_,TBM_GETPOS,0,0);
                    const auto duration=self->playback_.duration();
                    const auto target=(duration-1)/10000*fraction+(duration-1)%10000*fraction/10000;
                    if(!self->dragging_)self->playback_.seek(target);
                    self->showTime(target);
                }
                return 0;
            case WM_TIMER:if(w==tick){self->update();return 0;}break;
            case WM_COMMAND:
                if(LOWORD(w)==IDCANCEL){DestroyWindow(window);return 0;}
                if(LOWORD(w)==SizePreset){self->compact_=!self->compact_;self->sizeToPreset(false);self->localize();return 0;}
                if(!self->imageMode_){
                    if(LOWORD(w)==Play){if(self->playback_.active())self->playback_.play();else self->start();return 0;}
                    if(LOWORD(w)==Pause){self->playback_.pause();return 0;}
                    if(LOWORD(w)==Stop){self->stopVideo();return 0;}
                    if(LOWORD(w)==Markers&&HIWORD(w)==CBN_SELCHANGE){self->jump();return 0;}
                }
                break;
            case WM_DESTROY:self->reset();return 0;
            case WM_NCDESTROY:
                self->window_=self->video_=self->clock_=self->seek_=self->markersBox_=nullptr;
                SetWindowLongPtrW(window,GWLP_USERDATA,0);
                break;
            }
        }catch(const std::exception& e){
            self->stopVideo();
            self->status(wide(e.what()));
        }
        return DefWindowProcW(window,msg,w,l);
    }
    HWND add(const wchar_t* type,int id,DWORD style=0,DWORD edge=0){
        auto control=CreateWindowExW(edge,type,L"",WS_CHILD|WS_VISIBLE|style,0,0,1,1,window_,
            reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
        if(!control)throw std::runtime_error("Cannot create player controls / 无法创建播放器控件");
        SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(font_),FALSE);
        return control;
    }
    void create(){
        static const bool registered=[]{
            WNDCLASSW cls{};cls.lpfnWndProc=proc;cls.hInstance=GetModuleHandleW(nullptr);
            cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.lpszClassName=L"LiteReplayMediaViewer";
            return RegisterClassW(&cls)!=0||GetLastError()==ERROR_CLASS_ALREADY_EXISTS;
        }();
        if(!registered||!CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_CONTROLPARENT,L"LiteReplayMediaViewer",L"",
            WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,420,310,owner_,nullptr,
            GetModuleHandleW(nullptr),this))
            throw std::runtime_error("Cannot open media player / 无法打开播放器");
        try{
            video_=add(L"STATIC",Video,SS_BLACKRECT,WS_EX_CLIENTEDGE);
            if(!SetWindowSubclass(video_,videoProc,1,reinterpret_cast<DWORD_PTR>(this)))
                throw std::runtime_error("Cannot initialize the media surface");
            clock_=add(L"STATIC",Clock,SS_LEFT|SS_CENTERIMAGE|SS_ENDELLIPSIS);
            seek_=add(TRACKBAR_CLASSW,Seek,WS_TABSTOP);
            enableAbsoluteTrackbar(seek_);
            SendMessageW(seek_,TBM_SETRANGE,TRUE,MAKELPARAM(0,10000));
            for(int id:{Play,Pause,Stop,SizePreset})add(L"BUTTON",id,WS_TABSTOP);
            markersBox_=add(WC_COMBOBOXW,Markers,CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL);
            lr_ui::apply(window_);lr_ui::caption(window_);
        }catch(...){DestroyWindow(window_);throw;}
    }
    void layout(){
        if(!markersBox_)return;
        RECT bounds{};GetClientRect(window_,&bounds);
        const int width=bounds.right,height=bounds.bottom;
        const int bottom=imageMode_?44:114;
        auto place=[&](HWND control,int x,int y,int w,int h){MoveWindow(control,x,y,std::max(1,w),std::max(1,h),TRUE);};
        place(video_,8,8,width-16,height-bottom-8);
        place(clock_,10,height-bottom+2,width-(imageMode_?104:20),22);
        place(seek_,8,height-89,width-16,23);
        for(int id:{Play,Pause,Stop})place(GetDlgItem(window_,id),8+(id-Play)*71,height-61,66,27);
        place(GetDlgItem(window_,SizePreset),width-89,height-(imageMode_?37:61),81,27);
        place(markersBox_,8,height-29,width-16,185);
        InvalidateRect(video_,nullptr,TRUE);
    }
    void sizeToPreset(bool center){
        MONITORINFO monitor{sizeof monitor};
        if(!GetMonitorInfoW(MonitorFromWindow(owner_,MONITOR_DEFAULTTONEAREST),&monitor))return;
        const auto& work=monitor.rcWork;
        const int width=std::min(compact_?406:704,int(work.right-work.left));
        const int height=std::min(compact_?306:504,int(work.bottom-work.top));
        RECT before{};GetWindowRect(window_,&before);
        const int x=center?work.left+(work.right-work.left-width)/2:
            std::clamp(int(before.left),int(work.left),int(work.right)-width);
        const int y=center?work.top+(work.bottom-work.top-height)/2:
            std::clamp(int(before.top),int(work.top),int(work.bottom)-height);
        if(IsZoomed(window_))ShowWindow(window_,SW_RESTORE);
        SetWindowPos(window_,nullptr,x,y,width,height,SWP_NOZORDER|SWP_NOACTIVATE);
    }
    void showTime(LONGLONG time){
        auto display=recordingMarkerTime(time/10000);
        if(playback_.duration()>0)display+=L" / "+recordingMarkerTime(playback_.duration()/10000);
        status(display);
    }
    void controls(){
        for(int id:{Seek,Play,Pause,Stop,Markers})ShowWindow(GetDlgItem(window_,id),imageMode_?SW_HIDE:SW_SHOWNA);
        EnableWindow(seek_,playback_.ready()&&playback_.duration()>0);
        EnableWindow(GetDlgItem(window_,Play),!playback_.active()||playback_.ready());
        EnableWindow(GetDlgItem(window_,Pause),playback_.ready());
        EnableWindow(GetDlgItem(window_,Stop),playback_.active());
        EnableWindow(markersBox_,!markers_.times.empty());
    }
    void start(std::optional<LONGLONG> at={}){
        playback_.open(video_,path_.wstring(),markers_.durationMs*10000,at);
        if(!SetTimer(window_,tick,100,nullptr)){stopVideo();throw std::runtime_error("Cannot start playback timer");}
        status(tr("lib.loading"));controls();
    }
    void stopVideo(){
        KillTimer(window_,tick);playback_.stop();dragging_=false;
        if(seek_)SendMessageW(seek_,TBM_SETPOS,TRUE,0);
        if(video_)InvalidateRect(video_,nullptr,TRUE);
        if(markersBox_){showTime(0);controls();}
    }
    void reset(){
        KillTimer(window_,tick);playback_.stop();dragging_=false;
        if(image_){DeleteObject(image_);image_=nullptr;}
        originalSize_={};
    }
    void update(){
        const auto change=playback_.pump();
        if(change==MediaPlayback::Update::Ended){stopVideo();return;}
        if(change==MediaPlayback::Update::Ready)controls();
        if(dragging_)return;
        if(auto time=playback_.position()){
            showTime(*time);
            const auto duration=playback_.duration();
            if(duration>0)SendMessageW(seek_,TBM_SETPOS,TRUE,LPARAM(10000.0*std::min(*time,duration)/duration));
        }
    }
    void jump(){
        const auto index=SendMessageW(markersBox_,CB_GETCURSEL,0,0);
        if(index<=0||size_t(index)>markers_.times.size())return;
        SendMessageW(markersBox_,CB_SETCURSEL,0,0);
        const auto time=markers_.times[size_t(index-1)]*10000;
        if(playback_.active())playback_.seek(time);else start(time);
    }
    void loadImage(){
        ComPtr<IWICImagingFactory> factory;
        check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)),"Create image decoder");
        ComPtr<IWICBitmapDecoder> decoder;
        check(factory->CreateDecoderFromFilename(path_.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder),"Open PNG");
        ComPtr<IWICBitmapFrameDecode> frame;check(decoder->GetFrame(0,&frame),"Read PNG frame");
        UINT width=0,height=0;check(frame->GetSize(&width,&height),"Read PNG dimensions");
        if(!width||!height||width>16384||height>16384||uint64_t(width)*height>64*1024*1024)
            throw std::runtime_error("PNG dimensions exceed the viewer limit / 图片尺寸超出查看限制");
        originalSize_={LONG(width),LONG(height)};
        const double scale=std::min({1.,1920.0/width,1080.0/height});
        ComPtr<IWICBitmapSource> source;
        if(scale<1){
            width=std::max(1U,UINT(width*scale));height=std::max(1U,UINT(height*scale));
            ComPtr<IWICBitmapScaler> scaler;check(factory->CreateBitmapScaler(&scaler),"Create PNG scaler");
            check(scaler->Initialize(frame.Get(),width,height,WICBitmapInterpolationModeFant),"Scale PNG");
            check(scaler.As(&source),"Use scaled PNG");
        }else check(frame.As(&source),"Use PNG pixels");
        ComPtr<IWICFormatConverter> pixels;check(factory->CreateFormatConverter(&pixels),"Create image converter");
        check(pixels->Initialize(source.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom),"Convert PNG");
        BITMAPINFO bitmap{};bitmap.bmiHeader={sizeof(BITMAPINFOHEADER),LONG(width),-LONG(height),1,32,BI_RGB};
        void* data=nullptr;image_=CreateDIBSection(nullptr,&bitmap,DIB_RGB_COLORS,&data,nullptr,0);
        if(!image_||!data)throw std::runtime_error("Cannot allocate image surface");
        check(pixels->CopyPixels(nullptr,width*4,width*height*4,static_cast<BYTE*>(data)),"Decode PNG pixels");
    }
public:
    MediaViewer(HWND owner,HFONT font,std::function<const wchar_t*(const char*)> translate):
        owner_(owner),font_(font),translate_(std::move(translate)){}
    ~MediaViewer(){close();}
    void close(){if(window_)DestroyWindow(window_);}
    void closeAsset(const std::filesystem::path& path){
        if(window_&&!_wcsicmp(path_.c_str(),path.c_str()))close();
    }
    bool dialog(MSG& msg){return window_&&IsDialogMessageW(window_,&msg);}
    void localize(){
        if(!markersBox_)return;
        const auto title=std::wstring(tr("viewer.title"))+L" · "+path_.filename().wstring();
        SetWindowTextW(window_,title.c_str());
        SetDlgItemTextW(window_,Play,tr("lib.transport_play"));SetDlgItemTextW(window_,Pause,tr("lib.transport_pause"));
        SetDlgItemTextW(window_,Stop,tr("lib.transport_stop"));SetDlgItemTextW(window_,SizePreset,tr(compact_?"viewer.standard":"viewer.compact"));
        SendMessageW(markersBox_,CB_RESETCONTENT,0,0);
        SendMessageW(markersBox_,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(tr(markers_.times.empty()?"lib.no_markers":"lib.choose_marker")));
        for(auto time:markers_.times){
            const auto label=recordingMarkerTime(time);
            SendMessageW(markersBox_,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        }
        SendMessageW(markersBox_,CB_SETCURSEL,0,0);
        controls();
    }
    void open(const std::filesystem::path& path,bool image,RecordingMarkers markers,std::optional<LONGLONG> at={}){
        if(!std::filesystem::is_regular_file(path))throw std::runtime_error("Media file missing / 找不到素材文件");
        const bool created=!window_;
        if(created)create();
        reset();path_=path;imageMode_=image;markers_=std::move(markers);
        try{
            localize();layout();
            if(created)sizeToPreset(true);
            if(imageMode_){
                loadImage();status(std::to_wstring(originalSize_.cx)+L" × "+std::to_wstring(originalSize_.cy));
                InvalidateRect(video_,nullptr,TRUE);
            }
            if(IsIconic(window_))ShowWindow(window_,SW_RESTORE);else ShowWindow(window_,SW_SHOW);
            SetForegroundWindow(window_);
            if(!imageMode_)start(at);
        }catch(...){close();throw;}
    }
};
}
