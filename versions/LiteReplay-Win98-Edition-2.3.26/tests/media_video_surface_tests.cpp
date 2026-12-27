#include "media_video_surface.hpp"
#include <cassert>

using namespace lr;

int main(){
    check(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED),"COM");
    check(MFStartup(MF_VERSION),"Media Foundation");
    HWND target=CreateWindowW(L"STATIC",L"",WS_POPUP,0,0,8,8,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    HDC screen=GetDC(nullptr),dc=CreateCompatibleDC(screen);
    HBITMAP bitmap=CreateCompatibleBitmap(screen,8,8);
    auto old=SelectObject(dc,bitmap);
    ReleaseDC(nullptr,screen);
    assert(target&&dc&&bitmap&&old);
    {
        MediaVideoSurface surface(target,{4,2},1.0);
        surface.setFormat(8,4,true,true);
        RECT view{0,0,8,8};
        constexpr auto bars=RGB(7,13,19);
        auto draw=[&]{
            assert(surface.draw(dc,view,bars));
            assert(GetPixel(dc,3,0)==bars&&GetPixel(dc,3,7)==bars);
            return GetPixel(dc,3,3);
        };
        auto submit=[&](LONGLONG at,BYTE gray,bool padded=false){
            std::vector<BYTE> data(padded?48:12,128);
            for(int row=0;row<2;++row)std::fill_n(data.begin()+row*(padded?8:4),4,gray);
            check(surface.OnProcessSample(MFMediaType_Video,0,at,83333,data.data(),DWORD(data.size())),"Frame");
        };
        assert(!surface.draw(dc,view,bars));
        submit(0,50,true);
        assert(draw()==RGB(50,50,50));
        submit(83333,120);
        submit(166667,240);
        submit(83333,15); // a delayed frame cannot replace the newest sample
        assert(draw()==RGB(240,240,240));
        surface.beginSeek();
        submit(250000,0);
        assert(draw()==RGB(240,240,240));
        surface.OnClockStart(0,0);
        submit(0,160);
        surface.OnClockPause(0);
        submit(83333,0);
        assert(surface.drainedWhilePaused()&&draw()==RGB(160,160,160));
        surface.OnClockRestart(0);
        submit(166667,90);
        assert(draw()==RGB(90,90,90));
        BYTE truncated[4]{};
        surface.OnProcessSample(MFMediaType_Video,0,250000,83333,truncated,sizeof(truncated));
        assert(draw()==RGB(90,90,90));

        ComPtr<IMFPresentationClock> clock;
        ComPtr<IMFPresentationTimeSource> source;
        check(MFCreatePresentationClock(&clock),"Clock");
        check(MFCreateSystemTimeSource(&source),"Time source");
        check(clock->SetTimeSource(source.Get()),"Set clock");
        check(clock->Start(5000000),"Start clock");
        surface.OnSetPresentationClock(clock.Get());
        surface.OnClockStart(0,5000000);
        submit(4000000,100);
        submit(4100000,0); // well past its deadline
        assert(draw()==RGB(100,100,100));
        MFTIME now=0;
        check(clock->GetTime(&now),"Read clock");
        const auto next=now+300000;
        submit(next,210);
        check(clock->GetTime(&now),"Read clock");
        assert(now>=next-10000&&draw()==RGB(210,210,210));
        std::thread waiting([&]{
            check(CoInitializeEx(nullptr,COINIT_MULTITHREADED),"Worker COM");
            submit(now+50000000,20);
            CoUninitialize();
        });
        Sleep(20);
        surface.detach();
        waiting.join();
        assert(draw()==RGB(210,210,210));
        clock->Stop();
    }
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);DestroyWindow(target);
    MFShutdown();CoUninitialize();
}
