#pragma once
#include "common.h"
#include <algorithm>

inline UINT screenDpi(HMONITOR monitor){
    using Query=HRESULT(WINAPI*)(HMONITOR,int,UINT*,UINT*);
    static auto query=(Query)GetProcAddress(LoadLibraryW(L"shcore.dll"),"GetDpiForMonitor");
    UINT dpi=96,y=96;
    return query&&SUCCEEDED(query(monitor,0,&dpi,&y))?dpi:GetDpiForSystem();
}

// WM_NCCALCSIZE removes all non-client insets. Position is physical, size is DIP.
struct Geometry {
    int x=0,y=0,width=1198,height=780;
    static Geometry capture(RECT r,UINT dpi){
        return {r.left,r.top,MulDiv(r.right-r.left,96,dpi),MulDiv(r.bottom-r.top,96,dpi)};
    }
    RECT fit(RECT work,UINT dpi,bool center=false)const{
        int w=std::min<int>(work.right-work.left,MulDiv(std::max(903,width),dpi,96));
        int h=std::min<int>(work.bottom-work.top,MulDiv(std::max(460,height),dpi,96));
        int l=center?(work.left+work.right-w)/2:std::clamp<int>(x,work.left,work.right-w);
        int t=center?(work.top+work.bottom-h)/2:std::clamp<int>(y,work.top,work.bottom-h);
        return {l,t,l+w,t+h};
    }
    HMONITOR monitor()const{
        return MonitorFromPoint({x+8,y+8},MONITOR_DEFAULTTONEAREST);
    }
    static RECT work(HMONITOR m){
        MONITORINFO info{sizeof(info)};
        if(!GetMonitorInfoW(m,&info))SystemParametersInfoW(SPI_GETWORKAREA,0,&info.rcWork,0);
        return info.rcWork;
    }
};
