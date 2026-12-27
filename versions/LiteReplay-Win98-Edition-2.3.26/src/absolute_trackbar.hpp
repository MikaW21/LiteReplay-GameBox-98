#pragma once
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <algorithm>
#include <cmath>

namespace lr {
inline constexpr UINT_PTR absoluteTrackbarId=0x235;

inline double trackbarFraction(HWND slider,int x){
    RECT channel{};
    SendMessageW(slider,TBM_GETCHANNELRECT,0,reinterpret_cast<LPARAM>(&channel));
    // The native channel already excludes both end margins.
    const int first=channel.left,last=channel.right-1;
    if(last<=first)return 0;
    return std::clamp(double(x-first)/(last-first),0.0,1.0);
}

inline void positionTrackbarAt(HWND slider,int x){
    const double fraction=trackbarFraction(slider,x);
    const auto low=SendMessageW(slider,TBM_GETRANGEMIN,0,0),high=SendMessageW(slider,TBM_GETRANGEMAX,0,0);
    const auto position=low+std::llround(fraction*(high-low));
    SendMessageW(slider,TBM_SETPOS,TRUE,LPARAM(position));
    InvalidateRect(slider,nullptr,FALSE);
}

inline void notifyAbsoluteTrackbar(HWND slider,UINT event){
    const auto position=SendMessageW(slider,TBM_GETPOS,0,0);
    SendMessageW(GetParent(slider),WM_HSCROLL,MAKEWPARAM(event,position),reinterpret_cast<LPARAM>(slider));
}

inline LRESULT CALLBACK absoluteTrackbarProc(HWND slider,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR dragging){
    switch(msg){
    case WM_LBUTTONDOWN:case WM_LBUTTONDBLCLK:{
        if(!IsWindowEnabled(slider))break;
        RECT thumb{};
        SendMessageW(slider,TBM_GETTHUMBRECT,0,reinterpret_cast<LPARAM>(&thumb));
        const POINT cursor{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
        if(PtInRect(&thumb,cursor))break; // Preserve native thumb drag and its grab offset.
        SetFocus(slider);
        SetCapture(slider);
        if(GetCapture()!=slider)break;
        SetWindowSubclass(slider,absoluteTrackbarProc,id,1);
        positionTrackbarAt(slider,cursor.x);
        notifyAbsoluteTrackbar(slider,TB_THUMBTRACK);
        return 0;}
    case WM_MOUSEMOVE:
        if(dragging){
            const auto old=SendMessageW(slider,TBM_GETPOS,0,0);
            positionTrackbarAt(slider,GET_X_LPARAM(l));
            if(old!=SendMessageW(slider,TBM_GETPOS,0,0))notifyAbsoluteTrackbar(slider,TB_THUMBTRACK);
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if(dragging){
            positionTrackbarAt(slider,GET_X_LPARAM(l));
            SetWindowSubclass(slider,absoluteTrackbarProc,id,0);
            if(GetCapture()==slider)ReleaseCapture();
            notifyAbsoluteTrackbar(slider,TB_THUMBPOSITION);
            return 0;
        }
        break;
    case WM_CANCELMODE:case WM_CAPTURECHANGED:
        if(dragging){
            SetWindowSubclass(slider,absoluteTrackbarProc,id,0);
            if(GetCapture()==slider)ReleaseCapture();
            notifyAbsoluteTrackbar(slider,TB_THUMBPOSITION);
            return 0;
        }
        break;
    case WM_NCDESTROY:RemoveWindowSubclass(slider,absoluteTrackbarProc,id);break;
    }
    return DefSubclassProc(slider,msg,w,l);
}

inline void enableAbsoluteTrackbar(HWND slider){
    SetWindowSubclass(slider,absoluteTrackbarProc,absoluteTrackbarId,0);
}
}
