#pragma once
#include "paint.h"
#include <windowsx.h>
#include <algorithm>

// A short-lived owned popup. Capture handles clicks outside, the modal loop
// continues dispatching the application's timers and activation messages.
struct OptionList:Canvas {
    const std::vector<std::wstring>& labels;
    int current,highlight,first=0,rows=0,width=0,dpi=96,result=-1;
    bool done=false;
    OptionList(const std::vector<std::wstring>& v,int at):labels(v),current(at),highlight(std::max(0,at)){}
    int px(int v)const{return MulDiv(v,dpi,96);}
    int dip(int v)const{return MulDiv(v,96,dpi);}
    void reveal(){first=std::clamp(first,std::max(0,highlight-rows+1),highlight);}
    void paint(HDC dc,RECT r){
        verify(rt->BindDC(dc,&r));rt->SetDpi(float(dpi),float(dpi));
        rt->BeginDraw();rt->Clear(D2D1::ColorF(0x303135));
        frame({1,1,width-2,rows*34+10},0x48494c,7);
        for(int n=0;n<rows;n++){
            int index=first+n;
            Box b{5,6+n*34,width-10,33};
            if(index==highlight||index==current)fill(b,index==highlight?0x434448:selectedBg,5);
            if(index==current)icon({9,b.y,21,b.h},Icon::Check,gold,16);
            text({36,b.y,width-46,b.h},labels[index],index==current?gold:white);
        }
        if(rows<int(labels.size())){
            int track=34*rows-6;
            fill({width-5,8+first*track/int(labels.size()),3,track*rows/int(labels.size())},dim,1);
        }
        rt->EndDraw();
    }
    LRESULT message(HWND h,UINT m,WPARAM w,LPARAM l){
        int n=int(labels.size());
        switch(m){
        case WM_ERASEBKGND:return 1;
        case WM_PRINTCLIENT:case WM_PAINT:{
            PAINTSTRUCT ps{};RECT rc;GetClientRect(h,&rc);
            HDC dc=m==WM_PAINT?BeginPaint(h,&ps):(HDC)w;
            try{paint(dc,rc);}catch(...){done=true;}
            if(m==WM_PAINT)EndPaint(h,&ps);return 0;
        }
        case WM_MOUSEMOVE:case WM_LBUTTONDOWN:case WM_LBUTTONUP:{
            int x=dip(GET_X_LPARAM(l)),y=dip(GET_Y_LPARAM(l))-6;
            if(x<0||x>=width||y<0||y>=rows*34){
                if(m==WM_LBUTTONDOWN)done=true;
            }else{
                int next=first+y/34;
                if(highlight!=next){highlight=next;InvalidateRect(h,nullptr,FALSE);}
                if(m==WM_LBUTTONUP){result=highlight;done=true;}
            }
            return 0;
        }
        case WM_MOUSEWHEEL:
            first=std::clamp(first+(GET_WHEEL_DELTA_WPARAM(w)>0?-2:2),0,n-rows);
            highlight=std::clamp(highlight,first,first+rows-1);InvalidateRect(h,nullptr,FALSE);return 0;
        case WM_KEYDOWN:
            if(w==VK_ESCAPE||w==VK_TAB)done=true;
            if(w==VK_RETURN||w==VK_SPACE){result=highlight;done=true;}
            if(w==VK_UP||w==VK_DOWN)highlight=(highlight+(w==VK_DOWN?1:n-1))%n;
            if(w==VK_HOME)highlight=0;
            if(w==VK_END)highlight=n-1;
            reveal();InvalidateRect(h,nullptr,FALSE);return 0;
        case WM_KILLFOCUS:case WM_RBUTTONDOWN:case WM_CANCELMODE:case WM_CAPTURECHANGED:case WM_CLOSE:case WM_DESTROY:
            done=true;return 0;
        }
        return DefWindowProcW(h,m,w,l);
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
        if(m==WM_NCCREATE)SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)((CREATESTRUCT*)l)->lpCreateParams);
        auto p=(OptionList*)GetWindowLongPtrW(h,GWLP_USERDATA);
        return p?p->message(h,m,w,l):DefWindowProcW(h,m,w,l);
    }
    int show(HWND anchor,RECT r){
        dpi=GetDpiForWindow(anchor);
        MONITORINFO mi{sizeof(mi)};
        GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST),&mi);
        auto area=mi.rcWork;
        width=std::min(dip(area.right-area.left),std::max(134,dip(r.right-r.left)));
        rows=std::min({8,int(labels.size()),std::max(1,(dip(std::max(area.bottom-r.bottom,r.top-area.top))-18)/34)});
        reveal();
        int height=px(rows*34+12),w=px(width);
        int x=std::clamp<int>(r.left,area.left,area.right-w);
        int y=r.bottom+px(4);
        if(y+height>area.bottom)y=r.top-px(4)-height;
        y=std::clamp<int>(y,area.top,area.bottom-height);
        WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);
        wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.lpszClassName=L"MacroTool.Options";
        RegisterClassW(&wc);
        init();device(false);
        HWND prev=GetFocus();
        HWND h=CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,L"选择",WS_POPUP,x,y,w,height,GetAncestor(anchor,GA_ROOT),nullptr,wc.hInstance,this);
        if(!h)return -1;
        SetWindowRgn(h,CreateRoundRectRgn(0,0,w+1,height+1,px(16),px(16)),FALSE);
        ShowWindow(h,SW_SHOW);SetFocus(h);SetCapture(h);
        MSG msg;
        while(!done){
            int rc=GetMessageW(&msg,nullptr,0,0);
            if(rc<=0){if(!rc)PostQuitMessage(int(msg.wParam));break;}
            if(msg.hwnd==h&&msg.message==WM_SYSKEYDOWN&&msg.wParam==VK_F4){done=true;break;}
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        if(GetCapture()==h)ReleaseCapture();
        DestroyWindow(h);
        if(IsWindow(prev)&&GetActiveWindow()==GetAncestor(prev,GA_ROOT))SetFocus(prev);
        return result;
    }
};
inline int chooseOption(HWND anchor,RECT r,const std::vector<std::wstring>& labels,int selected){
    if(labels.empty())return -1;
    return OptionList(labels,selected).show(anchor,r);
}
