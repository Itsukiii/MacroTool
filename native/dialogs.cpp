#include "dialogs.h"
#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#pragma comment(lib,"uxtheme.lib")
#include <wincodec.h>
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
bool displaced(const J& a,const J& b,int tx,int ty){
    return std::abs(a.at("x").get<TimeUS>()-b.at("x").get<TimeUS>())>tx ||
           std::abs(a.at("y").get<TimeUS>()-b.at("y").get<TimeUS>())>ty;
}
} // namespace

std::vector<Span> summarize(const J& rows) {
    std::vector<Span> out;
    std::set<string> held;
    const int n=int(rows.size()), dx=GetSystemMetrics(SM_CXDOUBLECLK)/2,dy=GetSystemMetrics(SM_CYDOUBLECLK)/2;
    const auto limit=1000LL*GetDoubleClickTime();
    for(int i=0;i<n;){
        const J& a=rows[i];
        const auto& t=a.at("type");
        if(t=="down"||t=="key_down"){
            auto id=inputId(a);
            if(held.empty()){
                int j=i+1;
                bool moves=false,drag=false;
                for(;j<n;j++){
                    const J& b=rows[j];
                    if(b.at("type")=="wait")continue;
                    if(t=="down"&&b.at("type")=="move"){
                        moves=true;
                        drag|=displaced(a,b,2,2);
                    } else break;
                }
                if(j<n&&(rows[j].at("type")=="up"||rows[j].at("type")=="key_up")&&inputId(rows[j])==id){
                    string kind;
                    if(t=="key_down") kind="tap";
                    else if(drag||displaced(a,rows[j],0,0))kind=moves?"drag":"endpoints";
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
            held.insert(id);
        }else if(t=="key_up"||t=="up")held.erase(inputId(a));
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
        out.push_back({i,i+1,""});
        ++i;
    }
    return out;
}

wstring describe(const J& rows,const Span& s){
    const J& a=rows[s.start];
    const string& kind=s.kind.empty()?a.at("type").get_ref<const string&>():s.kind;
    const TimeUS us=duration(rows,s.start,s.end);
    if(kind=="wait") return L"等待　"+millis(us)+L" ms";
    if(a.contains("vk")){
        const auto name=keyText(a);
        if(kind=="tap") return name+L" 敲击　按住 "+millis(us)+L" ms";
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
    HWND shade=nullptr, ring=nullptr, shield=nullptr;
    int x=GetSystemMetrics(SM_XVIRTUALSCREEN),y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    int w=GetSystemMetrics(SM_CXVIRTUALSCREEN),h=GetSystemMetrics(SM_CYVIRTUALSCREEN);
    bool done=false, ok=false;
    POINT point{};
    UINT down=0;

    void aim(POINT p){
        // Only change the window regions, never read pixels from the desktop.
        UINT dpi=GetDpiForWindow(shade),unused=96;
        using Query=HRESULT(WINAPI*)(HMONITOR,int,UINT*,UINT*);
        static auto query=(Query)GetProcAddress(LoadLibraryW(L"shcore.dll"),"GetDpiForMonitor");
        if(query) query(MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST),0,&dpi,&unused);
        int r=MulDiv(77,dpi,96), thick=MulDiv(5,dpi,96), dot=MulDiv(4,dpi,96);
        int l=p.x-x-r,t=p.y-y-r;
        HRGN black=CreateRectRgn(0,0,w,h);
        HRGN hole=CreateEllipticRgn(l,t,l+2*r,t+2*r);
        CombineRgn(black,black,hole,RGN_DIFF);
        DeleteObject(hole);
        if(!SetWindowRgn(shade,black,TRUE))DeleteObject(black);
        HRGN outline=CreateEllipticRgn(0,0,2*r,2*r);
        HRGN inner=CreateEllipticRgn(thick,thick,2*r-thick,2*r-thick);
        HRGN pin=CreateEllipticRgn(r-dot,r-dot,r+dot,r+dot);
        CombineRgn(outline,outline,inner,RGN_DIFF);
        CombineRgn(outline,outline,pin,RGN_OR);
        DeleteObject(inner); DeleteObject(pin);
        if(!SetWindowRgn(ring,outline,TRUE))DeleteObject(outline);
        SetWindowPos(ring,nullptr,p.x-r,p.y-r,2*r,2*r,SWP_NOACTIVATE|SWP_NOZORDER);
    }
    static LRESULT CALLBACK proc(HWND wnd,UINT m,WPARAM wp,LPARAM lp){
        auto self=(Overlay*)GetWindowLongPtrW(wnd,GWLP_USERDATA);
        if(!self) return DefWindowProcW(wnd,m,wp,lp);
        POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        switch(m){
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            auto dc=BeginPaint(wnd,&ps);
            SetDCBrushColor(dc,wnd==self->ring?RGB(243,164,51):0);
            FillRect(dc,&ps.rcPaint,(HBRUSH)GetStockObject(DC_BRUSH));
            EndPaint(wnd,&ps); return 0;
        }
        case WM_TIMER:
            clearPreview(); return 0;
        case WM_DISPLAYCHANGE: case WM_CLOSE:
            if(self->shield)self->done=true;
            else clearPreview();
            return 0;
        case WM_MOUSEMOVE:
            ClientToScreen(wnd,&p);
            self->aim(p);return 0;
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN:
            ClientToScreen(wnd,&p);
            self->point=p;
            self->down=m;
            SetCapture(wnd);
            return 0;
        case WM_LBUTTONUP: case WM_RBUTTONUP:
            if(self->down+1==m){
                self->ok=m==WM_LBUTTONUP;
                self->done=true;
            }
            return 0;
        case WM_KEYDOWN:
            if(wp==VK_ESCAPE&&!self->down)self->done=true;
            return 0;
        case WM_ACTIVATE:
            if(self->shield==wnd && LOWORD(wp)==WA_INACTIVE)self->done=true;
            break;
        }
        return DefWindowProcW(wnd,m,wp,lp);
    }
    bool show(POINT p, bool picking){
        WNDCLASSW wc{};
        wc.lpszClassName=L"MacroTool.Aim";
        wc.lpfnWndProc=proc;
        wc.hInstance=GetModuleHandleW(nullptr);
        wc.hCursor=LoadCursorW(nullptr,IDC_CROSS);
        RegisterClassW(&wc);
        auto layer=[&](bool input, HWND owner){
            DWORD style=WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_LAYERED;
            if(!input)style|=WS_EX_TRANSPARENT|WS_EX_NOACTIVATE;
            HWND wnd=CreateWindowExW(style,wc.lpszClassName,L"",WS_POPUP,x,y,w,h,owner,nullptr,wc.hInstance,nullptr);
            if(wnd)SetWindowLongPtrW(wnd,GWLP_USERDATA,(LONG_PTR)this);
            return wnd;
        };
        shade=layer(false,nullptr);
        ring=layer(false,shade);
        if(!shade||!ring)return false;
        SetLayeredWindowAttributes(shade,0,153,LWA_ALPHA);
        SetLayeredWindowAttributes(ring,0,255,LWA_ALPHA);
        aim(p);
        ShowWindow(shade,SW_SHOWNOACTIVATE);
        ShowWindow(ring,SW_SHOWNOACTIVATE);
        if(picking){
            // An almost invisible input layer covers the hole as well as the shade.
            shield=layer(true,ring);
            if(!shield||!SetLayeredWindowAttributes(shield,0,1,LWA_ALPHA))return false;
            ShowWindow(shield,SW_SHOW);
            SetForegroundWindow(shield);
            SetFocus(shield);
        }else if(!SetTimer(shade,1,1000,nullptr))return false;
        return true;
    }
    void clear(){
        if(shield)DestroyWindow(shield);
        if(ring)DestroyWindow(ring);
        if(shade)DestroyWindow(shade);
        shield=ring=shade=nullptr;
    }
    ~Overlay(){clear();}
};
std::optional<Overlay> active;
void alert(HWND h, const wstring& msg){
    MessageBoxW(h,msg.c_str(),L"MacroTool",MB_OK|MB_ICONWARNING);
}
bool pick(HWND dialog, POINT& p){
    clearPreview();
    if(!GetCursorPos(&p)){
        alert(dialog,L"无法读取当前桌面指针，请手动填写坐标。");
        return false;
    }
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
    }else alert(dialog,L"无法创建屏幕遮罩。");
    cover.clear();
    if(IsWindow(dialog)){
        ShowWindow(dialog,SW_SHOW);
        SetForegroundWindow(dialog);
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
constexpr COLORREF BG=RGB(41,41,41), TEXT=RGB(238,238,238), ACCENT=RGB(243,185,104), FIELD=RGB(68,68,68);
enum Control {Main=10, Clear1, Play, Clear2, Floating, AutoRecord, AutoPlay, Behavior, Folder, Github,
              Tray, ExitApp, Remember, InputX, InputY, SelectPoint, Mouse, Physical, Wheel, Delta, Delay, Hold, Gap,
              Search, Choices, Unit, Extra=100};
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

void tree(HDC dc, int x, int y,int height){
    auto module=GetModuleHandleW(nullptr);
    HRSRC src=FindResourceW(module,MAKEINTRESOURCEW(103),RT_RCDATA);
    if(!src)return;
    IWICImagingFactory* factory=nullptr;
    IWICStream* stream=nullptr;
    IWICBitmapDecoder* dec=nullptr;
    IWICBitmapFrameDecode* frame=nullptr;
    IWICFormatConverter* cv=nullptr;
    UINT w=0,h=0;
    if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))&&
       SUCCEEDED(factory->CreateStream(&stream))&&
       SUCCEEDED(stream->InitializeFromMemory((BYTE*)LockResource(LoadResource(module,src)),SizeofResource(module,src)))&&
       SUCCEEDED(factory->CreateDecoderFromStream(stream,nullptr,WICDecodeMetadataCacheOnLoad,&dec))&&
       SUCCEEDED(dec->GetFrame(0,&frame))&& SUCCEEDED(factory->CreateFormatConverter(&cv))&&
       SUCCEEDED(cv->Initialize(frame,GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))&&
       SUCCEEDED(cv->GetSize(&w,&h))&&w&&h){
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),LONG(w),-LONG(h),1,32,BI_RGB};
        void* bits=nullptr;
        HBITMAP bm=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(bm&&SUCCEEDED(cv->CopyPixels(nullptr,w*4,w*h*4,(BYTE*)bits))){
            HDC mem=CreateCompatibleDC(dc);
            HGDIOBJ prior=SelectObject(mem,bm);
            AlphaBlend(dc,x,y,MulDiv(w,height,h),height,mem,0,0,w,h,{AC_SRC_OVER,0,255,AC_SRC_ALPHA});
            SelectObject(mem,prior); DeleteDC(mem);
        }
        if(bm) DeleteObject(bm);
    }
    if(cv)cv->Release();
    if(frame)frame->Release();
    if(dec)dec->Release();
    if(stream)stream->Release();
    if(factory)factory->Release();
}

void githubMark(HDC dc, int x, int y, int side,COLORREF bg){
    int state=SaveDC(dc);
    SetMapMode(dc,MM_ANISOTROPIC);
    SetWindowExtEx(dc,100,100,nullptr);
    SetViewportExtEx(dc,side,side,nullptr);
    SetViewportOrgEx(dc,x,y,nullptr);
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SelectObject(dc,GetStockObject(NULL_PEN));
    SetDCBrushColor(dc,TEXT);
    Ellipse(dc,0,0,100,100);
    SetDCBrushColor(dc,bg);
    POINT silhouette[]={{20,39},{20,17},{37,26},{63,26},{80,17},{80,39}};
    Polygon(dc,silhouette,6);
    RoundRect(dc,16,24,84,72,49,43);
    RoundRect(dc,36,64,64,112,21,24);
    HPEN stroke=CreatePen(PS_SOLID,std::max(2,side/5),bg);
    SelectObject(dc,stroke);
    POINT tail[]={{42,83},{16,88},{26,72},{13,72}};
    PolyBezier(dc,tail,4);
    RestoreDC(dc,state); DeleteObject(stroke);
}

struct Form {
    HWND h=nullptr;
    DWORD dpi=96;
    HFONT font=nullptr;
    HBRUSH back=CreateSolidBrush(BG), field=CreateSolidBrush(FIELD);
    int width=440,height=250;
    virtual ~Form(){ if(font)DeleteObject(font); DeleteObject(back); DeleteObject(field); }
    int px(int x)const{return MulDiv(x,dpi,96);}
    HWND item(int id)const{return GetDlgItem(h,id);}
    void set(int id,const wstring& s){ SetWindowTextW(item(id),s.c_str()); }
    int sel(int id)const{return (int)SendMessageW(item(id),CB_GETCURSEL,0,0);}
    void show(int id,bool visible){ShowWindow(item(id),visible?SW_SHOWNA:SW_HIDE);}
    HWND add(const wchar_t* cls,int id,const wstring& value,int x,int y,int w,int ht,DWORD style=0){
        HWND c=CreateWindowExW(0,cls,value.c_str(),WS_CHILD|WS_VISIBLE|style,px(x),px(y),px(w),px(ht),
                             h,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(c,WM_SETFONT,(WPARAM)font,TRUE);
        return c;
    }
    HWND edit(int id,const wstring& s,int x,int y,int w){
        HWND c=add(L"EDIT",id,s,x,y,w,26,WS_TABSTOP|WS_BORDER|ES_AUTOHSCROLL);
        SendMessageW(c,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(6),px(6)));
        return c;
    }
    HWND label(const wstring& s,int x,int y,int w,int id=-1){
        return add(L"STATIC",id,s,x,y,w,26,SS_CENTERIMAGE|SS_NOPREFIX);
    }
    HWND button(int id,const wstring& s,int x,int y,int w,int ht=30){
        return add(L"BUTTON",id,s,x,y,w,ht,WS_TABSTOP|BS_OWNERDRAW|BS_NOTIFY);
    }
    void checkBox(int id,const wstring& s,int x,int y,bool on){
        HWND b=add(L"BUTTON",id,s,x,y,width-x-16,26,WS_TABSTOP|BS_AUTOCHECKBOX);
        SetWindowTheme(b,L"",L"");
        Button_SetCheck(b,on?BST_CHECKED:BST_UNCHECKED);
    }
    bool checked(int id){return Button_GetCheck(item(id))==BST_CHECKED;}
    HWND combo(int id,int x,int y,int w,const wchar_t* const* list,int n,int at=0){
        HWND cb=add(L"COMBOBOX",id,L"",x,y,w,320,WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL);
        SetWindowTheme(cb,L"",L"");
        for(int i=0;i<n;++i) ComboBox_AddString(cb,list[i]);
        ComboBox_SetCurSel(cb,at); return cb;
    }
    void footer(int y,const wchar_t* ok=L"确定"){
        button(IDCANCEL,L"取消",width-195,y,80);
        button(IDOK,ok,width-104,y,84);
    }
    void move(int id,int y,int ht=26){
        RECT r{};
        GetWindowRect(item(id),&r);
        POINT p{r.left,r.top}; ScreenToClient(h,&p);
        SetWindowPos(item(id),nullptr,p.x,px(y),r.right-r.left,px(ht),SWP_NOZORDER|SWP_NOACTIVATE);
    }
    void size(int newHeight,bool center=false){
        height=newHeight;
        RECT r{0,0,px(width),px(height)},owner{};
        AdjustWindowRectExForDpi(&r,DWORD(GetWindowLongPtrW(h,GWL_STYLE)),FALSE,DWORD(GetWindowLongPtrW(h,GWL_EXSTYLE)),dpi);
        HWND parent=GetWindow(h,GW_OWNER);
        GetWindowRect(parent,&owner);
        MONITORINFO mi{sizeof(mi)};
        GetMonitorInfoW(MonitorFromWindow(parent,MONITOR_DEFAULTTONEAREST),&mi);
        auto area=mi.rcWork;
        int w=r.right-r.left,ht=r.bottom-r.top;
        if(IsIconic(parent)||!IsWindowVisible(parent))owner=area;
        int x=std::max(int(area.left),std::min(int(area.right-w),int(owner.left+owner.right-w)/2));
        int y=std::max(int(area.top),std::min(int(area.bottom-ht),int(owner.top+owner.bottom-ht)/2));
        SetWindowPos(h,nullptr,x,y,w,ht,SWP_NOACTIVATE|SWP_NOZORDER|(center?0:SWP_NOMOVE));
    }
    virtual void init()=0;
    virtual void command(int id,int code)=0;
    virtual void paint(HDC){}
    virtual bool capture(int,UINT,LPARAM){return false;}
    static LRESULT CALLBACK onKey(HWND c,UINT m,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
        auto self=(Form*)data;
        if(m==WM_GETDLGCODE&&GetPropW(c,L"mt-listening"))return DLGC_WANTALLKEYS;
        if((m==WM_KEYDOWN||m==WM_SYSKEYDOWN)&&GetPropW(c,L"mt-listening")){
            if(!(lp&(1L<<30)))self->capture(GetDlgCtrlID(c),UINT(wp),lp);
            return 0;
        }
        return DefSubclassProc(c,m,wp,lp);
    }
    void listen(int id,bool on){
        if(on){
            SetPropW(item(id),L"mt-listening",(HANDLE)1);
            SetFocus(item(id)); set(id,L"请按键…");
        } else RemovePropW(item(id),L"mt-listening");
    }
    void bindKey(int id){SetWindowSubclass(item(id),onKey,1,(DWORD_PTR)this);}
    void draw(const DRAWITEMSTRUCT& d){
        HDC dc=d.hDC; RECT r=d.rcItem;
        bool primary=d.CtlID==IDOK||d.CtlID==Tray;
        COLORREF color=primary?ACCENT:FIELD;
        if(d.itemState&ODS_SELECTED)color=primary?RGB(218,155,78):RGB(86,86,86);
        SetDCBrushColor(dc,color);
        SelectObject(dc,GetStockObject(DC_BRUSH));
        SelectObject(dc,GetStockObject(NULL_PEN));
        FillRect(dc,&r,back); RoundRect(dc,0,0,r.right,r.bottom,px(7),px(7));
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,primary?BG:TEXT);
        if(d.CtlID==Github){
            githubMark(dc,px(8),px(6),px(22),color);
            r.left+=px(24);
        }
        auto value=text(d.hwndItem);
        DrawTextW(dc,value.c_str(),-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
        if(d.itemState&ODS_FOCUS)DrawFocusRect(dc,&d.rcItem);
    }
    static INT_PTR CALLBACK dispatch(HWND h,UINT m,WPARAM wp,LPARAM lp){
        if(m==WM_INITDIALOG) SetWindowLongPtrW(h,DWLP_USER,lp);
        auto self=(Form*)GetWindowLongPtrW(h,DWLP_USER);
        if(!self)return FALSE;
        try{
            switch(m){
            case WM_INITDIALOG:{
                self->h=h;
                BOOL yes=TRUE;
                DwmSetWindowAttribute(h,20,&yes,sizeof(yes));
                self->dpi=GetDpiForWindow(h);
                self->font=CreateFontW(-self->px(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                    0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
                self->init();
                self->size(self->height,true);
                return TRUE;
            }
            case WM_CLOSE:EndDialog(h,0);return TRUE;
            case WM_COMMAND:
                if(LOWORD(wp)==IDCANCEL&&HIWORD(wp)==BN_CLICKED)EndDialog(h,0);
                else self->command(LOWORD(wp),HIWORD(wp));
                return TRUE;
            case WM_CTLCOLORDLG:return (INT_PTR)self->back;
            case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:{
                bool dark=m==WM_CTLCOLORSTATIC||m==WM_CTLCOLORBTN;
                SetTextColor((HDC)wp,TEXT); SetBkColor((HDC)wp,dark?BG:FIELD);
                return (INT_PTR)(dark?self->back:self->field);
            }
            case WM_DRAWITEM:self->draw(*(DRAWITEMSTRUCT*)lp);return TRUE;
            case WM_PRINTCLIENT:{
                RECT rect{}; GetClientRect(h,&rect);
                FillRect((HDC)wp,&rect,self->back);
                self->paint((HDC)wp);
                return TRUE;
            }
            case WM_PAINT:{
                PAINTSTRUCT ps{};
                HDC dc=BeginPaint(h,&ps); FillRect(dc,&ps.rcPaint,self->back);
                self->paint(dc); EndPaint(h,&ps); return TRUE;
            }
            }
        }catch(const std::exception& e){
            alert(h,wide(e.what()));
            if(m==WM_INITDIALOG)EndDialog(h,0);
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
        if(result<0)alert(owner,L"无法创建对话框。");
        return result>0?int(result):0;
    }
};


struct ActionForm final:Form{
    J a,key=nullptr,result;
    int kind=0;
    void init()override{
        combo(Main,135,18,280,names,10,indexOf(types,a.value("type","click")));
        label(L"动作类型",20,18,108);
        POINT p{};
        bool read=GetCursorPos(&p)!=FALSE;
        label(L"物理坐标",20,60,105,Extra);
        label(L"X",135,60,16,Extra+1);
        label(L"Y",280,60,16,Extra+2);
        edit(InputX,a.contains("x")||read?to_wstring(a.value("x",p.x)):L"",154,60,113);
        edit(InputY,a.contains("y")||read?to_wstring(a.value("y",p.y)):L"",301,60,114);
        button(SelectPoint,L"屏幕取点   ·   左键确认，右键或 Esc 取消",135,98,280);
        label(L"鼠标按键",20,143,105,Extra+3);
        combo(Mouse,135,143,280,buttons,5,indexOf(codes,a.value("button","left")));
        label(L"键盘按键",20,60,105,Extra+4);
        if(a.contains("vk"))key={{"vk",a["vk"]},{"scan",a["scan"]},{"extended",a["extended"]}};
        button(Physical,key.is_null()?L"点击后按键":keyText(key),135,60,280);
        bindKey(Physical);
        label(L"滚轮方向",20,143,105,Extra+5);
        const wchar_t* dirs[]={L"垂直（正上负下）",L"水平（正右负左）"};
        combo(Wheel,135,143,280,dirs,2,a.value("horizontal",false));
        label(L"滚动增量",20,184,105,Extra+6);
        edit(Delta,to_wstring(a.value("delta",120)),135,184,280);
        label(L"等待 (ms)",20,60,105,Extra+7);
        edit(Delay,millis(a.value("duration_us",1000000LL)),135,60,280);
        label(L"按住 (ms)",20,184,105,Extra+8);
        edit(Hold,millis(a.value("hold_us",50000LL)),135,184,280);
        label(L"双击间隔 (ms)",20,224,112,Extra+9);
        edit(Gap,L"100",135,224,280);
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
        move(Hold,kind==2?102:184);move(Extra+8,kind==2?102:184);
        int y=kind==1?274:kind==0||kind==6?234:mouse?193:xy||kind==2?151:112;
        move(IDOK,y,30);move(IDCANCEL,y,30);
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
            label(L"暂停时长",20,21,100);
            edit(Delay,millis(step.value("duration_ms",1000LL)),133,21,170);
            const wchar_t* units[]={L"秒",L"毫秒"};
            combo(Unit,316,21,100,units,2);
            footer(72);height=122;
        }else{
            label(L"搜索事件",20,18,89);
            edit(Search,L"",109,18,309);
            add(L"LISTBOX",Choices,L"",20,60,398,216,LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL|WS_TABSTOP);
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
        width=498;height=493;
        for(int id:{Main,Play}){
            int y=id==Main?18:60;
            label(id==Main?L"录制 / 停止录制":L"执行 / 停止执行",20,y,130);
            button(id,L"",152,y,248);
            button(id+1,L"清空",410,y,68);
            bindKey(id);refresh(id);
        }
        auto& ui=data["ui"];
        checkBox(Floating,L"录制和执行时显示悬浮窗",20,108,ui.value("floating",true));
        checkBox(AutoRecord,L"录制时自动最小化",20,142,ui.value("auto_record",false));
        checkBox(AutoPlay,L"执行时自动最小化",20,176,ui.value("auto_play",false));
        label(L"关闭窗口时",20,217,120);
        const wchar_t* opts[]={L"每次询问",L"进入系统托盘，双击恢复",L"直接退出程序"};
        combo(Behavior,152,217,326,opts,3,ui["close"]=="tray"?1:ui["close"]=="exit"?2:0);
        wstring path(32768,0);path.resize(GetModuleFileNameW(nullptr,path.data(),DWORD(path.size())));
        root=path.substr(0,path.rfind(L'\\')+1);
        label(L"程序目录\\config\\library.json",20,260,311);
        label(L"程序目录\\settings.json",20,285,311);
        button(Folder,L"打开配置文件夹",345,270,133);
        label(L"MacroTool   " MT_VERSION,81,343,195);
        label(L"开发者   Itsuki",81,368,194);
        HWND link=button(Github,L"GitHub",365,351,113,34);
        HWND tip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP,
            0,0,0,0,h,nullptr,GetModuleHandleW(nullptr),nullptr);
        TOOLINFOW ti{sizeof(ti)};
        ti.hwnd=h;ti.uFlags=TTF_IDISHWND|TTF_SUBCLASS;ti.uId=UINT_PTR(link);
        ti.lpszText=const_cast<wchar_t*>(url);
        SendMessageW(tip,TTM_ADDTOOLW,0,LPARAM(&ti));
        footer(439,L"应用");
    }
    wstring root;
    const wchar_t* url=L"https://github.com/Itsukiii/MacroTool";
    void paint(HDC dc)override{
        RECT line{px(20),px(324),px(width-20),px(324)+1};
        FillRect(dc,&line,field);
        tree(dc,px(20),px(347),px(40));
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
        if(id==Github||id==Folder){
            if(INT_PTR(ShellExecuteW(h,L"open",id==Github?url:(root+L"config").c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
                alert(h,L"无法打开，请检查文件夹或默认浏览器。");
        }
        if(id!=IDOK)return;
        auto& ui=data["ui"];
        ui["auto_record"]=checked(AutoRecord);
        ui["auto_play"]=checked(AutoPlay);
        ui["floating"]=checked(Floating);
        int option=sel(Behavior);
        ui["close"]=option==0?J(nullptr):J(option==1?"tray":"exit");
        auto err=apply(data);
        if(!err.empty())alert(h,err);
        else EndDialog(h,1);
    }
};
struct CloseForm final:Form{
    bool remember=false;
    void init()override{
        height=177;
        label(L"关闭窗口后，希望 MacroTool 怎么做？",21,15,398);
        checkBox(Remember,L"记住我的选择",21,57,false);
        button(Tray,L"进入系统托盘",20,112,150,36);
        button(ExitApp,L"直接退出程序",180,112,148,36);
        button(IDCANCEL,L"取消",338,112,81,36);
    }
    void command(int id,int code)override{
        if(code==BN_CLICKED&&(id==Tray||id==ExitApp)){
            remember=checked(Remember);
            EndDialog(h,id==Tray?1:2);
        }
    }
};
} // namespace

J editAction(HWND owner,const J& rows,Span span){
    ActionForm f;
    if(span.start>=0){
        f.a=rows.at(span.start);
        if(!span.kind.empty()){
            if((span.kind!="tap"&&span.kind!="click"&&span.kind!="hold")||
               span.end-span.start>3||(span.end-span.start==3&&rows.at(span.start+1).at("type")!="wait"))
                return "full";
            f.a["type"]=span.kind=="tap"?"tap":"click";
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
bool preferences(HWND owner,J& settings,std::function<wstring(const J&)> apply){
    PrefForm f;f.data=settings;f.apply=std::move(apply);
    return f.run(owner,L"MacroTool  /  设置")!=0;
}
int askClose(HWND owner,bool& remember){
    CloseForm f;int r=f.run(owner,L"关闭 MacroTool");remember=f.remember;return r;
}

