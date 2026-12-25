// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#include "dialogs.h"
#include "geometry.h"
#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#pragma comment(lib,"uxtheme.lib")
#include <map>
#include "popup.h"
#include <algorithm>
#include <array>
#include <climits>
#include <set>
#include <optional>
#include <string_view>

using std::wstring;
using std::string;
using std::to_wstring;
using TimeUS = long long;
namespace {
const char* codes[]={"left","right","middle","x1","x2"};
const wchar_t* buttons[]={L"左键",L"右键",L"中键",L"X1",L"X2"};
const char* types[]={"click","double","tap","down","up","move","wheel","key_down","key_up","wait"};
const wchar_t* names[]={L"鼠标单击",L"鼠标双击",L"键盘敲击",L"鼠标按下",L"鼠标抬起",L"鼠标移动",L"滚轮",L"键盘按下",L"键盘抬起",L"等待"};
template<size_t N>
int indexOf(const char* (&items)[N], const string& s) {
    for (int i=0; i<int(N); ++i) if(s==items[i]) return i;
    return 0;
}
wstring millis(TimeUS us) {
    wstring s=to_wstring(us/1000);
    if(us%1000){
        s+=L"."+to_wstring(1000+us%1000).substr(1);
        while(s.back()==L'0')s.pop_back();
    }
    return s;
}
wstring keyName(int vk,int scan=0,bool extended=false){
    if(vk>=160 && vk<=165){
        const wchar_t* special[]={L"左 Shift",L"右 Shift",L"左 Ctrl",L"右 Ctrl",L"左 Alt",L"右 Alt"};
        return special[vk-160];
    }
    if(!scan)scan=MapVirtualKeyW(vk,MAPVK_VK_TO_VSC_EX);
    wchar_t buf[96]{};
    if (GetKeyNameTextW(((scan&255)<<16) | ((extended||scan>255)?0x1000000:0),buf,96))return buf;
    return L"VK "+to_wstring(vk);
}
wstring keyText(const J& a) {
    return keyName(a.at("vk").get<int>(),a.at("scan").get<int>(),a.at("extended").get<bool>());
}
string inputId(const J& a){
    if(a.contains("button")) return a.at("button").get<string>();
    return std::to_string(a.at("vk").get<int>())+"."+std::to_string(a.at("scan").get<int>())+(a.at("extended")==true?"+":"-");
}
TimeUS duration(const J& rows,int start,int end){
    TimeUS n=0;
    for(int i=start;i<end;i++) n+=rows[i].value("duration_us",0LL);
    return n;
}
constexpr TimeUS typingGapUs=500'000;
constexpr TimeUS longPressUs=500'000;
enum Mod { Ctrl=1, Alt=2, Shift=4, Win=8 };
int modifier(int vk){
    switch(vk){
    case VK_CONTROL:case VK_LCONTROL:case VK_RCONTROL:return Ctrl;
    case VK_MENU:case VK_LMENU:case VK_RMENU:return Alt;
    case VK_SHIFT:case VK_LSHIFT:case VK_RSHIFT:return Shift;
    case VK_LWIN:case VK_RWIN:return Win;
    default:return 0;
    }
}
// A keycap sequence only. The recording contains no layout, IME or lock state.
wchar_t keycap(int vk,bool shifted){
    if(vk>='A'&&vk<='Z')return wchar_t(shifted?vk:vk+32);
    if(vk>='0'&&vk<='9')return shifted?L")!@#$%^&*("[vk-'0']:wchar_t(vk);
    if(vk==VK_SPACE)return L' ';
    if(vk>=VK_NUMPAD0&&vk<=VK_NUMPAD9)return wchar_t('0'+vk-VK_NUMPAD0);
    if(vk>=VK_MULTIPLY&&vk<=VK_DIVIDE)return L"*+\0-./"[vk-VK_MULTIPLY];
    if(vk>=VK_OEM_1&&vk<=VK_OEM_3)return (shifted?L":+<_>?~":L";=,-./\x60")[vk-VK_OEM_1];
    if(vk>=VK_OEM_4&&vk<=VK_OEM_7)return (shifted?L"{|}\"":L"[\\]'")[vk-VK_OEM_4];
    return 0;
}
wstring modLabel(int mods){
    wstring name;
    if(mods&Ctrl)name+=L"Ctrl + ";
    if(mods&Alt)name+=L"Alt + ";
    if(mods&Shift)name+=L"Shift + ";
    if(mods&Win)name+=L"Win + ";
    if(!name.empty())name.resize(name.size()-3);
    return name;
}
wstring keyLabel(const J& a,int mods){
    auto name=modLabel(mods);
    if(mods)name+=L" + ";
    int vk=a.at("vk");
    if(vk==VK_DELETE)return name+L"Delete";
    if(vk==VK_RETURN)return name+L"Enter";
    if(vk==VK_SPACE)return name+L"Space";
    if(auto ch=keycap(vk,false))return name+wchar_t(vk>='A'&&vk<='Z'?vk:ch);
    return name+keyText(a);
}

struct Keys {
    const J& rows;
    std::vector<Span>& out;
    int previous=-1,up=-1;
    wchar_t preceding=0;
    // A stroke spans one base key or a connected set of overlapping printable keys.
    struct Stroke { int down,up,mods;wstring caps;bool longPress=false; };
    std::vector<Stroke> strokes;

    void append(const Stroke& k,int start,int end,bool linked){
        if(!k.caps.empty()&&previous>=0){
            TimeUS gap=0;
            int j=up+1;
            for(;j<k.down;++j){
                if(rows[j].at("type")=="wait")gap+=rows[j].at("duration_us").get<TimeUS>();
                else if(j>=out[previous].end&&j<start)break;
            }
            if(j==k.down&&gap<=typingGapUs){
                out.resize(previous+1);
                auto& s=out.back();
                if(s.kind!="text"){s.kind="text";s.value=preceding;}
                s.value.append(k.caps,0,257-s.value.size());
                if(s.value.size()==257)s.value.back()=L'…';
                s.elapsed+=duration(rows,s.end,end);
                s.end=end;s.linked=linked;up=k.up;
                return;
            }
        }
        previous=k.caps.empty()?-1:int(out.size());up=k.up;
        if(previous>=0)preceding=k.caps.front();
        bool text=k.caps.size()>1;
        out.push_back({start,end,text?"text":k.longPress?"long":k.mods?"chord":"tap",
            text?k.caps:keyLabel(rows[k.down],k.mods),duration(rows,start,end),linked});
    }

    int block(int start){
        strokes.clear();
        std::array<int,16> held{};
        struct Press {int vk,down;TimeUS time;};
        std::array<Press,256> active;
        int count=0,mods=0,seen=0;
        TimeUS time=0;
        for(int i=start;i<int(rows.size());++i){
            const auto& a=rows[i];
            const auto& t=a.at("type");
            if(t=="wait"){time+=a.at("duration_us").get<TimeUS>();continue;}
            if(t!="key_down"&&t!="key_up")break;
            int vk=a.at("vk"),m=modifier(vk);
            if(vk==VK_PROCESSKEY||vk==VK_PACKET||vk<=0||vk>=255)break;
            if(t=="key_down"){
                if(m){
                    if((mods&m)||(count&&m!=Shift))break;
                    held[m]=i;mods|=m;seen|=m;
                }else{
                    wchar_t ch=(mods&~Shift)?0:keycap(vk,mods&Shift);
                    if(!count)strokes.push_back({i,-1,mods,{}});
                    else if(!ch||strokes.back().caps.empty())break;
                    for(int j=0;j<count;++j)if(active[j].vk==vk)return start;
                    active[count++]={vk,i,time};
                    auto& caps=strokes.back().caps;
                    if(ch&&caps.size()<257)caps+=caps.size()==256?L'…':ch;
                }
                continue;
            }
            if(m){
                if(!(mods&m)||inputId(rows[held[m]])!=inputId(a))break;
                if(!strokes.empty()&&held[m]>strokes.back().down&&m!=Shift)break;
                mods&=~m;
            }else{
                int j=0;while(j<count&&active[j].vk!=vk)++j;
                if(j==count||inputId(rows[active[j].down])!=inputId(a))break;
                auto& k=strokes.back();
                if(time-active[j].time>=longPressUs){
                    if(k.caps.size()>1)break;
                    k.caps.clear();k.longPress=!k.mods;
                }
                k.up=i;active[j]=active[--count];
            }
            if(mods||count)continue;
            if(strokes.empty()){
                bool single=(seen&(seen-1))==0;
                auto name=single?keyText(rows[start]):modLabel(seen);
                out.push_back({start,i+1,single?"tap":"chord",name,time});
                previous=-1;return i+1;
            }

            int pos=start;
            for(int p=0;p<int(strokes.size());++p){
                const auto& k=strokes[p];
                bool shared=p+1<int(strokes.size());
                int end=i+1;
                if(shared){
                    end=k.up+1;
                    int last=end;
                    for(int j=end;j<strokes[p+1].down;++j){
                        if(rows[j].at("type")=="key_down")break;
                        if(rows[j].at("type")=="key_up")last=j+1;
                    }
                    end=last;
                }
                append(k,pos,end,shared);
                pos=end;
                while(shared&&rows[pos].at("type")=="wait"){
                    out.push_back({pos,pos+1,"",{},0,true});++pos;
                }
            }
            return i+1;
        }
        return start;
    }
};

bool displaced(const J& a,const J& b,int tx,int ty){
    return std::abs(a.at("x").get<TimeUS>()-b.at("x").get<TimeUS>())>tx ||
           std::abs(a.at("y").get<TimeUS>()-b.at("y").get<TimeUS>())>ty;
}

constexpr TimeUS wheelGapUs=500'000;
constexpr int wheelRadius=8;

Span wheelRun(const J& rows,int first,int mods){
    const auto& a=rows[first];
    const bool horizontal=a.value("horizontal",false);
    const int delta=a.at("delta");
    Span s{first,first+1,{}};
    if(!delta)return s;
    TimeUS gap=0;
    long long total=delta;
    for(int j=first+1;j<int(rows.size());++j){
        const auto& r=rows[j];
        const auto& t=r.at("type");
        if(t=="wait"){
            gap+=r.at("duration_us").get<TimeUS>();
            if(gap>wheelGapUs)break;
            continue;
        }
        if((t!="move"&&t!="wheel")||displaced(a,r,wheelRadius,wheelRadius))break;
        if(t=="move")continue;
        int d=r.at("delta");
        if(!d||(d>0)!=(delta>0)||r.value("horizontal",false)!=horizontal)break;
        total+=d;s.elapsed+=gap;gap=0;s.end=j+1;
    }
    if(s.end==first+1&&!mods)return s;
    s.kind="scroll";s.wheel=first;s.delta=total;
    if(mods)s.value=modLabel(mods)+L" + ";
    s.value+=horizontal?(delta>0?L"向右滚动":L"向左滚动"):(delta>0?L"向上滚动":L"向下滚动");
    return s;
}
int skipWaits(const J& rows,int i){
    while(i<int(rows.size())&&rows[i].at("type")=="wait")++i;
    return i;
}

} // namespace

std::vector<Span> summarize(const J& rows) {
    std::vector<Span> out;
    Keys keys{rows,out};
    std::set<string> held;
    std::map<string,int> modifiers;
    const int n=int(rows.size()), dx=GetSystemMetrics(SM_CXDOUBLECLK)/2,dy=GetSystemMetrics(SM_CYDOUBLECLK)/2;
    const auto limit=1000LL*GetDoubleClickTime();
    for(int i=0;i<n;){
        const J& a=rows[i];
        const auto& t=a.at("type");
        if(t=="down"||t=="key_down"){
            auto id=inputId(a);
            if(held.empty()&&t=="key_down"){
                if(modifier(a.at("vk"))==Ctrl){
                    int first=skipWaits(rows,i+1);
                    if(first<n&&rows[first].at("type")=="wheel"){
                        auto s=wheelRun(rows,first,Ctrl);
                        int up=skipWaits(rows,s.end);
                        if(s.wheel>=0&&up<n&&rows[up].at("type")=="key_up"&&inputId(rows[up])==id){
                            s.start=i;s.end=up+1;s.elapsed=duration(rows,i,s.end);
                            out.push_back(std::move(s));i=up+1;continue;
                        }
                    }
                }
                int end=keys.block(i);
                if(end>i){i=end;continue;}
            }
            if(held.empty()&&t=="down"){
                int j=i+1;
                bool moves=false,drag=false;
                for(;j<n;j++){
                    const J& b=rows[j];
                    if(b.at("type")=="wait")continue;
                    if(b.at("type")=="move"){
                        moves=true;
                        drag|=displaced(a,b,2,2);
                    } else break;
                }
                if(j<n&&rows[j].at("type")=="up"&&inputId(rows[j])==id){
                    string kind;
                    if(drag||displaced(a,rows[j],0,0))kind=moves?"drag":"endpoints";
                    else kind=duration(rows,i,j)<500000?"click":"hold";
                    int start=i;
                    if(kind=="click"){
                        int p=int(out.size())-1;
                        while(p>=0 && rows[out[p].start].at("type")=="wait") --p;
                        if(p>=0 && out[p].kind=="click"){
                            int prev=out[p].start;
                            if(inputId(rows[prev])==id && duration(rows,prev,i)<=limit &&
                               !displaced(rows[prev],a,dx,dy)){
                                start=prev;
                                kind="double";
                                out.resize(p);
                            }
                        }
                    }
                    out.push_back({start,j+1,kind});
                    i=j+1;
                    continue;
                }
            }
            if(t=="key_down")if(int m=modifier(a.at("vk")))modifiers[id]=m;
            held.insert(id);
        }else if(t=="key_up"||t=="up"){
            auto id=inputId(a);held.erase(id);modifiers.erase(id);
        }else if(t=="wheel"){
            int mods=0;for(auto& [id,flag]:modifiers)mods|=flag;
            auto s=wheelRun(rows,i,mods);
            s.linked=mods&&s.end<n;i=s.end;out.push_back(std::move(s));continue;
        }
        else if(t=="move"&&held.empty()){
            int end=i+1;
            for(int j=i+1;j<n;++j){
                if(rows[j].at("type")=="move")end=j+1;
                else if(rows[j].at("type")!="wait")break;
            }
            out.push_back({i,end,end>i+1?"move":""});
            i=end;
            continue;
        }
        out.push_back({i,i+1,"",{},0,!modifiers.empty()&&i+1<n});
        ++i;
    }
    for(auto& s:out){
        if(s.kind=="text"&&s.value.find_first_not_of(L' ')==wstring::npos)
            s.value=L"Space × "+to_wstring(s.value.size());
    }
    return out;
}

wstring describe(const J& rows,const Span& s){
    const J& a=rows[s.start];
    const string& kind=s.kind.empty()?a.at("type").get_ref<const string&>():s.kind;
    if(s.wheel>=0){
        const auto& sample=rows[s.wheel];
        auto count=to_wstring(std::abs(double(s.delta))/WHEEL_DELTA);
        while(count.back()==L'0')count.pop_back();
        if(count.back()==L'.')count.pop_back();
        return s.value+L"　"+count+L" 格　"+to_wstring(sample.at("x").get<int>())+L", "+
            to_wstring(sample.at("y").get<int>())+L"　"+millis(s.elapsed)+L" ms";
    }
    if(!s.value.empty()){
        wstring label=s.kind=="text"?L"连续输入":s.kind=="chord"?L"组合键":s.kind=="long"?L"长按":L"按键";
        return label+L"　"+s.value+(s.kind=="text"?L"　美式键位":L"")+L"　"+millis(s.elapsed)+L" ms";
    }
    const TimeUS us=duration(rows,s.start,s.end);
    if(kind=="wait") return L"等待　"+millis(us)+L" ms";
    if(a.contains("vk")){
        const auto name=keyText(a);
        return name+(kind=="key_down"?L" 按下":L" 抬起")+L"　VK "+to_wstring(a.at("vk").get<int>())+
               L"　SC "+to_wstring(a.at("scan").get<int>())+(a.value("extended",false)?L"　扩展":L"");
    }
    auto xy=[](const J& r){return L"X "+to_wstring(r.at("x").get<int>())+L"   Y "+to_wstring(r.at("y").get<int>());};
    wstring name=a.contains("button")?buttons[indexOf(codes,a.at("button").get<string>())]:L"";
    if(kind=="wheel"){
        int delta=a.at("delta").get<int>();
        return wstring(a.at("horizontal")==true?L"水平滚轮":L"垂直滚轮")+(delta>0?L" +":L" ")+to_wstring(delta)+L"　"+xy(a);
    }
    if(kind=="drag"||kind=="endpoints"||s.kind=="move"){
        return name+(kind=="drag"?L"拖动":kind=="move"?L"移动":L"拖动（仅端点）")+L"　"+
               xy(a)+L" → "+xy(rows[s.end-1])+L"　"+millis(us)+L" ms";
    }
    if(kind=="click"||kind=="hold") return name+(kind=="hold"?L"长按":L"单击")+L"　"+xy(a)+L"　按住 "+millis(us)+L" ms";
    if(kind=="double"){
        int mid=s.start,second=s.start+1;
        while(mid<s.end&&rows[mid].at("type")!="up") ++mid;
        while(second<s.end&&rows[second].at("type")!="down") ++second;
        return name+L"双击　"+xy(a)+L"　"+millis(duration(rows,s.start,mid))+L" / "+
            millis(duration(rows,mid,second))+L" / "+millis(duration(rows,second,s.end))+L" ms";
    }
    return name+(kind=="down"?L"按下":kind=="up"?L"抬起":L"鼠标移动")+L"　"+xy(a);
}


namespace {
struct Overlay {
    HWND wnd{};
    int x=GetSystemMetrics(SM_XVIRTUALSCREEN),y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    int w=GetSystemMetrics(SM_CXVIRTUALSCREEN),h=GetSystemMetrics(SM_CYVIRTUALSCREEN);
    bool done=false,ok=false,picking=false,queued=false,failed=false;
    POINT point{},latest{},center{};
    UINT down=0;
    HDC dc{};
    HBITMAP bitmap{};
    HGDIOBJ saved{};
    DWORD* pixels{};
    HMONITOR monitor{};
    std::vector<DWORD> stamp;
    RECT previous{};
    int radius=0;
    static constexpr DWORD dim=0x99000000,orange=0xfff3a433;
    static constexpr UINT present=WM_APP+62;

    bool aim(POINT p){
        if(monitor&&p.x==center.x&&p.y==center.y)return true;
        auto screen=MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST);
        if(monitor!=screen){
            UINT dpi=screenDpi(screen);
            int r=MulDiv(77,dpi,96),inner=r-MulDiv(5,dpi,96),dot=MulDiv(4,dpi,96);
            if(r!=radius){
                radius=r;
                try{stamp.resize(4*r*r);}catch(...){return false;}
                for(int j=-r;j<r;++j)for(int i=-r;i<r;++i){
                    int d=i*i+j*j;
                    // Alpha 1 keeps the aperture hit-testable without a second input window.
                    stamp[(j+r)*2*r+i+r]=d>=r*r?dim:d>=inner*inner||d<=dot*dot?orange:picking?0x01000000:0;
                }
            }
        }
        int l=p.x-x-radius,t=p.y-y-radius;
        RECT rect{l,t,l+2*radius,t+2*radius},bounds{0,0,w,h},area{},dirty{};
        IntersectRect(&area,&bounds,&rect);
        UnionRect(&dirty,&previous,&area);
        for(int j=previous.top;j<previous.bottom;j++)
            std::fill_n(pixels+size_t(j)*w+previous.left,previous.right-previous.left,dim);
        for(int j=area.top;j<area.bottom;j++)
            std::copy_n(stamp.data()+((j-t)*2*radius+area.left-l),area.right-area.left,pixels+size_t(j)*w+area.left);
        POINT origin{x,y},src{};
        SIZE size{w,h};
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        UPDATELAYEREDWINDOWINFO info{sizeof(info),nullptr,&origin,&size,dc,&src,0,&blend,ULW_ALPHA,monitor?&dirty:nullptr};
        if(!UpdateLayeredWindowIndirect(wnd,&info))return false;
        monitor=screen;previous=area;center=p;
        return true;
    }
    static LRESULT CALLBACK proc(HWND hwnd,UINT m,WPARAM wp,LPARAM lp){
        auto self=(Overlay*)GetWindowLongPtrW(hwnd,GWLP_USERDATA);
        if(!self)return DefWindowProcW(hwnd,m,wp,lp);
        POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        switch(m){
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:ValidateRect(hwnd,nullptr);return 0;
        case WM_NCHITTEST:return self->picking?HTCLIENT:HTTRANSPARENT;
        case WM_TIMER:case WM_DISPLAYCHANGE:case WM_CLOSE:case WM_DPICHANGED:
            if(self->picking)self->done=true;
            else clearPreview();
            return 0;
        case WM_MOUSEMOVE:
            if(!self->picking)return 0;
            ClientToScreen(hwnd,&p);self->latest=p;
            if(self->queued)return 0;
            self->queued=PostMessageW(hwnd,present,0,0)!=FALSE;
            if(self->queued)return 0;
            [[fallthrough]];
        case present:
            self->queued=false;
            if(!self->done&&!self->aim(self->latest))self->done=self->failed=true;
            return 0;
        case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:
            if(!self->down){
                ClientToScreen(hwnd,&p);
                self->point=p;self->down=m;SetCapture(hwnd);
            }
            return 0;
        case WM_LBUTTONUP:case WM_RBUTTONUP:
            if(self->down+1==m){
                self->ok=m==WM_LBUTTONUP;self->done=true;
            }
            return 0;
        case WM_KEYDOWN:
            if(wp==VK_ESCAPE&&!self->down)self->done=true;
            return 0;
        case WM_CANCELMODE:case WM_CAPTURECHANGED:
            if(self->picking)self->done=true;
            return 0;
        case WM_ACTIVATE:
            if(self->picking&&LOWORD(wp)==WA_INACTIVE)self->done=true;
            break;
        }
        return DefWindowProcW(hwnd,m,wp,lp);
    }
    bool show(POINT p,bool input){
        picking=input;
        WNDCLASSW wc{};
        wc.lpszClassName=L"MacroTool.Aim";wc.lpfnWndProc=proc;
        wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,IDC_CROSS);
        RegisterClassW(&wc);
        DWORD style=WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_LAYERED;
        if(!input)style|=WS_EX_TRANSPARENT|WS_EX_NOACTIVATE;
        wnd=CreateWindowExW(style,wc.lpszClassName,L"",WS_POPUP,x,y,w,h,nullptr,nullptr,wc.hInstance,nullptr);
        if(!wnd||w<=0||h<=0)return false;
        BITMAPINFO bi{};
        bi.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
        dc=CreateCompatibleDC(nullptr);
        if(!dc)return false;
        bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
        if(!bitmap||!(saved=SelectObject(dc,bitmap)))return false;
        std::fill_n(pixels,size_t(w)*h,dim);
        POINT current{};
        if(input&&GetCursorPos(&current))p=current;
        if(!aim(p))return false;
        SetWindowLongPtrW(wnd,GWLP_USERDATA,(LONG_PTR)this);
        if(!input&&!SetTimer(wnd,1,1000,nullptr))return false;
        ShowWindow(wnd,input?SW_SHOW:SW_SHOWNOACTIVATE);
        if(input){SetForegroundWindow(wnd);SetFocus(wnd);}
        return true;
    }
    void clear(){
        if(wnd){
            SetWindowLongPtrW(wnd,GWLP_USERDATA,0);
            KillTimer(wnd,1);
            if(GetCapture()==wnd)ReleaseCapture();
            DestroyWindow(wnd);wnd=nullptr;
        }
        if(saved)SelectObject(dc,saved);
        if(bitmap)DeleteObject(bitmap);
        if(dc){DeleteDC(dc);GdiFlush();}
        saved=nullptr;bitmap=nullptr;dc=nullptr;
    }
    ~Overlay(){clear();}
};
std::optional<Overlay> active;
void alert(HWND h, const wstring& msg){
    confirm(h,msg,MB_OK|MB_ICONWARNING);
}
bool pick(HWND dialog, POINT& p){
    clearPreview();
    if(!GetCursorPos(&p)){
        RECT r{};GetWindowRect(dialog,&r);p={(r.left+r.right)/2,(r.top+r.bottom)/2};
    }
    HWND focus=GetFocus();
    Overlay cover;
    ShowWindow(dialog,SW_HIDE);
    if(cover.show(p,true)){
        MSG msg{};
        while(!cover.done&&IsWindow(dialog)){
            int status=GetMessageW(&msg,nullptr,0,0);
            if(status<=0){
                if(!status)PostQuitMessage(int(msg.wParam));
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }else cover.failed=true;
    cover.clear();
    if(IsWindow(dialog)){
        ShowWindow(dialog,SW_SHOW);
        SetForegroundWindow(dialog);
        if(IsChild(dialog,focus))SetFocus(focus);
        if(cover.failed)alert(dialog,L"无法绘制屏幕遮罩。");
    }
    if(cover.ok)p=cover.point;
    return cover.ok;
}
} // namespace

void clearPreview(){ active.reset(); }
void preview(int x,int y){
    clearPreview();
    if(!MonitorFromPoint({x,y},MONITOR_DEFAULTTONULL)){
        alert(GetActiveWindow(),L"坐标不在当前显示器内，请重新取点。");
        return;
    }
    if(!active.emplace().show({x,y},false)){
        clearPreview();
        alert(GetActiveWindow(),L"无法创建预览遮罩。");
    }
}


namespace {
constexpr COLORREF BG=RGB(41,42,45), FIELD=RGB(53,54,57);
enum Control {Main=10, Clear1, Play, Clear2, Floating, AutoRecord, AutoPlay, Behavior, Folder, Github,
              Tray, ExitApp, Remember, InputX, InputY, SelectPoint, Mouse, Physical, Wheel, Delta, Delay, Hold, Gap,
              Search, Choices, Unit, RestoreDir=90, ChangeDir, Privacy=99, Extra=100};
void openPrivacy(HWND owner){
    constexpr auto url=L"https://macrotool.itsuki.world/privacy-zh";
    if(INT_PTR(ShellExecuteW(owner,L"open",url,nullptr,nullptr,SW_SHOWNORMAL))<=32)
        alert(owner,wstring(L"无法打开浏览器，请访问：\n")+url);
}
wstring text(HWND wnd){
    wstring value(GetWindowTextLengthW(wnd)+1,L'\0');
    value.resize(GetWindowTextW(wnd,value.data(),int(value.size())));
    return value;
}

// Decimal conversion is exact at microsecond resolution, including pre-existing waits.
TimeUS decimal(wstring s,int places,TimeUS lo,TimeUS hi){
    bool neg=!s.empty()&&s[0]==L'-',point=false;
    int digits=0,count=0;
    TimeUS result=0;
    for(size_t i=neg;i<s.size();++i){
        wchar_t ch=s[i];
        if(ch==L'.'&&!point&&places){point=true; continue;}
        if(ch<L'0'||ch>L'9'||(point&&++digits>places)||result>1000000000000000LL)
            throw std::invalid_argument("数值格式或精度不正确。");
        result=10*result+ch-L'0';
        ++count;
    }
    if(!count)throw std::invalid_argument("请填写数字。");
    while(digits++<places){
        if(result>1000000000000000LL)throw std::invalid_argument("数值过大。");
        result*=10;
    }
    if(neg)result=-result;
    if(result<lo||result>hi)throw std::invalid_argument("数值超出允许范围。");
    return result;
}

struct Form {
    enum Role { Caption, Edit, Button, Check, Combo, Heading, Subtle, List, Warning, Message };
    struct Part {
        Box box{};
        Role role=Caption;
        std::vector<wstring> options;
        int selected=0;
        bool hover=false;
        float glow=0;
        ULONGLONG changed=0;
    };
    HWND h=nullptr;
    int dpi=96,width=440,height=250,footerY=0,defaultButton=IDOK;
    bool focusDefault=false;
    HFONT font=nullptr;
    HBRUSH back=CreateSolidBrush(BG),field=CreateSolidBrush(FIELD),list=CreateSolidBrush(RGB(34,35,38));
    Canvas cv;
    std::map<HWND,Part> parts;
    BOOL animate=FALSE;
    bool ticking=false;

    virtual ~Form(){if(font)DeleteObject(font);DeleteObject(back);DeleteObject(field);DeleteObject(list);}
    virtual void init()=0;
    virtual void command(int id,int code)=0;
    virtual void paint(){}
    virtual bool capture(int,UINT,LPARAM){return false;}
    int px(int x)const{return MulDiv(x,dpi,96);}
    HWND item(int id)const{return GetDlgItem(h,id);}
    void set(int id,const wstring& s){ SetWindowTextW(item(id),s.c_str()); }
    int sel(int id){return parts.at(item(id)).selected;}
    void show(int id,bool visible){ShowWindow(item(id),visible?SW_SHOWNA:SW_HIDE);}
    unsigned base(const Part& p)const{return p.box.y>=footerY && footerY?dark:panel;}
    void place(HWND c,Part& p){
        Box b=p.box;
        if(p.role==Edit){b.x+=10;b.w-=20;b.y+=6;b.h=20;}
        SetWindowPos(c,nullptr,px(b.x),px(b.y),px(b.w),px(b.h),SWP_NOZORDER|SWP_NOACTIVATE);
        SendMessageW(c,WM_SETFONT,(WPARAM)font,FALSE);
        if(p.role==List)SendMessageW(c,LB_SETITEMHEIGHT,0,px(34));
    }
    void rescale(int scale){
        dpi=scale;
        auto old=font;
        font=CreateFontW(-px(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        for(auto& [c,p]:parts)place(c,p);
        if(old)DeleteObject(old);
        if(cv.rt)cv.reset();
    }
    HWND add(const wchar_t* cls,int id,const wstring& value,Box b,Role role,DWORD style){
        HWND c=CreateWindowExW(0,cls,value.c_str(),WS_CHILD|WS_VISIBLE|style,0,0,0,0,
                             h,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
        if(!c)throw std::runtime_error("控件创建失败。");
        auto& p=parts[c];p.box=b;p.role=role;
        place(c,p);
        if(role==Button||role==Check||role==Combo)SetWindowSubclass(c,onButton,1,(DWORD_PTR)this);
        return c;
    }
    HWND edit(int id,const wstring& s,int x,int y,int w){
        return add(L"EDIT",id,s,{x,y,w,32},Edit,WS_TABSTOP|ES_AUTOHSCROLL);
    }
    HWND label(const wstring& s,int x,int y,int w,int id=-1,Role role=Caption,int ht=32){
        return add(L"STATIC",id,s,{x,y,w,ht},role,SS_OWNERDRAW|SS_NOPREFIX);
    }
    HWND button(int id,const wstring& s,int x,int y,int w,int ht=32){
        return add(L"BUTTON",id,s,{x,y,w,ht},Button,WS_TABSTOP|BS_OWNERDRAW|BS_NOTIFY);
    }
    void checkBox(int id,const wstring& s,int x,int y,int w,bool on){
        HWND b=add(L"BUTTON",id,s,{x,y,w,28},Check,WS_TABSTOP|BS_AUTOCHECKBOX|BS_NOTIFY);
        Button_SetCheck(b,on?BST_CHECKED:BST_UNCHECKED);
    }
    bool checked(int id){return Button_GetCheck(item(id))==BST_CHECKED;}
    HWND combo(int id,int x,int y,int w,const wchar_t* const* list,int n,int at=0){
        HWND c=add(L"BUTTON",id,list[at],{x,y,w,32},Combo,WS_TABSTOP|BS_OWNERDRAW|BS_NOTIFY);
        auto& p=parts.at(c);
        p.options.assign(list,list+n);p.selected=at;
        return c;
    }
    void choose(int id){
        HWND c=item(id);
        auto& p=parts.at(c);
        RECT r{};GetWindowRect(c,&r);
        int n=chooseOption(c,r,p.options,p.selected);
        if(!IsWindow(c))return;
        SetFocus(c);
        if(n>=0 && p.selected!=n){
            p.selected=n;
            set(id,p.options[n]);
            command(id,CBN_SELCHANGE);
        }
    }
    void footer(int y,const wchar_t* ok=L"确定"){
        footerY=y-14;
        button(IDCANCEL,L"取消",width-208,y,88);
        button(IDOK,ok,width-112,y,92);
    }
    void move(int id,int y,int ht=32){
        HWND c=item(id);
        auto& p=parts.at(c);p.box.y=y;p.box.h=ht;
        place(c,p);
    }
    void size(int newHeight,bool center=false,const RECT* proposed=nullptr){
        height=newHeight;
        RECT r{0,0,px(width),px(height)},owner{};
        AdjustWindowRectExForDpi(&r,DWORD(GetWindowLongPtrW(h,GWL_STYLE)),FALSE,DWORD(GetWindowLongPtrW(h,GWL_EXSTYLE)),dpi);
        HWND parent=GetWindow(h,GW_OWNER);
        GetWindowRect(parent,&owner);
        MONITORINFO mi{sizeof(mi)};
        HMONITOR monitor=proposed?MonitorFromRect(proposed,MONITOR_DEFAULTTONEAREST):MonitorFromWindow(parent,MONITOR_DEFAULTTONEAREST);
        GetMonitorInfoW(monitor,&mi);
        auto area=mi.rcWork;
        int w=r.right-r.left,ht=r.bottom-r.top;
        if(!parent||IsIconic(parent)||!IsWindowVisible(parent))owner=area;
        int x=proposed?proposed->left:(owner.left+owner.right-w)/2;
        int y=proposed?proposed->top:(owner.top+owner.bottom-ht)/2;
        x=std::max(int(area.left),std::min(int(area.right-w),x));
        y=std::max(int(area.top),std::min(int(area.bottom-ht),y));
        SetWindowPos(h,nullptr,x,y,w,ht,SWP_NOACTIVATE|SWP_NOZORDER|(center?0:SWP_NOMOVE));
        InvalidateRect(h,nullptr,FALSE);
    }
    void listen(int id,bool on){
        if(on){
            SetPropW(item(id),L"mt-listening",(HANDLE)1);
            SetFocus(item(id));set(id,L"请按键…");
        }else RemovePropW(item(id),L"mt-listening");
    }

    void redraw(HWND c){
        InvalidateRect(c,nullptr,FALSE);
        if(animate&&!ticking&&IsWindowVisible(h))ticking=SetTimer(h,1,USER_TIMER_MINIMUM,nullptr)!=0;
    }
    void settle(){
        if(ticking)KillTimer(h,1);
        ticking=false;
        for(auto& [c,p]:parts){
            p.hover=false;p.glow=0;p.changed=0;
            InvalidateRect(c,nullptr,FALSE);
        }
    }
    void tick(){
        bool again=false;
        auto now=GetTickCount64();
        for(auto& [c,p]:parts){
            if(p.glow!=float(p.hover)){
                p.glow=std::clamp(p.glow+(p.hover?.16f:-.16f),0.f,1.f);
                InvalidateRect(c,nullptr,FALSE);
                again=true;
            }
            if(p.changed){
                InvalidateRect(c,nullptr,FALSE);
                if(now-p.changed>=140)p.changed=0;else again=true;
            }
        }
        if(!again){KillTimer(h,1);ticking=false;}
    }
    static LRESULT CALLBACK onButton(HWND c,UINT m,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
        auto& self=*(Form*)data;
        auto& p=self.parts.at(c);
        int id=GetDlgCtrlID(c);
        bool listening=GetPropW(c,L"mt-listening")!=nullptr;
        if(m==WM_GETDLGCODE){
            if(listening)return DLGC_WANTALLKEYS;
            if(p.role==Combo)return DLGC_WANTARROWS|DLGC_BUTTON|((wp==VK_RETURN||wp==VK_F4)?DLGC_WANTMESSAGE:0);
            if(wp==VK_RETURN)return DLGC_WANTMESSAGE;
        }
        if(m==WM_KEYDOWN||m==WM_SYSKEYDOWN){
            if(listening){
                if(!(lp&(1L<<30)))self.capture(id,UINT(wp),lp);
                return 0;
            }
            if(wp==VK_RETURN || (p.role==Combo && (wp==VK_DOWN||wp==VK_UP||wp==VK_F4))){
                if(!(lp&(1L<<30)))PostMessageW(c,BM_CLICK,0,0);
                return 0;
            }
        }
        if(m==WM_CANCELMODE||(m==WM_SHOWWINDOW&&!wp)||(m==WM_ENABLE&&!wp)){
            p.hover=false;p.glow=0;p.changed=0;InvalidateRect(c,nullptr,FALSE);
        }
        if((m==WM_MOUSEMOVE&&!p.hover)||m==WM_MOUSELEAVE){
            p.hover=m==WM_MOUSEMOVE;
            if(!self.animate)p.glow=float(p.hover);
            if(p.hover){TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,c};TrackMouseEvent(&t);}
            self.redraw(c);
        }
        if(m==WM_KILLFOCUS||m==WM_SETFOCUS||m==WM_UPDATEUISTATE||m==BM_SETSTATE)
            InvalidateRect(c,nullptr,FALSE);
        if(p.role==Check){
            if(m==BM_SETCHECK){
                auto result=DefSubclassProc(c,m,wp,lp);
                p.changed=self.animate&&IsWindowVisible(c)?GetTickCount64():0;
                self.redraw(c);return result;
            }
            if(m==WM_ERASEBKGND)return TRUE;
            if(m==WM_PAINT||m==WM_PRINTCLIENT){
                PAINTSTRUCT ps{};
                HDC dc=m==WM_PAINT?BeginPaint(c,&ps):(HDC)wp;
                RECT r{};GetClientRect(c,&r);
                self.draw(c,dc,r,Button_GetState(c)&BST_PUSHED?ODS_SELECTED:0);
                if(m==WM_PAINT)EndPaint(c,&ps);
                return 0;
            }
        }
        return DefSubclassProc(c,m,wp,lp);
    }


    template<class Paint> void render(HDC dc,RECT r,unsigned bg,Paint paint){
        if(!dc||r.right<=r.left||r.bottom<=r.top)return;
        if(!cv.rt)cv.device();
        if(FAILED(cv.rt->BindDC(dc,&r)))return;
        cv.rt->SetDpi(float(dpi),float(dpi));
        cv.rt->BeginDraw();cv.rt->Clear(D2D1::ColorF(bg));
        paint();
        if(FAILED(cv.rt->EndDraw()))cv.reset();
    }
    void draw(HWND c,HDC dc,RECT r,UINT state,int index=-1){
        if(!parts.count(c))return;
        auto& p=parts.at(c);
        int id=GetDlgCtrlID(c);
        int w=MulDiv(r.right-r.left,96,dpi),ht=MulDiv(r.bottom-r.top,96,dpi);
        Box b{0,0,w,ht};
        bool pressed=state&ODS_SELECTED,focus=GetFocus()==c;
        auto value=text(c);
        render(dc,r,p.role==List?listBg:base(p),[&]{
            bool primary=id==IDOK||id==Tray||id==IDYES;
            bool warn=id==ExitApp;
            bool key=id==Main||id==Play||id==Physical;
            bool listening=GetPropW(c,L"mt-listening")!=nullptr;
            float glow=pressed?1:p.glow;
            auto surface=mix(fieldBg,pressed?0x48494d:0x404145,glow);
            auto ink=primary?0x241b10:white;
            switch(p.role){
            case Heading:cv.text(b,value,white,1);return;
            case Warning:cv.text(b,value,0xffb36b,2);return;
            case Subtle:cv.text(b,value,muted,2);return;
            case Caption:cv.text(b,value);return;
            case Combo:
                cv.fill(b,surface,6);
                cv.text({12,0,w-48,ht},value);
                cv.icon({w-32,0,24,ht},Icon::Chevron,muted,18);
                break;
            case Check:{
                float progress=p.changed?std::min(1.f,(GetTickCount64()-p.changed)/140.f):1.f;
                cv.check({3,(ht-16)/2,16,16},checked(id),p.hover,progress);
                cv.text({28,0,w-28,ht},value,pressed?muted:white);
                break;
            }
            case Button:{
                auto bg=primary?mix(gold,pressed?0xe4a755:0xffc779,glow):warn?mix(fieldBg,0x643434,glow):surface;
                if(listening)bg=selectedBg;
                cv.fill(b,bg,6);
                Icon icon=id==Github?Icon::Github:id==Folder?Icon::Folder:id==SelectPoint?Icon::Target:Icon::Count;
                if(icon!=Icon::Count){
                    int shift=id==Github?13:id==Folder?9:12;
                    cv.icon({shift,0,22,ht},icon,white,id==Github?20:18);
                    cv.text({shift+27,0,w-shift-31,ht},value,ink);
                }else{
                    if(!IsWindowEnabled(c))ink=0x858688;
                    if(key&&value==L"未设置")ink=muted;
                    if(warn)ink=mix(white,0xffc9c5,glow);
                    cv.text({6,0,w-12,ht},value,listening?gold:ink,primary?4:0,true);
                }
                break;
            }
            case List:{
                if(index<0)return;
                int n=ListBox_GetTextLen(c,index);
                if(n<0)return;
                wstring s(n+1,L'\0');
                s.resize(ListBox_GetText(c,index,s.data()));
                if(pressed){
                    cv.fill({3,1,w-6,ht-2},selectedBg,5);
                    cv.fill({3,8,3,ht-16},gold,1.5f);
                }
                auto sep=s.rfind(L"    ·    ID ");
                if(sep!=wstring::npos){
                    int tail=std::min(w/2,std::max(70,int(s.size()-sep-9)*8+16));
                    cv.text({14,0,w-tail-24,ht},s.substr(0,sep));
                    cv.text({w-tail,0,tail-8,ht},s.substr(sep+9),pressed?gold:muted,3);
                }else cv.text({14,0,w-24,ht},s);
                if(!(state&ODS_FOCUS))return;
                break;
            }
            default:return;
            }
            if(listening||(focus&&!(SendMessageW(c,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)))
                cv.frame({1,1,w-2,ht-2},primary?white:gold,5,1.3f);
        });
    }
    void body(HDC dc){
        RECT r{};GetClientRect(h,&r);
        render(dc,r,panel,[&]{
            if(footerY){
                cv.fill({0,footerY,width,height-footerY},dark,0);
                cv.fill({0,footerY,width,1},0x323336,0);
            }
            for(const auto& [c,p]:parts)if(p.role==Edit&&(GetWindowLongPtrW(c,GWL_STYLE)&WS_VISIBLE)){
                cv.fill(p.box,fieldBg,6);
                if(c==GetFocus())cv.frame(p.box,gold,6);
            }
            paint();
        });
    }
    static INT_PTR CALLBACK dispatch(HWND h,UINT m,WPARAM wp,LPARAM lp){
        if(m==WM_INITDIALOG)SetWindowLongPtrW(h,DWLP_USER,lp);
        auto self=(Form*)GetWindowLongPtrW(h,DWLP_USER);
        if(!self)return FALSE;
        try{
            switch(m){
            case WM_INITDIALOG:{
                self->h=h;
                BOOL yes=TRUE;
                DwmSetWindowAttribute(h,20,&yes,sizeof(yes));
                COLORREF bg=BG;
                DwmSetWindowAttribute(h,35,&bg,sizeof(bg));
                SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&self->animate,0);
                using Mode=BOOL(WINAPI*)(HWND,int,int);
                if(auto change=(Mode)GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetDialogDpiChangeBehavior"))
                    change(h,1,1);
                self->cv.init();
                self->rescale(GetDpiForWindow(h));
                self->init();
                self->size(self->height,true);
                if(self->defaultButton!=IDOK||self->focusDefault){
                    SetFocus(self->item(self->defaultButton));
                    return FALSE;
                }
                return TRUE;
            }
            case WM_SHOWWINDOW:if(!wp)self->settle();break;
            case WM_ACTIVATE:if(LOWORD(wp)==WA_INACTIVE)self->settle();break;
            case WM_SETTINGCHANGE:
                SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&self->animate,0);
                self->settle();break;
            case WM_DPICHANGED:
                self->settle();
                self->rescale(HIWORD(wp));
                self->size(self->height,true,(RECT*)lp);
                return TRUE;
            case WM_CLOSE:EndDialog(h,0);return TRUE;
            case WM_COMMAND:{
                int id=LOWORD(wp),code=HIWORD(wp);
                HWND c=(HWND)lp;
                if(id==IDCANCEL&&code==BN_CLICKED)EndDialog(h,0);
                else if(code==BN_CLICKED && c && self->parts.count(c) && self->parts[c].role==Combo)
                    self->choose(id);
                else if(code==EN_SETFOCUS||code==EN_KILLFOCUS)InvalidateRect(h,nullptr,FALSE);
                else if(id==IDOK&&!c&&!self->item(IDOK)){
                    if(self->defaultButton!=IDOK)PostMessageW(self->item(self->defaultButton),BM_CLICK,0,0);
                }else self->command(id,code);
                return TRUE;
            }
            case WM_TIMER:if(wp==1){self->tick();return TRUE;}break;
            case WM_CTLCOLORDLG:return (INT_PTR)self->back;
            case WM_CTLCOLORLISTBOX:
                SetBkColor((HDC)wp,RGB(34,35,38));
                return (INT_PTR)self->list;
            case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:{
                bool base=m==WM_CTLCOLORSTATIC||m==WM_CTLCOLORBTN;
                SetTextColor((HDC)wp,RGB(243,243,244)); SetBkColor((HDC)wp,base?BG:FIELD);
                return (INT_PTR)(base?self->back:self->field);
            }
            case WM_DRAWITEM:{
                auto& d=*(DRAWITEMSTRUCT*)lp;
                self->draw(d.hwndItem,d.hDC,d.rcItem,d.itemState,int(d.itemID));return TRUE;
            }
            case WM_ERASEBKGND:return TRUE;
            case WM_PRINTCLIENT:self->body((HDC)wp);return TRUE;
            case WM_PAINT:{
                PAINTSTRUCT ps{};
                HDC dc=BeginPaint(h,&ps);
                self->body(dc);
                EndPaint(h,&ps);
                return TRUE;
            }
            }
        }catch(const std::exception& e){
            if(m==WM_INITDIALOG){
                MessageBoxW(h,wide(e.what()).c_str(),L"MacroTool",MB_OK|MB_ICONERROR);
                EndDialog(h,0);
            }else alert(h,wide(e.what()));
            return TRUE;
        }
        return FALSE;
    }
    int run(HWND owner,const wchar_t* title) {
        clearPreview();
        struct alignas(4) Template { DLGTEMPLATE dlg; WORD menu,cls; wchar_t caption[80]; } d{};
        d.dlg.style=WS_CAPTION|WS_SYSMENU|WS_POPUP|DS_MODALFRAME|DS_CENTER|WS_CLIPCHILDREN;
        d.dlg.cx=230; d.dlg.cy=160;
        lstrcpynW(d.caption,title,80);
        auto result=DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&d.dlg,owner,dispatch,(LPARAM)this);
        if(result<0)MessageBoxW(owner,L"无法创建对话框。",L"MacroTool",MB_OK|MB_ICONERROR);
        return result>0?int(result):0;
    }
};


struct ActionForm final:Form{
    J a,key=nullptr,result;
    int kind=0;
    void init()override{
        combo(Main,132,14,288,names,10,indexOf(types,a.value("type","click")));
        label(L"动作类型",20,14,108);
        POINT p{};
        bool read=GetCursorPos(&p)!=FALSE;
        label(L"物理坐标",20,56,105,Extra);
        label(L"X",132,56,16,Extra+1);
        label(L"Y",282,56,16,Extra+2);
        edit(InputX,a.contains("x")||read?to_wstring(a.value("x",p.x)):L"",152,56,116);
        edit(InputY,a.contains("y")||read?to_wstring(a.value("y",p.y)):L"",304,56,116);
        button(SelectPoint,L"取点   ·   左键确认，右键或 Esc 取消",132,96,288);
        label(L"鼠标按键",20,138,105,Extra+3);
        combo(Mouse,132,138,288,buttons,5,indexOf(codes,a.value("button","left")));
        label(L"键盘按键",20,56,105,Extra+4);
        if(a.contains("vk"))key={{"vk",a["vk"]},{"scan",a["scan"]},{"extended",a["extended"]}};
        button(Physical,key.is_null()?L"点击后按键":keyText(key),132,56,288);
        label(L"滚轮方向",20,138,105,Extra+5);
        const wchar_t* dirs[]={L"垂直（正上负下）",L"水平（正右负左）"};
        combo(Wheel,132,138,288,dirs,2,a.value("horizontal",false));
        label(L"滚动增量",20,180,105,Extra+6);
        edit(Delta,to_wstring(a.value("delta",120)),132,180,288);
        label(L"等待 (ms)",20,56,105,Extra+7);
        edit(Delay,millis(a.value("duration_us",1000000LL)),132,56,288);
        label(L"按住 (ms)",20,180,105,Extra+8);
        edit(Hold,millis(a.value("hold_us",50000LL)),132,180,288);
        label(L"双击间隔 (ms)",20,222,112,Extra+9);
        edit(Gap,L"100",132,222,288);
        footer(276);
        layout();
    }
    void layout(){
        kind=sel(Main);
        bool mouse=kind==0||kind==1||kind==3||kind==4;
        bool xy=mouse||kind==5||kind==6;
        for(int id:{int(Extra),Extra+1,Extra+2,int(InputX),int(InputY),int(SelectPoint)})show(id,xy);
        auto pair=[&](int id,int offset,bool on){show(id,on);show(Extra+offset,on);};
        pair(Mouse,3,mouse);
        pair(Physical,4,kind==2||kind==7||kind==8);
        pair(Wheel,5,kind==6);pair(Delta,6,kind==6);
        pair(Delay,7,kind==9);pair(Hold,8,kind<3);pair(Gap,9,kind==1);
        move(Hold,kind==2?100:180);move(Extra+8,kind==2?100:180);
        int y=kind==1?274:kind==0||kind==6?234:mouse?193:xy||kind==2?151:112;
        footerY=y-10;move(IDOK,y);move(IDCANCEL,y);
        size(y+50,true);
    }
    bool capture(int,UINT vk,LPARAM lp)override{
        int sc=(lp>>16)&255;
        bool ext=(lp&0x1000000)!=0;
        if(vk==VK_SHIFT||vk==VK_CONTROL||vk==VK_MENU){
            auto physical=MapVirtualKeyW(sc|(ext?0xe000:0),MAPVK_VSC_TO_VK_EX);
            if(physical)vk=physical;
        }
        key={{"vk",vk},{"scan",sc},{"extended",ext}};
        listen(Physical,false);set(Physical,keyText(key));return true;
    }
    void command(int id,int code)override{
        if(id==Main&&code==CBN_SELCHANGE){layout();return;}
        if(id==Physical&&code==BN_CLICKED){listen(id,true);return;}
        if(id==SelectPoint&&code==BN_CLICKED){
            POINT point{};
            if(pick(h,point)){set(InputX,to_wstring(point.x));set(InputY,to_wstring(point.y));}
            return;
        }
        if(id!=IDOK||code!=BN_CLICKED)return;
        auto number=[&](int k){return decimal(text(item(k)),3,1,1000000000000000LL);};
        J row=J::object();
        if(kind==9)row["duration_us"]=number(Delay);
        else if(kind==2||kind==7||kind==8){
            if(key.is_null())throw std::invalid_argument("请先选择按键。");
            row=key;
        }else{
            row["x"]=decimal(text(item(InputX)),0,INT_MIN,INT_MAX);
            row["y"]=decimal(text(item(InputY)),0,INT_MIN,INT_MAX);
            if(kind==6){
                row["horizontal"]=sel(Wheel)==1;
                row["delta"]=decimal(text(item(Delta)),0,-32768,32767);
                if(row["delta"]==0)throw std::invalid_argument("滚动增量不能为零。");
            }else if(kind!=5)row["button"]=codes[sel(Mouse)];
        }
        result=J::array();
        if(kind<3){
            auto hold=decimal(text(item(Hold)),3,0,1000000000000000LL);
            auto tap=[&]{
                row["type"]=kind==2?"key_down":"down";result.push_back(row);
                if(hold)result.push_back(J{{"type","wait"},{"duration_us",hold}});
                row["type"]=kind==2?"key_up":"up";result.push_back(row);
            };
            tap();
            if(kind==1){result.push_back(J{{"type","wait"},{"duration_us",number(Gap)}});tap();}
        }else{
            row["type"]=types[kind];result.push_back(row);
        }
        EndDialog(h,1);
    }
};

struct StepForm final:Form{
    J step,result;
    const J* events{};
    bool pause=false;
    void filter(){
        auto query=text(item(Search));
        HWND list=item(Choices);
        ListBox_ResetContent(list);
        for(int i=0;i<int(events->size());i++){
            const auto& e=(*events)[i];
            auto title=wide(e.at("name"))+L"    ·    ID "+to_wstring(e.at("id").get<long long>());
            if(!query.empty()&&FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,FIND_FROMSTART|NORM_IGNORECASE,
                 title.c_str(),-1,query.c_str(),-1,nullptr,nullptr,nullptr,0)<0)continue;
            int n=ListBox_AddString(list,title.c_str());
            ListBox_SetItemData(list,n,i);
            if(e.at("id")==step.value("event_id",0LL))ListBox_SetCurSel(list,n);
        }
    }
    void init()override{
        if(pause){
            label(L"暂停时长",20,16,100);
            edit(Delay,millis(step.value("duration_ms",1000LL)),132,16,176);
            const wchar_t* units[]={L"秒",L"毫秒"};
            combo(Unit,316,16,104,units,2);
            footer(72);height=122;
        }else{
            label(L"搜索事件",20,18,89);
            edit(Search,L"",109,18,309);
            HWND lb=add(L"LISTBOX",Choices,L"",{20,60,400,204},List,
                        LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL|WS_TABSTOP);
            SetWindowTheme(lb,L"DarkMode_Explorer",nullptr);
            filter();footer(295,L"选择");height=345;
        }
    }
    void command(int id,int code)override{
        if(id==Search&&code==EN_CHANGE&&item(Choices))filter();
        if(!((id==IDOK&&code==BN_CLICKED)||(id==Choices&&code==LBN_DBLCLK)))return;
        if(pause){
            step["duration_ms"]=decimal(text(item(Delay)),sel(Unit)==0?3:0,1,1000000000000LL);
        }else{
            HWND list=item(Choices);int n=ListBox_GetCurSel(list);
            if(n<0)throw std::invalid_argument("请先选择事件。");
            step["event_id"]=events->at(ListBox_GetItemData(list,n)).at("id");
        }
        result=step;EndDialog(h,1);
    }
};


struct PrefForm final:Form{
    bool custom=false,packaged=false;
    ChangeDirectoryFn change;
    J data;
    std::function<wstring(const J&)> apply;
    J& hot(int id){return data["hotkeys"][id==Main?"record":"play"];}
    void refresh(int id){
        listen(id,false);
        auto& pair=hot(id);
        if(pair.empty()){set(id,L"未设置");return;}
        int flags=pair[0];
        wstring s;
        if(flags&MOD_CONTROL)s+=L"Ctrl + ";
        if(flags&MOD_ALT)s+=L"Alt + ";
        if(flags&MOD_SHIFT)s+=L"Shift + ";
        if(flags&MOD_WIN)s+=L"Win + ";
        set(id,s+keyName(pair[1]));
    }

    void init()override{
        width=498;height=577;
        label(L"快捷键",20,8,180,-1,Heading);
        for(int id:{Main,Play}){
            int y=id==Main?44:84;
            label(id==Main?L"录制 / 停止录制":L"执行 / 停止执行",20,y,122);
            button(id,L"",144,y,258);
            button(id+1,L"清空",410,y,68);
            refresh(id);
        }
        auto& ui=data["ui"];
        label(L"录制与执行",20,135,200,-1,Heading);
        checkBox(AutoRecord,L"录制时自动最小化",18,168,222,ui.value("auto_record",false));
        checkBox(AutoPlay,L"执行时自动最小化",250,168,228,ui.value("auto_play",false));
        checkBox(Floating,L"录制和执行时显示悬浮窗",18,200,280,ui.value("floating",true));
        label(L"关闭方式",20,244,120);
        const wchar_t* opts[]={L"每次询问",L"最小化至托盘",L"直接退出"};
        combo(Behavior,144,244,334,opts,3,ui["close"]=="tray"?1:ui["close"]=="exit"?2:0);
        label(L"数据目录",20,288,88,-1,Heading);
        label(custom?L"自定义":L"默认",110,288,98,-1,Subtle);
        auto compact=root.size()>45?root.substr(0,18)+L" … "+root.substr(root.size()-22):root;
        HWND path=label(compact,20,321,458,-1,Caption,24);
        SetWindowLongPtrW(path,GWL_STYLE,GetWindowLongPtrW(path,GWL_STYLE)|SS_NOTIFY);
        label(custom?L"设置、事件和事件组保存在此处。保留的旧副本不会同步更新。":
              packaged?L"卸载或重置会清除默认数据。如需保留，请选择应用目录外的文件夹。":
                       L"设置、事件和事件组默认保存在程序所在的文件夹。",20,346,458,-1,Subtle,24);
        button(Folder,L"打开数据目录",20,380,154);
        button(ChangeDir,L"更改目录…",184,380,144);
        EnableWindow(button(RestoreDir,L"恢复默认",338,380,140),custom);
        label(L"MacroTool",80,438,104,-1,Heading,26);
        label(MT_VERSION,190,439,68,-1,Subtle,26);
        label(L"Itsuki",80,464,168,-1,Subtle,24);
        button(Privacy,L"隐私政策",264,447,96,34);
        HWND link=button(Github,L"GitHub",370,447,108,34);
        HWND tip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP,
            0,0,0,0,h,nullptr,GetModuleHandleW(nullptr),nullptr);
        TOOLINFOW ti{sizeof(ti)};
        ti.hwnd=h;ti.uFlags=TTF_IDISHWND|TTF_SUBCLASS;ti.uId=UINT_PTR(link);
        ti.lpszText=const_cast<wchar_t*>(url);
        SendMessageW(tip,TTM_ADDTOOLW,0,LPARAM(&ti));
        ti.uId=UINT_PTR(path);ti.lpszText=root.data();
        SendMessageW(tip,TTM_SETMAXTIPWIDTH,0,px(480));
        SendMessageW(tip,TTM_ADDTOOLW,0,LPARAM(&ti));
        footer(528,L"应用");
    }
    wstring root;
    const wchar_t* url=L"https://github.com/Itsukiii/MacroTool";
    void paint()override{
        for(int y:{130,236,282,427})cv.fill({20,y,width-40,1},0x3c3d40,0);
        cv.icon({20,439,46,48},Icon::Tree,0xf0f0f0,44);
    }

    bool capture(int id,UINT vk,LPARAM)override{
        if(vk==16||vk==17||vk==18||vk==91||vk==92||(vk>=160&&vk<=165))return true;
        auto held=[](int k){return GetKeyState(k)<0;};
        int mods=(held(VK_CONTROL)?MOD_CONTROL:0)|(held(VK_SHIFT)?MOD_SHIFT:0)|
                 (held(VK_MENU)?MOD_ALT:0)|((held(VK_LWIN)||held(VK_RWIN))?MOD_WIN:0);
        hot(id)=J::array({mods,vk});refresh(id);return true;
    }
    void command(int id,int code)override{
        if(code==BN_KILLFOCUS&&(id==Main||id==Play))refresh(id);
        if(code!=BN_CLICKED)return;
        if(id==Main||id==Play)listen(id,true);
        if(id==Clear1||id==Clear2){hot(id-1)=J::array();refresh(id-1);}
        if(id==Privacy){openPrivacy(h);return;}
        if(id==Github||id==Folder){
            if(INT_PTR(ShellExecuteW(h,L"open",id==Github?url:root.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
                alert(h,L"无法打开，请检查文件夹或默认浏览器。");
        }
        if(id!=IDOK&&id!=ChangeDir&&id!=RestoreDir)return;
        auto& ui=data["ui"];
        ui["auto_record"]=checked(AutoRecord);
        ui["auto_play"]=checked(AutoPlay);
        ui["floating"]=checked(Floating);
        int option=sel(Behavior);
        ui["close"]=option==0?J(nullptr):J(option==1?"tray":"exit");
        if(id!=IDOK){if(change(h,id==RestoreDir,data))EndDialog(h,1);return;}
        auto err=apply(data);
        if(!err.empty())alert(h,err);
        else EndDialog(h,1);
    }
};

struct CloseForm final:Form{
    bool remember=false;
    void init()override{
        height=177;footerY=112;defaultButton=IDCANCEL;
        label(L"关闭窗口后，希望 MacroTool 怎么做？",20,12,400,-1,Heading);
        label(L"你可以随时在设置中更改关闭方式。",20,44,400,-1,Subtle,20);
        checkBox(Remember,L"记住我的选择",18,72,172,false);
        button(Tray,L"最小化至托盘",20,127,152,34);
        button(ExitApp,L"直接退出",180,127,124,34);
        button(IDCANCEL,L"取消",312,127,108,34);
    }
    void command(int id,int code)override{
        if(code==BN_CLICKED&&(id==Tray||id==ExitApp)){
            remember=checked(Remember);
            EndDialog(h,id==Tray?1:2);
        }
    }
};
struct ConfirmForm final:Form{
    bool keyboardNotice=false;
    wstring message;
    UINT type=0;
    void init()override{
        width=436;
        focusDefault=true;
        int mode=type&MB_TYPEMASK;
        bool save=mode==MB_YESNOCANCEL;
        auto title=keyboardNotice?L"键盘录制与隐私":save?L"保存当前修改？":mode==MB_OK?L"需要注意":L"确认操作";
        if(save)message+=L"\n放弃后，未保存的修改将无法恢复。";
        label(title,20,12,width-40,-1,Heading);
        wstring lines;
        for(wchar_t ch:message){
            if(ch==L'\n')lines+=L'\r';
            if(ch!=L'\r')lines+=ch;
        }
        auto box=add(L"EDIT",Extra,lines,{20,52,width-40,180},Message,
                     ES_READONLY|ES_MULTILINE|ES_AUTOVSCROLL|WS_TABSTOP|WS_VSCROLL);
        SetWindowTheme(box,L"DarkMode_Explorer",nullptr);
        int rows=int(SendMessageW(box,EM_GETLINECOUNT,0,0));
        int ht=std::clamp(rows*23+4,30,184);
        auto& p=parts.at(box);p.box.h=ht;place(box,p);
        if(rows<9)ShowScrollBar(box,SB_VERT,FALSE);
        footerY=52+ht+16;height=footerY+64;
        int y=footerY+16;
        if(keyboardNotice)button(Privacy,L"隐私政策",20,y,100);
        if(mode==MB_OK){
            button(IDOK,L"知道了",width-112,y,92);
            defaultButton=IDOK;
        }else{
            if(save)button(IDCANCEL,L"取消",width-112,y,92);
            button(IDNO,save?L"放弃":L"取消",width-(save?212:112),y,92);
            button(IDYES,save?L"保存":L"继续",width-(save?312:212),y,92);
            defaultButton=save?IDCANCEL:IDNO;
        }
    }
    void command(int id,int code)override{
        if(code==BN_CLICKED && id==Privacy){openPrivacy(h);return;}
        if(code==BN_CLICKED && (id==IDYES||id==IDNO||id==IDOK))EndDialog(h,id);
    }
};
} // namespace

bool confirmKeyboardRecording(HWND owner){
    ConfirmForm f;f.keyboardNotice=true;f.type=MB_YESNO;
    f.message=L"录制开始后，即使切换到其他应用，也会记录按键。保存的操作以明文存放在数据目录，可能还原输入内容。\n\n"
              L"输入密码、验证码或支付信息前请停止录制。选择“继续”后，此数据目录将记住你的确认。";
    return f.run(owner,L"MacroTool")==IDYES;
}

int confirm(HWND owner,const wstring& message,UINT type){
    ConfirmForm f;f.message=message;f.type=type;
    int result=f.run(owner,L"MacroTool");
    return result?result:IDCANCEL;
}


J editAction(HWND owner,const J& rows,Span span){
    ActionForm f;
    if(span.start>=0){
        f.a=rows.at(span.start);
        if(!span.kind.empty()){
            bool tap=span.kind=="tap"||span.kind=="long";
            if((!tap&&span.kind!="click"&&span.kind!="hold")||
               span.end-span.start>3||(span.end-span.start==3&&rows.at(span.start+1).at("type")!="wait"))
                return "full";
            f.a["type"]=tap?"tap":"click";
            f.a["hold_us"]=duration(rows,span.start,span.end);
        }
    }else f.a=J::object();
    if(!f.run(owner,span.start<0?L"添加动作":L"编辑动作"))return nullptr;
    // Preserve extensions when a click or tap gains or loses a wait.
    if(span.start>=0){
        for(int i=span.start;i<span.end;++i){
            const auto& original=rows.at(i);
            for(auto& replacement:f.result){
                if(original.at("type")!=replacement.at("type"))continue;
                J merged=original;
                merged.update(replacement);
                replacement=std::move(merged);
                break;
            }
        }
    }
    return f.result;
}
J editStep(HWND owner,const J& step,const J& events){
    StepForm f;
    f.step=step; f.events=&events; f.pause=step.at("type")=="pause";
    return f.run(owner,f.pause?L"暂停":L"选择事件")?f.result:J(nullptr);
}

struct MigrateForm final:Form{
    wstring from,to;
    bool existing=false,allowMove=false,restore=false;
    size_t events=0,chains=0;
    void path(int id,const wchar_t* caption,const wstring& value,int y){
        label(caption,20,y,66);
        auto box=edit(id,value,90,y,414);
        SendMessageW(box,EM_SETREADONLY,TRUE,0);
        SendMessageW(box,EM_SETSEL,value.size(),value.size());
        SendMessageW(box,EM_SCROLLCARET,0,0);
    }
    void update(){
        bool copy=checked(Remember);
        set(IDOK,copy?L"复制并切换":L"移动并切换");
        set(Extra,copy?L"原数据将保留，之后的修改只保存到新位置。":
                       L"新位置验证成功后，将删除原位置中已迁移的 MacroTool 数据。");
        parts.at(item(Extra)).role=copy?Subtle:Warning;
        InvalidateRect(item(Extra),nullptr,TRUE);
        InvalidateRect(item(IDOK),nullptr,TRUE);
    }
    void init()override{
        width=524;defaultButton=IDCANCEL;
        label(to_wstring(events)+L" 个事件   ·   "+to_wstring(chains)+L" 个事件组",20,10,480,-1,Heading);
        label(existing?L"使用目标库自己的设置和数据。不会合并，也不会自动运行事件。":
                       L"包含设置、连点配置、事件、事件组、库索引及相关备份。",20,42,484,-1,Subtle,24);
        int y=80;
        if(!from.empty()){path(InputX,L"原位置",from,y);y+=42;}
        path(InputY,L"新位置",to,y);y+=48;
        if(!existing&&!from.empty()){
            checkBox(Remember,L"在原位置保留一份数据（推荐）",18,y,470,true);
            if(!allowMove)EnableWindow(item(Remember),FALSE);
            y+=30;
            label(L"",20,y,484,Extra,Subtle,24);y+=30;
            if(!allowMove){label(L"原位置可能属于其他渠道，仅允许复制。",20,y,484,-1,Subtle,24);y+=26;}
        }else if(restore){
            label(existing?L"默认位置的副本可能较旧。如需迁回最新数据，请先移走旧副本。":
                           L"将初始化默认位置，不会删除外部数据。",20,y,484,-1,Warning,24);y+=30;
        }
        if(!from.empty())label(L"切换成功后，MacroTool 将自动重启。",20,y+4,484,-1,Caption,26);
        footerY=y+(from.empty()?10:46);height=footerY+64;
        button(IDCANCEL,L"取消",268,footerY+16,92);
        button(IDOK,existing?L"使用已有数据":L"使用默认目录",370,footerY+16,134);
        if(item(Remember))update();
    }
    void command(int id,int code)override{
        if(code!=BN_CLICKED)return;
        if(id==Remember)update();
        if(id==IDOK)EndDialog(h,item(Remember)&&!checked(Remember)?2:1);
    }
};

struct RecoveryForm final:Form{
    wstring message;
    void init()override{
        width=492;height=236;footerY=172;focusDefault=true;
        label(L"数据目录不可用",20,10,448,-1,Heading);
        label(L"请检查驱动器和访问权限，或重新选择已有的数据目录。",20,42,452,-1,Subtle,24);
        add(L"EDIT",Extra,message,{20,78,452,80},Message,ES_READONLY|ES_MULTILINE|WS_VSCROLL|WS_TABSTOP);
        button(IDCANCEL,L"退出",20,188,76);
        button(RestoreDir,L"使用默认目录",122,188,132);
        button(ChangeDir,L"重新选择",264,188,104);
        button(IDOK,L"重试",378,188,94);
    }
    void command(int id,int code)override{
        if(code==BN_CLICKED&&(id==RestoreDir||id==ChangeDir||id==IDOK))
            EndDialog(h,id==RestoreDir?3:id==ChangeDir?2:1);
    }
};
int recoverDirectory(const wstring& message){
    RecoveryForm f;f.message=message;return f.run(nullptr,L"MacroTool");
}
int confirmDirectory(HWND owner,const wstring& from,const wstring& to,bool existing,bool allowMove,
                     bool restore,size_t events,size_t chains){
    MigrateForm f;f.from=from;f.to=to;f.existing=existing;f.allowMove=allowMove;
    f.restore=restore;f.events=events;f.chains=chains;
    return f.run(owner,existing?L"使用已有数据":from.empty()?L"恢复默认":L"迁移数据");
}


bool preferences(HWND owner, const std::wstring& directory,J& settings,bool custom,bool packaged,ChangeDirectoryFn change,std::function<wstring(const J&)> apply){
    PrefForm f;f.change=std::move(change);f.custom=custom;f.packaged=packaged;f.root=directory;f.data=settings;f.apply=std::move(apply);
    return f.run(owner,L"设置")!=0;
}
int askClose(HWND owner,bool& remember){
    CloseForm f;int r=f.run(owner,L"关闭 MacroTool");remember=f.remember;return r;
}
