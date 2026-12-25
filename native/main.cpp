// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#include "popup.h"
#include <dwmapi.h>
#include "engine.h"
#include "dialogs.h"
#include "restart.h"
#include "clicker.h"
#include "data_root.h"
#include <roapi.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include "geometry.h"
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <sddl.h>
#include <algorithm>
#include <chrono>
#include <map>
#include <optional>
#include <sstream>
#include <iomanip>
#include <fstream>
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='amd64' publicKeyToken='6595b64144ccf1df' language='*'\"")
using namespace std;
using Id=int64_t;
using Clock=chrono::steady_clock;
constexpr UINT RestoreMsg=WM_APP+3, TrayMsg=WM_APP+4;
constexpr wchar_t ClassName[]=L"MacroTool.Main";
static const UINT taskbar=RegisterWindowMessageW(L"TaskbarCreated");
static HINSTANCE inst=GetModuleHandle(nullptr);
#ifdef MEASURE
static auto start=Clock::now();
static vector<pair<string,double>> marks;
void mark(string s){marks.emplace_back(s,chrono::duration<double,milli>(Clock::now()-start).count());}
#else
#define mark(x) ((void)0)
#endif

// A named auto-reset event is both the lifetime token and a pending activation.
struct Instance {
    HANDLE event{},wait{};
    bool first(){
        HANDLE token; DWORD size=0;
        if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))throw runtime_error("无法读取用户身份");
        GetTokenInformation(token,TokenUser,nullptr,0,&size);
        vector<BYTE> data(size);
        BOOL ok=GetTokenInformation(token,TokenUser,data.data(),size,&size);
        CloseHandle(token);
        LPWSTR name{};
        if(!ok||!ConvertSidToStringSidW(((TOKEN_USER*)data.data())->User.Sid,&name))throw runtime_error("用户身份不可用");
        wstring sid=name; LocalFree(name);
        PSECURITY_DESCRIPTOR sd{};
        if(!ConvertStringSecurityDescriptorToSecurityDescriptorW((L"D:P(A;;GA;;;"+sid+L")").c_str(),SDDL_REVISION_1,&sd,nullptr))throw runtime_error("实例权限初始化失败");
        SECURITY_ATTRIBUTES sa{sizeof(sa),sd,FALSE};
        event=CreateEventW(&sa,FALSE,FALSE,(L"Global\\MacroTool.Activate."+sid).c_str());
        DWORD err=GetLastError();LocalFree(sd);
        if(!event) throw runtime_error("无法创建实例通知");
        if(err!=ERROR_ALREADY_EXISTS)return true;
        DWORD pid=0;
        if(HWND h=FindWindowW(ClassName,nullptr))GetWindowThreadProcessId(h,&pid);
        if(pid)AllowSetForegroundWindow(pid);
        SetEvent(event);return false;
    }
    void listen(HWND h){
        if(!RegisterWaitForSingleObject(&wait,event,[](void* p,BOOLEAN){PostMessageW((HWND)p,RestoreMsg,0,0);},h,INFINITE,WT_EXECUTEDEFAULT))
            throw runtime_error("实例通知注册失败");
    }
    ~Instance(){if(wait)UnregisterWaitEx(wait,INVALID_HANDLE_VALUE);if(event)CloseHandle(event);}
};

wstring str(const J& x){return wide(x.get_ref<const string&>());}
wstring num(double x){
    wostringstream o;o<<setprecision(15)<<x;return o.str();
}
wstring readText(HWND h){
    wstring s(GetWindowTextLengthW(h)+1,L'\0');s.resize(GetWindowTextW(h,s.data(),(int)s.size()));return s;
}
enum Cmd {Settings=1,Pin,Minimize,Close,Events,Groups,Sidebar,New,Copy,Delete,Up,Down,Record,Redo,Append,AddEvent,Pause,Save,Full,Add,Edit,Clone,Earlier,Later,Clear,Play,Mode,Unit,Speeds,Capture,ClickTab=90,ClickStart=31,ClickBind,ClickClear,Select=100,Row=200,Locate,Remove,SplitA,SplitB,ScrollA,ScrollB};
enum Field {Search,Name,Hrs,Mins,Secs,Millis,Jitter,Speed,Delay,Count,Duration,Fields};
struct Hit {Box rect;int cmd,index;bool enabled;};
struct App:Canvas {
    HWND h{},bar{},input[Fields]{};
    HFONT font{};HBRUSH editBrush=CreateSolidBrush(RGB(53,54,57));
    int dpi=96,W=0,H=0,left=248,middle=248,configTop=0,configMax=0,listTop=0,top=0,sel=-1,rawSel=-1;
    bool side=true,group=false,dirty=false,loading=false,modal=false,exiting=false,inTray=false,autoMin=false,programSize=false;
    bool started=false,painted=false,settling=false;
    int hover=-1,pressed=-1,drag=-1;
    enum State{Idle,Recording,Playing,Clicking} state=Idle;
    vector<Hit> hits;
    vector<int> visible;
    vector<Span> spans;
    // Switching to groups parks only a clean event, never an unsaved draft.
    J parked;
    vector<Span> parkedSpans;
    map<Id,double> times;
    map<Id,int> eventMap;
    vector<wstring> estimates;
    Box listBox{},tableBox{};
    Store store;
    Location location;
    bool switched=false;
    Engine engine;
    J draft,oldDraft;
    bool oldDirty=false;
    Id uid=0,previous=0;
    int initial=0,how=0;
    wstring status=L"就绪",error;
    Clock::time_point since;
    NOTIFYICONDATAW ni{sizeof(ni)};
    HICON smallIcon{},largeIcon{},trayIcon{};
    ~App(){
        for(auto icon:{smallIcon,largeIcon,trayIcon})if(icon)DestroyIcon(icon);
    }
    void updateIcons(){
        auto load=[&](HICON& slot,int size,int type){
            auto fresh=(HICON)LoadImageW(inst,MAKEINTRESOURCE(101),IMAGE_ICON,size,size,0);
            if(!fresh)return;
            if(type>=0)SendMessageW(h,WM_SETICON,type,(LPARAM)fresh);
            else{
                ni.hIcon=fresh;
                if(inTray)Shell_NotifyIconW(NIM_MODIFY,&ni);
            }
            if(slot)DestroyIcon(slot);
            slot=fresh;
        };
        load(smallIcon,GetSystemMetricsForDpi(SM_CXSMICON,dpi),ICON_SMALL);
        load(largeIcon,GetSystemMetricsForDpi(SM_CXICON,dpi),ICON_BIG);
        load(trayIcon,GetSystemMetricsForDpi(SM_CXSMICON,GetDpiForSystem()),-1);
    }
    bool animations=false,byKey=false;
    int focus=-1,fade=-1,checkIndex=-1;
    bool frameTimer=false;
    float slideFrom=0,slidePosition=0;
    double frameTime=0;
    double hoverStart=0,checkStart=0,slideStart=0,sideStart=0;
    J& ui(){return store.settings["ui"];}
    const char* page(){return group?"chains":"events";}
    const char* field(){return group?"steps":"actions";}
    J& items(){return store.lib[page()];}
    J& rows(){return draft[field()];}
    J& run(){return draft["run"];}
    Id next(){return store.lib[group?"next_chain_id":"next_event_id"].get<Id>();}
    int index(Id id){
        int i=0;for(auto& x:items()){if(x["id"]==id)return i;i++;}return -1;
    }
    int px(int x) const{return MulDiv(x,dpi,96);}
    int dip(int x) const{return MulDiv(x,96,dpi);}
    void refresh(){InvalidateRect(h,nullptr,FALSE);}
    void invalidate(Box b){RECT r{px(b.x),px(b.y),px(b.x+b.w),px(b.y+b.h)};InvalidateRect(h,&r,FALSE);}
    void defer(){if(started&&!exiting)SetTimer(h,2,450,nullptr);}
    struct Modal {
        App& a;
        Modal(App& a):a(a){a.stopMotion();clearPreview();a.modal=true;a.trigger.enable(false);a.engine.mute(true);}
        ~Modal(){if(!a.switched)a.engine.mute(false);a.modal=false;a.enableTrigger();}
    };
    int ask(wstring s,UINT type=MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2){
        Modal m(*this);return confirm(h,s,type);
    }
    void warn(wstring s){
        status=s;refresh();
        if(inTray||IsIconic(h)){error=s;return;}
        ask(s,MB_OK|MB_ICONWARNING);
    }
    void setFont(){
        auto prev=font;
        font=CreateFontW(-px(14),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        for(auto e:input)SendMessage(e,WM_SETFONT,(WPARAM)font,TRUE);
        if(prev)DeleteObject(prev);
    }
    static LRESULT CALLBACK placeholder(HWND e,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
        LRESULT result=DefSubclassProc(e,m,w,l);
        if((m==WM_PAINT||m==WM_PRINTCLIENT)&&GetFocus()!=e&&!GetWindowTextLengthW(e)){
            HDC dc=m==WM_PAINT?GetDC(e):(HDC)w;
            int saved=SaveDC(dc);
            SelectObject(dc,(HFONT)SendMessage(e,WM_GETFONT,0,0));SetBkMode(dc,TRANSPARENT);
            SetTextColor(dc,RGB(166,168,175));RECT r;GetClientRect(e,&r);
            DrawTextW(dc,id==Search?L"搜索名称或 ID":L"输入名称",-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
            RestoreDC(dc,saved);if(m==WM_PAINT)ReleaseDC(e,dc);
        }
        return result;
    }
    #include "click_ui.inc"
    #include "click_app.inc"
    void controls(){
        for(int i=0;i<Fields;i++){
            input[i]=CreateWindowExW(0,L"EDIT",nullptr,WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL|(i>=Hrs?ES_CENTER:0),
                0,0,0,0,h,(HMENU)(INT_PTR)(1000+i),inst,nullptr);
            SendMessage(input[i],EM_SETLIMITTEXT,i<2?1024:22,0);
        }
        keyTarget=CreateWindowExW(0,L"BUTTON",L"",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,0,0,1,1,h,(HMENU)2000,inst,nullptr);
        SetWindowRgn(keyTarget,CreateRectRgn(0,0,0,0),FALSE);
        for(auto i:{Search,Name})SetWindowSubclass(input[i],placeholder,i,0);
        setFont();
    }
    void layout(){
        clearHover();
        RECT r; GetClientRect(h,&r); W=dip(r.right);H=dip(r.bottom);
        if(!started||IsIconic(h))return;
        clickLayout();
        if(clickPage){for(auto e:input)ShowWindow(e,SW_HIDE);refresh();return;}
        int a=side?clamp(left,224,max(224,W-694)):0;
        int x=side?a+24:14;
        int b=clamp(middle,202,max(202,W-x-460)),d=x+b+10;
        listBox={x+10,146,b-20,H-274};
        tableBox={d+12,218,W-d-38,H-298};
        configMax=max(0,(group?386:588)-(H-156));
        configTop=clamp(configTop,0,configMax);
        auto move=[&](int id,int x,int y,int width,bool show=true){
            HWND e=input[id];
            if(id>=Hrs){y-=configTop;show=show&&side&&y>=90&&y+30<=H-68;}
            if(show)SetWindowPos(e,nullptr,px(x+5),px(y+5),px(width-10),px(21),SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW);
            else ShowWindow(e,SW_HIDE);
            EnableWindow(e,state==Idle);
        };
        move(Search,x+36,100,b-92);move(Name,d+93,140,W-d-195);
        int step=(a-20)/4;
        for(int i=0;i<4;i++)move(Hrs+i,30+i*step,147,step-8);
        move(Jitter,111,210,a-148);move(Speed,111,250,a-147);move(Delay,111,290,a-148);
        move(Count,30,430,a-59,run()["mode"]=="count");
        move(Duration,30,430,a-112,run()["mode"]=="time");
        ui()["widths"]={max(1,a? a:left),b,max(1,W-d-14)};
        refresh();
    }
    void put(int i,wstring v){SetWindowTextW(input[i],v.c_str());}
    void loadRun(){
        auto& r=run();auto ms=r["interval_ms"].get<Id>();
        for(int i=Millis;i>=Hrs;--i){
            int base=i==Millis?1000:60;put(i,to_wstring(i==Hrs?ms:ms%base));ms/=base;
        }
        put(Jitter,to_wstring(r["jitter_ms"].get<Id>()));put(Speed,num(r["speed"].get<double>()));
        put(Delay,num(r["countdown_ms"].get<double>()/1000));
        put(Count,to_wstring(r["count"].get<Id>()));
        put(Duration,num(r["duration_ms"].get<double>()/unit()));
    }
    double unit(){auto& u=run()["unit"];return u=="时"?3600000:u=="分"?60000:u=="秒"?1000:1;}
    void sync(){
        auto get=[&](int i,double maxVal,bool integer=true){
            auto s=readText(input[i]); wchar_t* end;double x=wcstod(s.c_str(),&end);
            if(s.empty()||*end||!isfinite(x)||x<0||x>maxVal||(integer&&trunc(x)!=x))throw runtime_error("请检查运行配置中的数值和单位");
            return x;
        };
        J r=run();
        r["interval_ms"]=Id(((get(Hrs,2777777)*60+get(Mins,59))*60+get(Secs,59))*1000+get(Millis,999));
        r["jitter_ms"]=Id(get(Jitter,1e13));r["speed"]=get(Speed,1e100,false);
        r["countdown_ms"]=llround(get(Delay,1e10,false)*1000);
        if(r["mode"]=="count")r["count"]=Id(get(Count,2147483647));
        if(r["mode"]=="time")r["duration_ms"]=llround(get(Duration,1e13/unit(),false)*unit());
        if(r["count"]==0||r["duration_ms"]==0||r["speed"]==0)throw runtime_error("次数、时长和倍速必须大于零");
        run()=r;store.settings["defaults"][page()]=r;
    }
    void filter(){
        clearHover();visible.clear();wstring query=readText(input[Search]);int i=0;
        for(auto& x:items()){
            wstring name=str(x["name"])+L" #"+to_wstring(x["id"].get<Id>());
            if(query.empty()||FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,FIND_FROMSTART|NORM_IGNORECASE,name.c_str(),-1,query.c_str(),-1,nullptr,nullptr,0,0)>=0)
                visible.push_back(i);
            i++;
        }
        listTop=0;refresh();
    }
    void rebuild(){
        estimates.clear();
        int i=0;
        if(times.empty())for(auto& e:store.lib["events"]){
            auto id=e["id"].get<Id>();eventMap[id]=i++;
            double t=0;for(auto& a:e["actions"])if(a["type"]=="wait")t+=a["duration_us"].get<double>()/1e6;
            times[id]=t;
        }
        for(auto& e:items()){
            int missing=0;double seconds=0,speed=e.contains("run")?e["run"]["speed"].get<double>():store.settings["defaults"][page()]["speed"].get<double>();
            auto s=to_wstring(e[field()].size());
            if(group){
                for(auto& step:e["steps"]){
                    if(step["type"]=="pause")seconds+=step["duration_ms"].get<double>()/1000;
                    else if(auto it=times.find(step["event_id"]);it!=times.end()) seconds+=it->second/speed;
                    else missing++;
                }
                s+=L" 步 · "+to_wstring(missing)+L" 失效 · ";
            }else{s+=L" 动作 · ";seconds=times[e["id"]]/speed;}
            wostringstream out;out<<fixed<<setprecision(3)<<seconds;
            estimates.push_back(s+(missing?L"时长未知":out.str()+L" s"));
        }
        filter();
    }


    int count(){return compressed()?int(spans.size()):int(rows().size());}
    bool compressed(){return !group&&state!=Recording&&ui()["full"]==false;}
    Span span(int i){return compressed()?spans.at(i):Span{i,i+1,{}};}
    int visual(int raw){
        if(raw<0||!compressed())return raw;
        return int(lower_bound(spans.begin(),spans.end(),raw,[](const Span& s,int i){return s.end<=i;})-spans.begin());
    }
    int capacity(Box b,int line){return max(1,b.h/line);}
    void reveal(){
        if(sel>=0)top=clamp(top,max(0,sel-capacity(tableBox,34)+1),sel);
        refresh();
    }
    void mapRows(int raw=-1){
        clearHover();
        spans=compressed()?summarize(rows()):vector<Span>{};
        rawSel=min(raw,int(rows().size())-1);
        sel=visual(rawSel);reveal();
    }
    void load(Id id,bool fresh=false){
        int n=index(id);uid=n<0?0:id;loading=true;
        bool reuse=!group&&uid&&parked.is_object()&&parked["id"]==uid;
        if(reuse){
            draft=move(parked);spans=move(parkedSpans);rawSel=sel=-1;
        }else draft=n<0?J{{"name",fresh?utf8((group?L"事件组 ":L"事件 ")+to_wstring(next())):""},{"id",next()},{field(),J::array()}}:items()[n];
        if(!draft.contains("run"))run()=store.settings["defaults"][page()];
        put(Name,str(draft["name"]));loadRun();
        loading=dirty=false;top=0;status=L"就绪";
        ui()[page()]=uid?J(uid):J(nullptr);ui()["page"]=page();
        if(!reuse)mapRows();
        layout();defer();
        auto it=find(visible.begin(),visible.end(),n);
        if(it!=visible.end()){
            int k=int(it-visible.begin());listTop=clamp(listTop,max(0,k-capacity(listBox,58)+1),k);
        }
    }
    void switchPage(bool g){
        clearHover();slideStart=0;checkStart=0;checkIndex=-1;
        if(g&&!group&&uid&&!dirty){
            parked=move(draft);parkedSpans=move(spans);
        }
        group=g;configTop=0;put(Search,L"");rebuild();
        auto& x=ui()[page()];load(x.is_number_integer()?x.get<Id>():0);
    }
    void commit(J lib,Id select){
        store.saveLibrary(move(lib));
        eventMap.clear();times.clear();parked=nullptr;parkedSpans.clear();
        put(Search,L"");rebuild();load(select);status=L"已保存";
    }
    void save(){
        sync();
        if(readText(input[Name]).find_first_not_of(L" \t\r\n　")==wstring::npos)throw runtime_error("请填写名称");
        J lib=store.lib;
        if(uid)lib[page()][index(uid)]=draft;else lib[page()].push_back(draft);
        commit(move(lib),draft["id"]);
    }
    bool protect(){
        if(!dirty)return true;
        int r=ask(L"保存当前修改？选择“否”将放弃更改。",MB_YESNOCANCEL|MB_ICONQUESTION|MB_DEFBUTTON3);
        if(r==IDYES)save();
        return r!=IDCANCEL;
    }
    void change(int p,int end,const J& add){
        auto& r=rows();
        r.erase(r.begin()+p,r.begin()+end);
        r.insert(r.begin()+p,add.begin(),add.end());
        if(!uid&&draft["name"]=="")put(Name,(group?L"事件组 ":L"事件 ")+to_wstring(next()));
        dirty=true;status=L"未保存";mapRows(p+max(0,int(add.size())-1));
    }
    bool expandShared(int i){
        if(!compressed()||i<0||(!spans[i].linked&&(!i||!spans[i-1].linked)))return false;
        sel=i;rawSel=spans[i].start;toggle();reveal();
        status=L"共用修饰键，已展开，请按原始动作编辑";
        return true;
    }
    void shift(int i,int dest){
        if(i<0||dest<0||i>=count()||dest>=count()||i==dest)return;
        if(expandShared(i)||expandShared(dest))return;
        auto a=span(i),b=span(dest);auto it=rows().begin();
        if(i<dest)rotate(it+a.start,it+a.end,it+b.end);
        else rotate(it+b.start,it+a.start,it+a.end);
        dirty=true;status=L"未保存";mapRows(i<dest?b.end-a.end+a.start:b.start);
    }
    void toggle(){
        int pos=count()?span(min(top,count()-1)).start:0;
        if(sel>=0) {
            auto s=span(sel);
            if(rawSel<s.start||rawSel>=s.end)rawSel=s.start;
        }
        ui()["full"]=!ui()["full"].get<bool>();
        mapRows(rawSel);top=visual(pos);defer();
    }
    void edit(int cmd){
        bool existing=cmd==Edit;
        if((existing&&sel<0)||expandShared(sel))return;
        int p=sel<0?int(rows().size()):span(sel).end;
        auto s=existing?span(sel):Span{-1,-1,{}};
        Modal modal(*this);
        J result;
        if(group){
            J step=existing?rows()[s.start]:J{{"type",cmd==Pause?"pause":"event"}};
            if(step["type"]=="event"&&eventMap.empty())throw runtime_error("请先保存一个事件");
            auto value=editStep(h,step,store.lib["events"]);
            if(!value.is_null())result=J::array({value});
        }else result=editAction(h,rows(),s);
        if(result.is_null())return;
        if(result.is_string()){toggle();sel=rawSel=s.start;reveal();return;}
        change(existing?s.start:p,existing?s.end:p,result);
    }
    int options(int cmd,initializer_list<const wchar_t*> names,int active=-1){
        for(auto v:hits)if(v.cmd==cmd&&(cmd!=Locate||v.index==sel)){
            Box b=v.rect;if(cmd==Speeds){b.w+=b.x-105;b.x=105;}
            RECT r{px(b.x),px(b.y),px(b.x+b.w),px(b.y+b.h)};
            MapWindowPoints(h,nullptr,(POINT*)&r,2);
            Modal modal(*this);
            return chooseOption(h,r,vector<wstring>(names.begin(),names.end()),active)+1;
        }
        return 0;
    }
    int menu(initializer_list<const wchar_t*> names){
        HMENU m=CreatePopupMenu();int id=0;for(auto v:names)AppendMenuW(m,MF_STRING,++id,v);
        POINT pt{120,120};GetCursorPos(&pt);SetForegroundWindow(h);
        if(state==Idle)trigger.enable(false);
        int result=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,h,nullptr);
        if(state==Idle)enableTrigger();
        DestroyMenu(m);PostMessage(h,WM_NULL,0,0);return result;
    }
    void setPin(bool on){
        if(!SetWindowPos(h,on?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE))
            throw runtime_error("置顶切换失败");
        ui()["pin"]=on;invalidate({W-128,5,38,36});defer();
    }
    Geometry normal;
    bool positioning=false;
    void rememberNormal(){
        if(!started||positioning||inTray||IsIconic(h)||!IsWindowVisible(h))return;
        RECT r{};
        if(GetWindowRect(h,&r)&&r.right>r.left&&r.bottom>r.top)
            normal=Geometry::capture(r,GetDpiForWindow(h));
    }
    void place(RECT target){
        RECT actual{};GetWindowRect(h,&actual);
        if(EqualRect(&actual,&target))return;
        positioning=true;
        SetWindowPos(h,nullptr,target.left,target.top,target.right-target.left,target.bottom-target.top,SWP_NOZORDER|SWP_NOACTIVATE);
        positioning=false;
    }

    static filesystem::path chooseDirectory(HWND owner){
        Microsoft::WRL::ComPtr<IFileOpenDialog> picker;
        Microsoft::WRL::ComPtr<IShellItem> item;
        if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&picker))))
            throw runtime_error("无法创建系统目录选择器");
        picker->SetTitle(L"选择数据目录");
        picker->SetOptions(FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT);
        auto hr=picker->Show(owner);
        if(hr==HRESULT_FROM_WIN32(ERROR_CANCELLED))return {};
        PWSTR path=nullptr;
        if(FAILED(hr)||FAILED(picker->GetResult(&item))||FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&path)))
            throw runtime_error("无法读取所选目录");
        filesystem::path result(path);CoTaskMemFree(path);return result;
    }
    bool openData(){
        location.base=DataRoot::current(&location.packaged);
        for(;;){
            try{location.open(store);return true;}
            catch(exception& e){
                int action=recoverDirectory(wide(e.what()));
                if(action<=0)return false;
                if(action==1)continue;
                try{
                    auto p=action==3?location.base:chooseDirectory(nullptr);
                    if(p.empty())continue;
                    auto target=location.probe(p,nullptr);
                    if(confirmDirectory(nullptr,L"",p.wstring(),target.existing,false,
                                         target.path==location.base,target.events,target.chains)==1)
                        location.activate(target,nullptr,false);
                }catch(exception& ex){confirm(nullptr,wide(ex.what()),MB_OK);}
            }
        }
    }
    void settingsDialog(){
        Modal modalGuard(*this);
        auto apply=[&](const J& data)->wstring{
            if(click.conflicts(data.at("hotkeys")))return L"与连点器触发键冲突";
            auto e=engine.bind(data.at("hotkeys"));if(!e.empty())return e;
            try{store.saveSettings(data);}catch(exception& ex){engine.bind(store.settings["hotkeys"]);return wide(ex.what());}
            return {};
        };
        auto changeRoot=[&](HWND owner,bool restoreDefault,const J& data){
            if(state!=Idle||exiting)return false;
            auto p=restoreDefault?location.base:chooseDirectory(owner);
            if(p.empty())return false;
            auto target=location.probe(p,&store);
            if(target.path.empty())return false;
            auto old=store.root().wstring();
            auto askSave=[&](const wchar_t* text){return confirm(owner,text,MB_YESNOCANCEL|MB_ICONQUESTION|MB_DEFBUTTON3);};
            int draftChoice=dirty?askSave(group?L"事件组有未保存的修改。":L"事件有未保存的修改。"):IDNO;
            if(draftChoice==IDCANCEL)return false;
            int prefsChoice=data!=store.settings?askSave(L"设置有未保存的修改。"):IDNO;
            if(prefsChoice==IDCANCEL)return false;
            if(!target.existing&&draftChoice==IDYES&&!uid)++(group?target.chains:target.events);
            int mode=confirmDirectory(owner,old,target.path.wstring(),target.existing,target.allowMove,
                                      target.path==location.base,target.events,target.chains);
            if(mode<=0)return false;
            if(draftChoice==IDYES)save();
            if(prefsChoice==IDYES){
                J edited=store.settings;
                edited["hotkeys"]=data.at("hotkeys");
                for(auto key:{"auto_record","auto_play","floating","close"})edited["ui"][key]=data.at("ui").at(key);
                auto error=apply(edited);
                if(!error.empty()){confirm(owner,error,MB_OK);return false;}
            }
            clickFlush();if(clickPending)throw runtime_error("连点配置保存失败，未切换");
            persist();
            bool restarting=false;
            location.handoff=[&]{return restarting=Restart::launch(h,location.packaged,pageIndex());};
            exiting=true;
            bool complete;
            try{complete=location.activate(target,&store,mode==2);}
            catch(...){location.handoff={};exiting=false;throw;}
            location.handoff={};switched=true;
            if(!restarting)confirm(owner,L"目录已切换，但无法自动重启。请手动重新打开 MacroTool。",MB_OK);
            if(!complete&&confirm(owner,L"已切换到新位置，原位置仍有部分数据。\n选择“继续”查看原位置。",MB_YESNO)==IDYES)
                ShellExecuteW(owner,L"open",old.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
            return true;
        };
        preferences(h,store.root().wstring(),store.settings,location.custom,location.packaged,changeRoot,apply);
    }

    void persist(){
        if(switched)return;
        KillTimer(h,2);
        rememberNormal();
        ui()["geometry"]={normal.x,normal.y,normal.width,normal.height};
        store.saveSettings(store.settings);
    }
    void action(int cmd,int i=0,bool fromHotkey=false){
        if(modal||exiting)return;
        if((cmd==Remove||cmd==Locate||cmd==Row)&&(i<0||i>=count()))return;
        if(cmd==Select&&(i<0||i>=int(items().size())))return;
        clearPreview();
        if(cmd==Close){close(false);return;}
        if(cmd==Minimize){autoMin=false;SendMessageW(h,WM_SYSCOMMAND,SC_MINIMIZE,0);return;}
        if(cmd==Pin){setPin(!ui()["pin"].get<bool>());return;}
        if(cmd>=ClickStart&&cmd<90){clickAction(cmd,i);return;}
        if(cmd==ClickTab&&state==Idle){showClick(true);return;}
        if(cmd==Sidebar){side=!side;sideStart=motion();layout();return;}
        if(state!=Idle){
            if((state==Playing&&cmd==Play)||(state==Recording&&cmd==Record))stop();
            return;
        }
        if(clickPage&&cmd!=Settings&&cmd!=Events&&cmd!=Groups){
            if(!fromHotkey)return;
            showClick(false);
        }
        switch(cmd){
        case Events:case Groups:{
            bool change=group!=(cmd==Groups);
            if(change&&!protect())break;
            if(clickPage)showClick(false);
            if(change){slideFrom=slidePosition;switchPage(cmd==Groups);slideStart=motion();}break;
        }
        case Settings:{
            clickFlush();KillTimer(h,2);settingsDialog();
            if(switched){if(inTray)Shell_NotifyIconW(NIM_DELETE,&ni);trigger.reset();engine.shutdown();DestroyWindow(h);return;}
            refresh();break;
        }
        case Select:{
            auto id=items().at(i)["id"].get<Id>();if(id!=uid&&protect())load(id);break;
        }
        case New: if(protect()){load(0,true);SetFocus(input[Name]);SendMessage(input[Name],EM_SETSEL,0,-1);}break;
        case Save:save();break;
        case Delete:{
            if(!uid)break;
            wstring msg=L"删除「"+str(items()[index(uid)]["name"])+L"」及当前编辑？";
            if(!group)for(auto& c:store.lib["chains"]){
                int n=0;for(auto& step:c["steps"]){++n;if(step["type"]=="event"&&step["event_id"]==uid)
                    msg+=L"\n「"+str(c["name"])+L"」第 "+to_wstring(n)+L" 步将失效";}}
            if(ask(msg)==IDYES){auto lib=store.lib;lib[page()].erase(index(uid));commit(move(lib),0);}break;
        }
        case Copy:case Up:case Down:{
            if(!uid||!protect())break;
            auto lib=store.lib;auto& list=lib[page()];int n=index(uid);Id id=uid;
            if(cmd==Copy){
                auto e=list[n];e["name"]=e["name"].get<string>()+" 副本";e["id"]=id=next();list.push_back(move(e));
            }else{
                int j=n+(cmd==Up?-1:1);if(j<0||j>=(int)list.size())break;swap(list[n],list[j]);
            }commit(move(lib),id);break;
        }
        case Record:case Redo:case Append:record(cmd);break;
        case Play:play(fromHotkey);break;
        case Full:toggle();break;
        case Add:case Edit:case AddEvent:case Pause:edit(cmd);break;
        case Clone:
            if(sel>=0&&!expandShared(sel)){
                auto s=span(sel);
                change(s.end,s.end,J(rows().begin()+s.start,rows().begin()+s.end));
            }
            break;
        case Earlier:case Later:shift(sel,sel+(cmd==Earlier?-1:1));break;
        case Clear:if(ask(L"清空当前全部内容？")==IDYES)change(0,int(rows().size()),J::array());break;
        case Remove:{if(expandShared(i))break;auto s=span(i);change(s.start,s.end,J::array());break;}
        case Row:sel=i;rawSel=span(i).start;refresh();break;
        case Locate:{
            auto s=span(i);int n=s.wheel>=0?s.wheel:s.start;
            if(s.kind=="drag"||s.kind=="endpoints"||s.kind=="move"){
                sel=i;rawSel=s.start;int c=options(Locate,{L"预览起点",L"预览终点"});if(!c)break;if(c==2)n=s.end-1;
            }
            auto& a=rows()[n];preview(a["x"],a["y"]);break;
        }
        case Capture:{auto& v=store.settings["capture"][array{"buttons","wheel","keyboard","move"}[i]];v=!v.get<bool>();checkIndex=i;checkStart=motion();defer();refresh();break;}
        case Speeds:{int at=-1,j=0;for(double x:{.25,.5,1.,1.5,2.,5.,10.}){if(run()["speed"]==x)at=j;++j;}
            int k=options(cmd,{L"0.25×",L"0.5×",L"1×",L"1.5×",L"2×",L"5×",L"10×"},at);
            if(k)put(Speed,array{L"0.25",L"0.5",L"1",L"1.5",L"2",L"5",L"10"}[k-1]);break;}
        case Mode:case Unit:{
            int k=cmd==Mode?options(cmd,{L"按完整轮数",L"按实际时长",L"手动停止"},run()["mode"]=="manual"?2:run()["mode"]=="time"?1:0)
                :options(cmd,{L"毫秒",L"秒",L"分",L"时"},unit()==1?0:unit()==1000?1:unit()==60000?2:3);
            if(!k)break;
            if(cmd==Mode)run()["mode"]=array{"count","time","manual"}[k-1];
            else run()["unit"]=array{"毫秒","秒","分","时"}[k-1];
            changed();layout();break;
        }
        }
    }
    void changed(){
        if(uid||!rows().empty()||draft["name"]!=""){dirty=true;status=L"未保存";}
        try{sync();defer();}catch(exception&){status=L"请检查运行配置";}
        refresh();
    }


    Microsoft::WRL::ComPtr<ITaskbarList3> recordingIndicator;
    void trayText(){
        auto title=state==Clicking?L"MacroTool · 连点中":state==Recording?L"MacroTool · 录制中":state==Playing?L"MacroTool · 执行中":L"MacroTool";
        if(state==Recording&&!bar){
            if(SUCCEEDED(CoCreateInstance(CLSID_TaskbarList,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&recordingIndicator))) && SUCCEEDED(recordingIndicator->HrInit())){
                recordingIndicator->SetProgressValue(h,1,1);
                recordingIndicator->SetProgressState(h,TBPF_ERROR);
            }
        }else if(recordingIndicator){
            recordingIndicator->SetProgressState(h,TBPF_NOPROGRESS);recordingIndicator.Reset();
        }
        SetWindowTextW(h,title);lstrcpynW(ni.szTip,title,128);
        if(inTray)Shell_NotifyIconW(NIM_MODIFY,&ni);
    }
    void restore(){
        autoMin=false;
        if(inTray){Shell_NotifyIconW(NIM_DELETE,&ni);inTray=false;}
        if(IsIconic(h))SendMessageW(h,WM_SYSCOMMAND,SC_RESTORE,0);
        if(!IsWindowVisible(h))ShowWindow(h,SW_SHOW);
        HWND target=GetLastActivePopup(h);
        if(!SetForegroundWindow(target)){FLASHWINFO f{sizeof(f),target,FLASHW_TRAY,3,0};FlashWindowEx(&f);}
        if(!error.empty()&&!modal){auto e=exchange(error,{});warn(e);}
    }
    void mini(const char* option){
        if(ui()[option]==true&&!inTray&&!IsIconic(h)){
            programSize=true;SendMessageW(h,WM_SYSCOMMAND,SC_MINIMIZE,0);programSize=false;autoMin=true;
        }
    }
    void stopForClose(){
        autoMin=false;
        if(state==Clicking)stopClick();
        if(state==Playing){
            auto p=engine.endPlay();
            finish();status=L"已停止";
            if(!p.error.empty())warn(p.error);
        }else if(state==Recording)stop();
        UpdateWindow(h);
    }
    void close(bool direct){
        if(exiting||modal)return;
        endCapture();clickFlush();
        if(!direct){
            auto pref=ui()["close"];bool remember=false;
            int c=pref=="exit"?2:pref=="tray"?1:0;
            if(!c){
                stopForClose();
                if(IsIconic(h))restore();
                Modal m(*this);c=askClose(h,remember);
            }
            if(!c)return;
            if(c==1){
                if(!Shell_NotifyIconW(NIM_ADD,&ni)){warn(L"无法添加托盘图标，主窗口将保持可见");return;}
                rememberNormal();inTray=true;autoMin=false;ShowWindow(h,SW_HIDE);
            }
            if(remember){ui()["close"]=c==1?"tray":"exit";defer();}
            if(c==1)return;
        }
        exiting=true;
        trigger.enable(false);
        auto cancelExit=[&]{exiting=false;enableTrigger();};
        try{
            clearPreview();
            stopForClose();
            if(dirty&&(inTray||IsIconic(h)))restore();
            if(!protect()){cancelExit();return;}
            try{if(clickPending)throw runtime_error("连点配置未能保存");persist();}catch(exception& e){
                if(ask(wide(e.what())+L"\n放弃本次设置变更并退出？")!=IDYES){cancelExit();return;}
            }
        }catch(...){cancelExit();restore();throw;}
        if(inTray)Shell_NotifyIconW(NIM_DELETE,&ni);
        trigger.reset();engine.shutdown();DestroyWindow(h);
    }
    static LRESULT CALLBACK barProc(HWND b,UINT msg,WPARAM wp,LPARAM lp){
        auto a=(App*)GetWindowLongPtrW(b,GWLP_USERDATA);
        if(msg>=WM_MOUSEFIRST&&msg<=WM_MOUSELAST&&GetMessageExtraInfo()==0x4D54494E)return 0;
        if(msg==WM_NCCREATE){a=(App*)((CREATESTRUCT*)lp)->lpCreateParams;SetWindowLongPtrW(b,GWLP_USERDATA,(LONG_PTR)a);}
        if(a){
            RECT rc;GetClientRect(b,&rc);int edge=rc.right-MulDiv(66,GetDpiForWindow(b),96);
            if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
            if(msg==WM_DPICHANGED){
                RECT r=*(RECT*)lp;
                SetWindowPos(b,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
                int radius=MulDiv(16,HIWORD(wp),96);
                SetWindowRgn(b,CreateRoundRectRgn(0,0,r.right-r.left+1,r.bottom-r.top+1,radius,radius),TRUE);
                return 0;
            }
            if(msg==WM_NCHITTEST){POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(b,&p);return p.x<edge?HTCAPTION:HTCLIENT;}
            if(msg==WM_LBUTTONUP||msg==WM_CLOSE){PostMessage(a->h,WM_APP+42,0,0);return 0;}
            if(msg==WM_PAINT||msg==WM_PRINTCLIENT){
                PAINTSTRUCT ps{};auto dc=msg==WM_PAINT?BeginPaint(b,&ps):(HDC)wp;
                try{
                    auto& cv=*a;
                    if(!cv.rt)cv.device();
                    verify(cv.rt->BindDC(dc,&rc));auto dpi=GetDpiForWindow(b);
                    cv.rt->SetDpi(float(dpi),float(dpi));cv.rt->BeginDraw();
                    cv.rt->Clear(D2D1::ColorF(panel));
                    int width=MulDiv(rc.right,96,dpi),height=MulDiv(rc.bottom,96,dpi);
                    cv.icon({8,0,24,height},a->state==Recording?Icon::Record:Icon::Play,a->state==Recording?danger:gold);
                    auto line=a->status;
                    if(a->state==Clicking&&!a->stats.preparing)line=wstring(ClickConfig::names[a->click.button])+L"   "+
                        to_wstring(a->stats.count)+L" 次    "+clickNumber(a->stats.cps)+L" CPS    "+clickTime(a->stats.elapsed);
                    cv.text({38,0,width-114,height},line,white);
                    Box stop{width-70,5,65,height-10};cv.fill(stop,0xbc4544,6);
                    cv.labelIcon(stop,Icon::Stop,L"停止",white);
                    if(FAILED(cv.rt->EndDraw()))cv.reset();
                }catch(...){a->reset();}
                if(msg==WM_PAINT)EndPaint(b,&ps);return 0;
            }
        }
        return DefWindowProcW(b,msg,wp,lp);
    }
    void showBar(bool playback){
        if(!ui()["floating"].get<bool>())return;
        vector<POINT> points;
        auto scan=[&](const J& a){for(auto& x:a)if(x.contains("x")&&x["type"]!="move")points.push_back({x["x"].get<LONG>(),x["y"].get<LONG>()});};
        if(playback){
            if(!group)scan(rows());
            else for(auto& s:rows())if(s["type"]=="event"&&eventMap.count(s["event_id"]))
                scan(store.lib["events"][eventMap[s["event_id"]]]["actions"]);
        }
        MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mi);
        if(state==Clicking){POINT p;if(GetCursorPos(&p))points.push_back(p);}
        int w=px(state==Clicking?480:408),height=px(40);
        for(int y=mi.rcWork.top+12;y+height<mi.rcWork.bottom;y+=height+4)
          for(int x=mi.rcWork.right-12-w;x>mi.rcWork.left;x-=w+4){
            RECT r{x-2,y-2,x+w+2,y+height+2};
            if(any_of(points.begin(),points.end(),[&](POINT p){return PtInRect(&r,p);}))continue;
            bar=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE,L"MacroTool.Bar",L"MacroTool",WS_POPUP,
                 x,y,w,height,nullptr,nullptr,inst,this);
            if(!bar)throw runtime_error("无法创建悬浮窗");
            SetWindowRgn(bar,CreateRoundRectRgn(0,0,w+1,height+1,px(16),px(16)),FALSE);
            ShowWindow(bar,SW_SHOWNOACTIVATE);return;
          }
        throw runtime_error("悬浮窗无法避开目标坐标，请在设置中关闭悬浮窗");
    }
    void finish(){
        KillTimer(h,1);
        if(bar){DestroyWindow(bar);bar=nullptr;}
        state=Idle;settling=false;enableTrigger();trayText();layout();
        if(autoMin&&!exiting&&!inTray&&IsIconic(h))restore();
        autoMin=false;
    }
    void record(int cmd){
        auto& cfg=store.settings;
        if(cfg["capture"]["keyboard"]==true && (location.noticeRequired || !cfg.contains("keyboard_notice_v1") || cfg.at("keyboard_notice_v1")!=true)){
            if(inTray||IsIconic(h))restore();
            Modal notice(*this);
            if(!confirmKeyboardRecording(h))return;
            auto prefs=store.settings;
            prefs["keyboard_notice_v1"]=true;
            store.saveSettings(move(prefs));
            location.acknowledged();
        }
        if(group){if(!protect())return;switchPage(false);}
        if(cmd==Record&&!protect())return;
        if(cmd==Redo&&ask(L"重新录制将覆盖当前动作。继续吗？")!=IDYES)return;
        previous=uid;how=cmd;oldDirty=dirty;
        if(cmd==Redo)oldDraft=draft;
        status=L"录制准备中";
        try{
            if(inTray&&!ui()["floating"].get<bool>())restore();
            showBar(false);
            trigger.enable(false);
            engine.record(store.settings["capture"]);
        }catch(...){finish();throw;}
        state=Recording;
        if(cmd==Record)load(0,true);
        if(cmd==Redo)rows()=J::array();
        initial=int(rows().size());mapRows();top=max(0,initial-capacity(tableBox,34));
        since=Clock::now();status=L"录制中";layout();trayText();mini("auto_record");SetTimer(h,1,30,nullptr);
    }
    void play(bool fromHotkey){
        if(rows().empty())return;
        sync();
        auto& events=store.lib["events"];
        auto prompt=engine.check(draft,events);
        if(!prompt.empty()&&ask(prompt)!=IDYES)return;
        status=L"准备执行";
        try{
            showBar(true);mini("auto_play");
            trigger.enable(false);
            engine.play(draft,events,fromHotkey);
        }catch(...){finish();throw;}
        state=Playing;layout();trayText();SetTimer(h,1,30,nullptr);
    }
    void ingest(J packet){
        if(packet.empty())return;
        int n=capacity(tableBox,34);bool follow=top+n>=int(rows().size());
        for(auto& a:packet)rows().push_back(move(a));
        if(follow)top=max(0,int(rows().size())-n);
        dirty=true;
    }
    void stop(){
        if(state==Clicking){stopClick();return;}
        if(state==Playing){engine.stop();settling=true;return;}
        if(state!=Recording||settling)return;
        settling=true;
        wstring err;
        try{ingest(engine.endRecord(err));}catch(exception& e){err=wide(e.what());}
        bool empty=initial==(int)rows().size();
        if(empty&&how==Redo){draft=move(oldDraft);dirty=oldDirty;}
        oldDraft=nullptr;
        finish();
        if(empty&&how==Record)load(previous);else mapRows();
        status=empty?L"空录制已取消":L"录制结束 · 请核对并保存";
        if(!empty&&err.empty())try{engine.check(draft,store.lib["events"]);}catch(exception& e){err=wide(e.what());}
        if(!err.empty())warn(err);
    }
    void tick(){
        if(state==Clicking){updateClick();return;}
        if(modal||settling&&state==Recording)return;
        if(state==Recording){
            ingest(engine.drain());
            status=L"录制中 · "+to_wstring(chrono::duration_cast<chrono::seconds>(Clock::now()-since).count())+L" 秒 · "+to_wstring(rows().size())+L" 动作";
        }else if(state==Playing){
            auto p=engine.progress();status=p.text;
            if(p.row>=0&&p.row<(int)rows().size()&&visual(p.row)!=sel){sel=visual(p.row);rawSel=p.row;reveal();}
            if(!p.running){finish();if(!p.error.empty())warn(p.error);}
        }
        if(bar)InvalidateRect(bar,nullptr,FALSE);
        refresh();
    }


    static double nowMs(){
        return chrono::duration<double,milli>(Clock::now().time_since_epoch()).count();
    }
    double motion(){
        if(!animations||modal||IsIconic(h)||!IsWindowVisible(h))return 0;
        if(!frameTimer)frameTimer=SetTimer(h,3,USER_TIMER_MINIMUM,nullptr)!=0;
        return frameTimer?nowMs():0;
    }
    float amount(double start,int duration=105)const{
        return start?clamp(float(frameTime-start)/duration,0.f,1.f):1.f;
    }
    void invalidateHit(int k){
        if(k>=0&&k<int(hits.size()))invalidate(hits[k].rect);
    }
    void clearHover(){
        invalidateHit(hover);invalidateHit(fade);
        hover=fade=-1;hoverStart=0;
    }
    void stopMotion(){
        clearHover();
        if(frameTimer)KillTimer(h,3);
        frameTimer=false;sideStart=slideStart=checkStart=0;
        checkIndex=-1;slidePosition=float(pageIndex());refresh();
    }
    void animate(){
        frameTime=nowMs();
        if(hoverStart){
            invalidateHit(hover);invalidateHit(fade);
            if(amount(hoverStart)>=1){hoverStart=0;fade=-1;}
        }
        if(sideStart){
            invalidate({W-124,46,110,34});
            if(amount(sideStart,140)>=1)sideStart=0;
        }
        if(checkStart){
            invalidate({26,529+checkIndex*36-configTop,28,28});
            if(amount(checkStart,140)>=1){checkIndex=-1;checkStart=0;}
        }
        if(slideStart){
            invalidate({14,42,350,42});
            if(amount(slideStart,175)>=1)slideStart=0;
        }
        if(!clickAnimate()&&!hoverStart&&!sideStart&&!checkStart&&!slideStart){
            KillTimer(h,3);frameTimer=false;
        }
    }
    void over(int t){
        if(t==hover)return;
        invalidateHit(fade); // retire the previous fade before replacing its slot
        fade=hover;hover=t;hoverStart=motion();
        invalidateHit(hover);invalidateHit(fade);
        if(!hoverStart)fade=-1;
    }
    int last(){return int(hits.size())-1;}
    float heat(){
        if(!hits.back().enabled)return 0;
        if(pressed==last())return 1;
        if(hover==last())return amount(hoverStart);
        return fade==last()?1-amount(hoverStart):0;
    }
    bool hit(Box b,int cmd,int i=0,bool enabled=true){
        if(cmd==Mode||cmd==Unit||cmd==Speeds||cmd==Capture){
            int bottom=min(b.y+b.h,H-69);
            b.y=max(b.y,89);b.h=max(0,bottom-b.y);
        }
        hits.push_back({b,cmd,i,enabled});
        return enabled&&last()==hover;
    }
    void labelIcon(Box b,Icon symbol,wstring title,unsigned c,int font=0,int size=17){
        if(title.empty()){icon(b,symbol,c,size);return;}
        int width=int(title.size())*(font==1?16:14);
        if(b.w<width+size+10){text(b,title,c,font,true);return;}
        int start=b.x+(b.w-width-size-6)/2;
        icon({start,b.y,size,b.h},symbol,c,size);
        text({start+size+6,b.y,width+5,b.h},title,c,font);
    }
    void button(Box b,int cmd,Icon symbol,wstring title,bool enabled=true,int style=0,int font=0){
        hit(b,cmd,0,enabled);
        bool down=pressed==last();
        unsigned ink=enabled?white:dim;
        unsigned bg=style==2?gold:style==3?0xc94c47:style==1?0x473b30:style==4?fieldBg:0;
        if(style==1)ink=gold;
        if(style==2)ink=0x261d12;
        if(!enabled){bg=style==2?0x3d3e42:0;ink=dim;}
        if(enabled&&heat()>0){
            if(cmd==Close){bg=mix(dark,0xc42b38,heat());ink=white;}
            else if(cmd==Delete||cmd==Clear){bg=mix(panel,0x573335,heat());ink=danger;}
            else bg=mix(bg?bg:(cmd<=Close||cmd==Sidebar?dark:panel),
                        style==2?0xffcd85:style==3?0xe15c53:style==1?0x584634:0x414246,heat());
            if(down)bg=mix(bg,0x08090a,.17f);
        }
        if(cmd==Sidebar&&sideStart)bg=mix(side?dark:fieldBg,bg?bg:dark,amount(sideStart,140));
        if(bg)fill(b,bg,style==2||style==3?8:6);
        if(cmd==Pin)pin(b,ui()["pin"]);
        else if(cmd==Mode||cmd==Unit){
            text({b.x+10,b.y,b.w-36,b.h},title,ink);
            icon({b.x+b.w-29,b.y,24,b.h},Icon::Chevron,enabled?muted:dim,16);
        }else labelIcon(b,symbol,title,ink,font,cmd<=Close||cmd==Play?20:17);
    }
    void scroll(Box b,int size,int line,int& offset,int cmd){
        int cap=capacity(b,line);
        offset=clamp(offset,0,max(0,size-cap));
        if(size<=cap)return;
        int ht=max(20,b.h*cap/size);
        Box handle{b.x+b.w-5,b.y+(b.h-ht)*offset/(size-cap),4,ht};
        fill(handle,hit({handle.x-3,b.y,9,b.h},cmd)?gold:0x68696d,2);
    }
    void surface(int id,Box b){
        fill(b,fieldBg,6);
        if(GetFocus()==input[id]){
            frame(b,0x57585b,6);
            fill({b.x+4,b.y+b.h-2,b.w-8,2},gold,1);
        }
    }
    void config(){
        int width=listBox.x-34;
        fill({14,88,width,H-156},panel,10);
        int y=-configTop;
        rt->PushAxisAlignedClip(Box{14,89,width,H-158}.rect(),D2D1_ANTIALIAS_MODE_ALIASED);
        auto heading=[&](int cy,Icon sym,const wchar_t* title){
            icon({29,cy+y,20,28},sym,gold,19);
            text({56,cy+y,width-60,28},title,white,1);
        };
        auto line=[&](int cy){fill({30,cy+y,width-32,1},0x3a3b3e,0);};
        heading(105,Icon::Timer,group?L"事件组间隔":L"轮间隔");
        int step=(width-20)/4;
        for(int i=0;i<4;i++){
            surface(Hrs+i,{30+i*step,147+y,step-8,32});
            text({30+i*step,180+y,step-8,24},array{L"时",L"分",L"秒",L"毫秒"}[i],muted,2,true);
        }
        for(int i=0;i<3;i++){
            int cy=210+y+i*40;
            text({30,cy,76,32},array{L"随机偏差",L"倍速",L"倒计时"}[i],white);
            surface(Jitter+i,{105,cy,width-108,32});
            if(i==1){
                Box b{width-34,cy,31,32};
                if(hit(b,Speeds,0,state==Idle))fill(b,0x46474a);
                icon(b,Icon::Chevron,muted,16);
            }else text({width-37,cy,32,32},i?L"秒":L"ms",muted,2,true);
        }
        line(340);heading(353,Icon::Clock,L"持续时间");
        auto& mode=run()["mode"];
        button({30,390+y,width-32,32},Mode,Icon::Chevron,mode=="manual"?L"手动停止":mode=="count"?L"按完整轮数":L"按实际时长",state==Idle,4);
        if(mode=="count"){
            surface(Count,{30,430+y,width-32,32});
            text({width-35,430+y,32,32},L"轮",muted,2,true);
        }
        if(mode=="time"){
            surface(Duration,{30,430+y,width-112,32});
            button({width-74,430+y,72,32},Unit,Icon::Chevron,str(run()["unit"]),state==Idle,4);
        }
        if(!group){
            line(480);heading(494,Icon::Sliders,L"捕获设置");
            for(int j=0;j<4;j++){
                bool on=store.settings["capture"][array{"buttons","wheel","keyboard","move"}[j]];
                int cy=533+y+j*36;
                bool hot=hit({28,cy-6,width-28,32},Capture,j,state==Idle);
                check({31,cy+2,16,16},on,hot,j==checkIndex?amount(checkStart,140):1);
                text({58,cy-5,width-51,30},array{L"鼠标按键",L"滚轮",L"键盘",L"鼠标移动与拖动轨迹"}[j],state==Idle?white:muted);
            }
        }
        rt->PopAxisAlignedClip();
        if(configMax)fill({width+7,92+(H-195)*configTop/configMax,4,32},0x646569,2);
        hit({width+14,88,10,H-156},SplitA);
    }
    void drawList(){
        auto [x,y,w,height]=listBox;
        bool idle=state==Idle;
        fill({x-10,88,w+20,H-156},panel,10);
        surface(Search,{x+2,100,w-42,32});
        icon({x+6,100,24,32},Icon::Search,muted,17);
        button({x+w-34,100,34,32},New,Icon::Plus,L"",idle,4);
        int cap=capacity(listBox,58);
        listTop=clamp(listTop,0,max(0,int(visible.size())-cap));
        for(int n=listTop;n<min(int(visible.size()),listTop+cap);n++){
            int i=visible[n],cy=y+58*(n-listTop);
            auto& e=items()[i];Box b{x,cy,w-(cap<int(visible.size())?9:0),54};
            hit(b,Select,i,idle);
            bool active=e["id"]==uid;
            if(active||heat())fill(b,mix(active?selectedBg:panel,active?0x514335:0x35363a,heat()),7);
            if(active)fill({x,cy+10,3,34},gold,2);
            auto id=L"#"+to_wstring(e["id"].get<Id>());
            int width=min(b.w/2,8*int(id.size())+4);
            text({x+13,cy+4,b.w-width-28,25},str(e["name"]),active?gold:white,4);
            text({x+b.w-width-7,cy+4,width,25},id,active?gold:muted,3,true);
            text({x+13,cy+28,b.w-18,21},estimates[i],estimates[i].find(L"未知")!=wstring::npos?danger:muted,2);
        }
        if(visible.empty()){
            icon({x,y+height/2-42,w,36},group?Icon::Group:Icon::List,dim,28);
            text({x,y+height/2,w,30},items().empty()?L"点击加号新建":L"无匹配项",muted,0,true);
        }
        scroll(listBox,int(visible.size()),58,listTop,ScrollA);
        fill({x+3,H-119,w-6,1},0x3a3b3e,0);
        int bw=(w-68)/2;
        button({x,H-112,bw,34},Copy,Icon::Copy,L"复制",idle&&uid);
        button({x+bw,H-112,bw,34},Delete,Icon::Trash,L"删除",idle&&uid);
        button({x+w-66,H-112,32,34},Up,Icon::Up,L"",idle&&uid&&index(uid)>0);
        button({x+w-33,H-112,32,34},Down,Icon::Down,L"",idle&&uid&&index(uid)+1<int(items().size()));
        hit({x+w+10,88,10,H-156},SplitB);
    }
    void rowText(Box b,Span s){
        auto& a=rows()[s.start];
        auto type=a["type"].get<string>();
        if(s.wheel>=0){
            const auto& sample=rows()[s.wheel];
            auto horizontal=sample.value("horizontal",false);
            icon({b.x,b.y,23,b.h},s.delta>0?Icon::Up:Icon::Down,gold,18,horizontal?90.f:0.f);
            b.x+=32;b.w-=32;
            auto count=to_wstring(abs(double(s.delta))/WHEEL_DELTA);
            while(count.back()==L'0')count.pop_back();
            if(count.back()==L'.')count.pop_back();
            count+=L" 格";
            auto pos=to_wstring(sample["x"].get<int>())+L", "+to_wstring(sample["y"].get<int>());
            auto time=num(s.elapsed/1000.)+L" ms";
            int cw=int(count.size())*8+22,tw=int(time.size())*8+14;
            int title=b.w>=310||s.value.size()>4?138:86;
            if(b.w>=310)cw=max(cw,76);
            if(b.w<title+cw+tw)tw=0;
            int gap=min(title,max(20,b.w-cw-tw));
            text({b.x,b.y,gap,b.h},s.value,white);
            text({b.x+gap,b.y,cw,b.h},count,white);
            if(b.w-gap-cw-tw>72)text({b.x+gap+cw,b.y,b.w-gap-cw-tw,b.h},pos,muted,3);
            if(tw){
                fonts[2]->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                rt->DrawText(time.data(),UINT(time.size()),fonts[2],b.rect(),color(muted));
            }
            return;
        }
        Icon sym=type=="pause"||type=="wait"?Icon::Clock:group?Icon::Event:a.contains("vk")?Icon::Keyboard:
            type=="move"?Icon::Move:Icon::Mouse;
        bool wait=type=="wait"||type=="pause";
        icon({b.x,b.y,23,b.h},sym,wait?muted:gold,17);
        b.x+=32;b.w-=32;
        auto right=[&](wstring v,int length,unsigned ink=muted,int font=3){
            fonts[font]->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
            rt->DrawText(v.data(),UINT(v.size()),fonts[font],Box{b.x+b.w-length,b.y,length,b.h}.rect(),color(ink),D2D1_DRAW_TEXT_OPTIONS_CLIP);
        };
        if(group&&type=="event"){
            auto id=a["event_id"].get<Id>();auto it=eventMap.find(id);
            bool missing=it==eventMap.end();
            text({b.x,b.y,b.w-90,b.h},missing?L"事件不存在":str(store.lib["events"][it->second]["name"]),missing?danger:white);
            right(L"#"+to_wstring(id),88,missing?danger:muted);return;
        }
        if(wait){
            text(b,group?L"暂停":L"等待",muted);
            right(group?to_wstring(a["duration_ms"].get<Id>())+L" ms":num(a["duration_us"].get<double>()/1000)+L" ms",b.w-48);return;
        }
        if(!s.value.empty()){
            int gap=clamp(b.w/3,78,130);
            text({b.x,b.y,gap-3,b.h},s.kind=="text"?L"连续输入":s.kind=="chord"?L"组合键":s.kind=="long"?L"长按":L"按键",white);
            wstring timing=num(s.elapsed/1000.)+L" ms";
            int tw=int(timing.size())*8+6;
            if(s.kind=="text"){
                if(b.w-gap-tw>170){timing=L"美式键位    "+timing;tw+=76;}
                else{timing=L"美式键位";tw=62;}
            }
            if(b.w-gap-tw<90&&s.kind!="text")tw=0;
            text({b.x+gap,b.y,b.w-gap-tw-4,b.h},s.value,white);
            if(tw)right(timing,tw,muted,2);
            return;
        }
        wstring detail=describe(rows(),s);
        auto p=detail.find(L'　');
        wstring title=detail.substr(0,p);
        int gap=clamp(b.w/3,78,130);
        if(s.kind=="endpoints")title=b.w<370?title.substr(0,title.find(L'（')):title;
        if(type=="wheel")title=a.value("horizontal",false)?L"水平滚轮":L"垂直滚轮";
        text({b.x,b.y,gap-4,b.h},title,white);
        if(p==wstring::npos)return;
        wstring values=detail.substr(p+1);
        if(a.contains("x")){
            auto xy=[&](const J& r){return to_wstring(r["x"].get<int>())+(b.w<360?L",":L", ")+to_wstring(r["y"].get<int>());};
            bool drag=s.kind=="move"||s.kind=="drag"||s.kind=="endpoints";
            auto coords=xy(a);
            if(drag)coords+=(b.w<360?L" / ":L"  /  ")+xy(rows()[s.end-1]);
            wstring timing;
            if(s.end-s.start>1){
                double ms=0;
                for(int k=s.start;k<s.end;k++)if(rows()[k]["type"]=="wait")ms+=rows()[k]["duration_us"].get<double>()/1000;
                timing=num(ms)+L" ms";
            }
            if(type=="wheel")timing=to_wstring(a["delta"].get<int>());
            int tw=timing.empty()?0:min(int(timing.size())*8+8,max(48,(b.w-gap)/2));
            if(int(coords.size())*8>b.w-gap-tw&&drag){
                text({b.x+gap,b.y,b.w-gap-tw,16},xy(a),muted,2);
                text({b.x+gap,b.y+16,b.w-gap-tw,16},xy(rows()[s.end-1]),muted,2);
            }else text({b.x+gap,b.y,b.w-gap-tw,b.h},coords,muted,3);
            if(tw)right(timing,tw,white);
        }else{
            replace(values.begin(),values.end(),L'　',L' ');
            text({b.x+gap,b.y,b.w-gap,b.h},values,muted,2);
        }
    }
    void drawTable(){
        auto [x,y,w,height]=tableBox;
        bool idle=state==Idle;int n=count();
        fill({x-12,88,w+24,H-156},panel,10);
        if(group){
            button({x,100,w/2-4,32},AddEvent,Icon::Plus,L"添加事件",idle,1);
            button({x+w/2+4,100,w/2-4,32},Pause,Icon::Pause,L"插入暂停",idle,4);
        }else{
            int width=w<470?88:105;
            button({x,100,w-width*2-16,32},Record,state==Recording?Icon::Stop:Icon::Record,state==Recording?L"停止录制":L"开始录制",state!=Playing,state==Recording?3:1);
            button({x+w-width*2-8,100,width,32},Redo,Icon::NewRecord,L"重新录制",idle&&n,4);
            button({x+w-width,100,width,32},Append,Icon::Append,L"追加录制",idle&&n,4);
        }
        text({x+3,140,78,32},group?L"事件组名称":L"事件名称",muted);
        surface(Name,{x+81,140,w-157,32});
        button({x+w-70,140,70,32},Save,Icon::Save,L"保存",idle&&(uid||dirty||draft["name"]!=""),dirty?1:4);
        int edge=x+w;
        auto tool=[&](int cmd,Icon sym,wstring name,int width,bool on){
            edge-=width;button({edge,180,width,32},cmd,sym,name,idle&&on);edge-=2;
        };
        bool narrow=w<530;
        tool(Clear,Icon::Clear,narrow?L"":L"清空",narrow?34:62,n);
        tool(Later,Icon::Down,L"",32,sel>=0&&sel<n-1);
        tool(Earlier,Icon::Up,L"",32,sel>0);
        tool(Edit,Icon::Edit,L"编辑",62,sel>=0);
        tool(group?Clone:Add,group?Icon::Copy:Icon::Plus,group?L"复制":L"添加",62,group?sel>=0:true);
        if(!group)tool(Full,compressed()?Icon::Expand:Icon::Collapse,compressed()?L"完整":L"简化",62,true);
        if(!group&&w>=506)tool(Clone,Icon::Copy,L"",32,sel>=0);
        text({x+3,179,group?38:54,34},group?L"步骤":L"动作项",white,1);
        int start=x+(group?47:61);
        auto countLabel=to_wstring(n);
        if(compressed()&&edge-start<85)countLabel+=L"/"+to_wstring(rows().size());
        else if(compressed())countLabel+=edge-start>115?L" 行 · "+to_wstring(rows().size())+L" 个动作":L" 行 / "+to_wstring(rows().size())+L" 项";
        text({start,180,edge-start,32},countLabel,muted,2);
        fill(tableBox,listBg,7);
        if(!n){
            bool recording=state==Recording;
            icon({x,y+height/2-48,w,38},recording?Icon::Record:group?Icon::Group:Icon::Mouse,recording?danger:dim,32);
            text({x,y+height/2,w,34},recording?L"正在录制，等待键鼠输入":group?L"添加已保存的事件，或插入暂停":L"开始录制，或手动添加第一个动作",muted,0,true);
        }
        int cap=capacity(tableBox,34);
        top=clamp(top,0,max(0,n-cap));
        for(int i=top;i<min(n,top+cap);i++){
            int cy=y+34*(i-top);
            Span s=span(i);auto& a=rows()[s.start];
            Box b{x+1,cy,w-8,33};hit(b,Row,i,idle);
            if(sel==i||heat())fill(b,mix(sel==i?selectedBg:listBg,sel==i?0x514335:0x303135,heat()),5);
            text({x+2,cy,40,33},to_wstring(i+1),sel==i?gold:dim,3,true);
            rowText({x+42,cy,w-121,33},s);
            auto toolIcon=[&](int cmd,int pos,Icon glyph){
                Box q{pos,cy+2,29,29};hit(q,cmd,i,idle);
                if(heat())fill(q,mix(0x353639,cmd==Remove?0x573335:0x454649,heat()),5);
                icon(q,glyph,!idle?dim:heat()?(cmd==Remove?danger:white):muted,16);
            };
            if(!group&&(a.contains("x")||s.wheel>=0))toolIcon(Locate,x+w-70,Icon::Target);
            toolIcon(Remove,x+w-39,Icon::Trash);
        }
        scroll(tableBox,n,34,top,ScrollB);
    }
    void paint(HDC dc,RECT rc){
        if(!started||IsIconic(h)||!rc.right||!rc.bottom)return;
        if(!rt){device();mark("device_logo");}
        verify(rt->BindDC(dc,&rc));rt->SetDpi(float(dpi),float(dpi));
        frameTime=nowMs();
        bool header=rc.bottom<=px(85)&&!hits.empty();
        vector<Hit> previous;
        if(header)previous.swap(hits);
        rt->BeginDraw();rt->Clear(D2D1::ColorF(dark));hits.clear();
        loadLogo(px(25));
        if(logo){
            float unit=96.f/dpi;
            int lx=px(16),ly=px(11);
            rt->DrawBitmap(logo,D2D1::RectF(lx*unit,ly*unit,(lx+logoPixels)*unit,(ly+logoPixels)*unit));
        }
        text({52,3,111,39},L"MacroTool",white,1);
        bool live=state!=Idle;
        fill({159,12,1,22},0x414246,0);
        unsigned accent=state==Recording?danger:state==Playing||state==Clicking||(!clickPage&&dirty)?gold:0x87ceaa;
        rt->FillEllipse(D2D1::Ellipse({178,23},3.3f,3.3f),color(accent));
        text({190,4,W-390,38},status,live?accent:muted);
        button({W-170,6,38,34},Settings,Icon::Settings,L"",state==Idle);
        button({W-128,6,38,34},Pin,Icon::Settings,L"");
        button({W-86,6,38,34},Minimize,Icon::Min,L"");
        button({W-44,6,38,34},Close,Icon::Close,L"");
        for(int k:{0,1,2}){
            Box b{14+k*116,46,110,34};hit(b,k==2?ClickTab:k?Groups:Events,0,!live);
            if(heat())fill(b,mix(dark,panel,heat()),6);
            labelIcon(b,k==2?Icon::Mouse:k?Icon::Group:Icon::List,k==2?L"连点器":k?L"事件组":L"事件列表",k==pageIndex()?white:muted,4);
        }
        float remaining=1-amount(slideStart,175);
        slidePosition=float(pageIndex())+(slideFrom-float(pageIndex()))*remaining*remaining;
        float line=28+116*slidePosition;
        rt->FillRoundedRectangle(D2D1::RoundedRect({line,79,line+82,82},1.5f,1.5f),color(gold));
        if(!clickPage)button({W-124,46,110,34},Sidebar,Icon::Sliders,L"运行配置",true,side?4:0);
        if(header)hits.swap(previous);
        else if(clickPage)drawClick();
        else{
            if(side)config();
            drawList();drawTable();
            button({14,H-56,W-28,44},Play,state==Playing?Icon::Stop:Icon::Play,state==Playing?(status.find(L"倒计时")!=wstring::npos?L"取消倒计时":L"停止执行"):(group?L"执行事件组":L"执行所选事件"),state!=Recording&&count(),state==Playing?3:2,1);
        }
        if(byKey&&GetFocus()==keyTarget){
            focus=-1;
            for(int j=0;j<int(hits.size());j++){
                auto v=hits[j];
                if(v.cmd==focusCommand&&v.index==focusItem&&v.enabled&&v.rect.h>0){
                    focus=j;frame(v.rect,white,5);break;
                }
            }
        }
        if(FAILED(rt->EndDraw())){reset();refresh();}
        if(!painted){painted=true;mark("paint");
#ifdef MEASURE
            ofstream f(store.root()/L"startup.txt");for(auto& [k,t]:marks)f<<k<<" "<<t<<"\n";
#endif
        }
    }


    // Virtual controls use one native focus target. Its MSAA name follows
    // the focused command; edits retain their normal Win32 focus and IME.
    HWND keyTarget{};
    int focusCommand=0,focusItem=0;
    wstring keyLabel(int cmd,int index){
        if(cmd==ClickTab)return L"连点器";
        if(cmd>=ClickStart&&cmd<90)return clickLabel(cmd,index);
        static const wchar_t* names[]={L"",L"设置",L"置顶",L"最小化",L"关闭",L"事件列表",L"事件组",L"运行配置",
            L"新建",L"复制",L"删除",L"上移",L"下移",L"开始录制",L"重新录制",L"追加录制",L"添加事件",L"插入暂停",
            L"保存",L"切换简化视图",L"添加动作",L"编辑",L"复制所选项 (Ctrl+D)",L"前移",L"后移",L"清空",L"执行",
            L"持续方式",L"时长单位",L"选择倍速"};
        if(cmd==Capture){
            auto v=store.settings["capture"][array{"buttons","wheel","keyboard","move"}[index]];
            return wstring(array{L"鼠标按键",L"滚轮",L"键盘",L"移动轨迹"}[index])+(v==true?L" 已勾选":L" 未勾选");
        }
        if(cmd==Select)return str(items()[index]["name"]);
        if(cmd==Row)return group?L"步骤 "+to_wstring(index+1):describe(rows(),span(index));
        if(cmd==Locate)return L"定位预览";
        if(cmd==Remove)return group?L"删除步骤":L"删除动作";
        if(cmd==Pin&&ui()["pin"]==true)return L"取消置顶";
        if(cmd==Play&&state==Playing)return L"停止执行";
        if(cmd==Record&&state==Recording)return L"停止录制";
        return names[cmd];
    }
    void keyFocus(int k){
        focus=k;byKey=true;
        auto v=hits[k];focusCommand=v.cmd;focusItem=v.index;
        SetWindowTextW(keyTarget,keyLabel(v.cmd,v.index).c_str());
        SetFocus(keyTarget);
        NotifyWinEvent(EVENT_OBJECT_NAMECHANGE,keyTarget,OBJID_CLIENT,CHILDID_SELF);
        refresh();
    }
    void tab(bool backwards){
        if(clickPage){clickTab(backwards);return;}
        UpdateWindow(h);
        vector<int> order;
        // Negative entries are native edit fields.
        auto field=[&](int n){if(IsWindowEnabled(input[n])&&IsWindowVisible(input[n]))order.push_back(-1-n);};
        for(int i=0;i<int(hits.size());i++){
            auto v=hits[i];
            if(v.cmd==Speeds)for(int n=Hrs;n<=Speed;n++)field(n);
            if(v.cmd==Mode){
                field(Delay);
            }
            if(v.cmd==New){field(Count);field(Duration);field(Search);}
            if(v.cmd==Save)field(Name);
            if(v.enabled&&v.cmd<SplitA&&v.rect.h>0)order.push_back(i);
        }
        if(order.empty())return;
        int current=GetFocus()==keyTarget?focus:INT_MIN;
        for(int i=0;i<Fields;i++)if(GetFocus()==input[i])current=-1-i;
        int n=int(order.size()),pos=int(find(order.begin(),order.end(),current)-order.begin());
        int next=order[(pos+n+(backwards?-1:1)-(pos==n&&!backwards))%n];
        if(next<0){byKey=false;SetFocus(input[-1-next]);}
        else keyFocus(next);
    }
    bool keyboard(WPARAM key){
        if(clickKey(key))return true;
        if(GetFocus()!=keyTarget||!byKey)return false;
        if(key==VK_ESCAPE){byKey=false;SetFocus(h);return true;}
        if(focus<0||focus>=int(hits.size()))return false;
        auto v=hits[focus];
        if(!v.enabled||v.cmd!=focusCommand||v.index!=focusItem)return false;
        if(v.cmd==Row&&key=='D'&&(GetKeyState(VK_CONTROL)&0x8000)){
            action(Row,v.index);action(Clone);return true;
        }
        if(key==VK_RETURN||key==VK_SPACE){
            action(v.cmd,v.index);
            if(v.cmd==Capture)keyFocus(focus);
            return true;
        }
        if((key==VK_UP||key==VK_DOWN)&&(v.cmd==Mode||v.cmd==Speeds||v.cmd==Unit)){
            action(v.cmd);return true;
        }
        if(key==VK_UP||key==VK_DOWN){
            int step=key==VK_UP?-1:1;
            if(v.cmd==Row||v.cmd==Select){
                int targetIndex=v.cmd==Row?v.index+step:int(find(visible.begin(),visible.end(),v.index)-visible.begin())+step;
                if(targetIndex<0||targetIndex>=(v.cmd==Row?count():int(visible.size())))return true;
                int id=v.cmd==Row?targetIndex:visible[targetIndex];
                if(v.cmd==Row){action(Row,id);reveal();}
                else{listTop=clamp(listTop,max(0,targetIndex-capacity(listBox,58)+1),targetIndex);refresh();}
                UpdateWindow(h);
                for(int j=0;j<int(hits.size());j++)if(hits[j].cmd==v.cmd&&hits[j].index==id){keyFocus(j);break;}
                return true;
            }
        }
        return false;
    }

    int target(int x,int y){
        for(int i=int(hits.size())-1;i>=0;--i)if(hits[i].rect.inside(x,y))return i;
        return -1;
    }
    void pointer(UINT msg,int x,int y){
        // A previous edit can still have a pending paint when the next click arrives.
        if(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK)UpdateWindow(h);
        int t=target(x,y);
        if(msg==WM_MOUSEMOVE){
            if(drag==SplitA||drag==SplitB){
                if(drag==SplitA)left=x-19;else middle=x-listBox.x+5;
                layout();defer();return;
            }
            if(drag==ScrollA||drag==ScrollB){
                bool a=drag==ScrollA;auto b=a?listBox:tableBox;
                int n=a?int(visible.size()):count(),cap=capacity(b,a?58:34);
                clearHover();(a?listTop:top)=clamp(MulDiv(y-b.y,n,b.h),0,max(0,n-cap));refresh();return;
            }
            if(hover!=t){
                over(t);
                TRACKMOUSEEVENT tr{sizeof(tr),TME_LEAVE,h};TrackMouseEvent(&tr);

            }
            return;
        }
        if(msg==WM_LBUTTONUP){
            int prev=exchange(pressed,-1);int old=exchange(drag,-1);
            if(GetCapture()==h)ReleaseCapture();
            if(prev>=0&&prev<int(hits.size()))invalidate(hits[prev].rect);
            if(t<0||!hits[t].enabled)return;
            auto v=hits[t];
            if(old==Row&&v.cmd==Row&&group&&v.index!=sel){shift(sel,v.index);return;}
            if(t==prev&&v.cmd!=Row)action(v.cmd,v.index);
            return;
        }
        if(t<0||!hits[t].enabled)return;
        byKey=false;focus=-1;SetFocus(h);auto v=hits[t];
        if(msg==WM_LBUTTONDBLCLK&&v.cmd==Row){action(Edit);return;}
        pressed=t;drag=v.cmd;SetCapture(h);invalidate(v.rect);
        if(v.cmd==Row)action(Row,v.index);
        if(v.cmd==ScrollA||v.cmd==ScrollB)pointer(WM_MOUSEMOVE,x,y);
    }
    LRESULT handle(UINT m,WPARAM w,LPARAM l){
        if(m>=WM_MOUSEFIRST&&m<=WM_MOUSELAST&&GetMessageExtraInfo()==0x4D54494E)return 0;
        if(m==taskbar&&inTray){if(!Shell_NotifyIconW(NIM_ADD,&ni))restore();return 0;}
        switch(m){
        case WM_SETTINGCHANGE:{
            if(started)updateIcons();
            BOOL enabled=FALSE;SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0);animations=enabled;stopMotion();break;
        }
        case WM_NCCALCSIZE:return 0;
        case WM_NCACTIVATE:return TRUE;
        case WM_ERASEBKGND:return 1;
        case WM_NCHITTEST:{
            POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(h,&p);
            int x=dip(p.x),y=dip(p.y);
            if(y<6)return x<14?HTTOPLEFT:x>=W-14?HTTOPRIGHT:HTTOP;
            if(y>=H-6)return x<14?HTBOTTOMLEFT:x>=W-14?HTBOTTOMRIGHT:HTBOTTOM;
            if(x<6)return y<14?HTTOPLEFT:y>=H-14?HTBOTTOMLEFT:HTLEFT;
            if(x>=W-6)return y<14?HTTOPRIGHT:y>=H-14?HTBOTTOMRIGHT:HTRIGHT;
            return y<44&&x<W-200?HTCAPTION:HTCLIENT;
        }
        case WM_GETMINMAXINFO:{
            auto work=Geometry::work(started?MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST):normal.monitor());
            ((MINMAXINFO*)l)->ptMinTrackSize={min<LONG>(px(903),work.right-work.left),min<LONG>(px(460),work.bottom-work.top)};return 0;
        }
        case WM_NCLBUTTONDBLCLK:return 0;
        case WM_SYSCOMMAND:if((w&0xfff0)==SC_MAXIMIZE)return 0;break;
        case WM_DPICHANGED:{
            dpi=HIWORD(w);auto r=(RECT*)l;
            if(!started||positioning)return 0;
            stopMotion();setFont();updateIcons();
            place(*r); // suggested rectangle is already scaled to the destination
            layout();rememberNormal();defer();return 0;
        }
        case WM_DISPLAYCHANGE:
            if(started)updateIcons();
            if(started&&!IsIconic(h)&&!inTray)place(normal.fit(Geometry::work(normal.monitor()),dpi));
            return 0;
        case WM_SIZE:
            if(!programSize&&w!=SIZE_MINIMIZED)autoMin=false;
            if(w!=SIZE_MINIMIZED){layout();rememberNormal();}else stopMotion();
            defer();return 0;
        case WM_MOVE:rememberNormal();defer();return 0;
        case WM_PAINT:case WM_PRINTCLIENT:{
            PAINTSTRUCT ps{};RECT rc;GetClientRect(h,&rc);
            HDC dc=m==WM_PAINT?BeginPaint(h,&ps):(HDC)w;
            if(m==WM_PAINT&&ps.rcPaint.bottom<=px(85)&&!hits.empty()){
                rc.bottom=px(85);
                if(ps.rcPaint.right<=px(370))rc.right=px(370);
            }
            try{if(m!=WM_PAINT||!paintClickPart(dc,ps.rcPaint))paint(dc,rc);}catch(...){if(m==WM_PAINT)EndPaint(h,&ps);throw;}
            if(m==WM_PAINT)EndPaint(h,&ps);return 0;
        }
        case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:{
            HDC dc=(HDC)w;SetBkColor(dc,RGB(53,54,57));SetTextColor(dc,RGB(238,238,238));return (LRESULT)editBrush;
        }
        case WM_COMMAND:
            if(LOWORD(w)!=2000&&(HIWORD(w)==EN_SETFOCUS||HIWORD(w)==EN_KILLFOCUS)){
                editing=HIWORD(w)==EN_SETFOCUS;
                if(started&&state==Idle&&boundClick.vk&&!boundClick.mouse()&&!boundClick.mods)enableTrigger();
            }
            if(LOWORD(w)>=clickEditId){clickChanged(LOWORD(w),HIWORD(w));return 0;}
            if((HWND)l==keyTarget&&HIWORD(w)==BN_CLICKED){keyboard(VK_SPACE);return 0;}
            if(HIWORD(w)==EN_SETFOCUS||HIWORD(w)==EN_KILLFOCUS){refresh();InvalidateRect((HWND)l,nullptr,TRUE);}
            if(started&&!loading&&state==Idle&&HIWORD(w)==EN_CHANGE){
                int id=LOWORD(w)-1000;
                if(id==Search)filter();
                else if(id==Name){draft["name"]=utf8(readText(input[id]));dirty=true;status=L"未保存";refresh();}
                else if(id>0&&id<Fields)changed();
            }return 0;
        case WM_ACTIVATE:if(LOWORD(w)==WA_INACTIVE){endCapture();stopMotion();}break;
        case WM_SHOWWINDOW:if(!w)stopMotion();break;
        case WM_MOUSELEAVE:over(-1);return 0;
        case WM_SETFOCUS:case WM_KILLFOCUS:refresh();break;
        case WM_CANCELMODE:case WM_CAPTURECHANGED:pressed=drag=-1;clearHover();refresh();return 0;
        case WM_MOUSEMOVE:case WM_LBUTTONDBLCLK:case WM_LBUTTONDOWN:case WM_LBUTTONUP:
            pointer(m,dip(GET_X_LPARAM(l)),dip(GET_Y_LPARAM(l)));return 0;
        case WM_MOUSEWHEEL:{
            if(clickPage)return 0;
            clearHover();
            POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(h,&p);
            int x=dip(p.x),n=GET_WHEEL_DELTA_WPARAM(w)>0?-3:3;
            if(x<listBox.x&&side){configTop+=n*24;layout();}
            else {if(x<tableBox.x)listTop+=n;else top+=n;refresh();}
            return 0;
        }
        case WM_KEYDOWN:
            if(clickPage)return 0;
            if(side&&(w==VK_NEXT||w==VK_PRIOR)){configTop+=(w==VK_NEXT?1:-1)*(H-200);layout();return 0;}
            if(state==Idle&&sel>=0){
                if(w=='D'&&(GetKeyState(VK_CONTROL)&0x8000)&&!(l&(1LL<<30)))action(Clone);
                if(w==VK_DELETE&&!(l&(1LL<<30)))action(Remove,sel);
                if(w==VK_RETURN)action(Edit);
                if(w==VK_UP||w==VK_DOWN){sel=clamp(sel+(w==VK_UP?-1:1),0,count()-1);rawSel=span(sel).start;reveal();}
            }return 0;
        case ClickDone:
            if(state==Clicking&&w==clicker.runId&&!clicker.snapshot().running)stopClick(false);
            return 0;
        case ClickEdge:
            if(!boundClick.vk||modal||exiting||listening||!trigger.requested(w))return 0;
            // A release can cancel the worker before its completion reaches the UI.
            if(state==Clicking)stopClick(false);
            if(state==Idle&&trigger.requested(w))clickAction(ClickStart,0,w);
            return 0;
        case WM_HOTKEY:if(!listening&&!modal&&state==Idle&&(w==1||w==2))action(engine.hotkey(w)?Record:Play,0,true);return 0;
        case WM_APP+41:if(state==Recording)stop();return 0;
        case WM_APP+42:if(!modal)stop();return 0;
        case WM_TIMER:
            if(w==1)tick();
            if(w==2)persist();if(w==3)animate();if(w==4)clickFlush();return 0;
        case RestoreMsg:restore();return 0;
        case TrayMsg:
            if(l==WM_LBUTTONDBLCLK)restore();
            if(l==WM_RBUTTONUP){
                int c=state==Clicking?menu({L"显示主窗口",L"退出程序",L"停止连点"}):state==Recording?menu({L"显示主窗口",L"退出程序",L"停止录制"}):menu({L"显示主窗口",L"退出程序"});
                if(c==3)stop();
                if(c==1)restore();if(c==2)close(true);
            }return 0;
        case WM_CLOSE:close(false);return 0;
        case WM_DESTROY:KillTimer(h,3);PostQuitMessage(0);return 0;
        }
        return DefWindowProcW(h,m,w,l);
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
        App* a=(App*)GetWindowLongPtrW(h,GWLP_USERDATA);
        if(m==WM_NCCREATE){
            a=(App*)((CREATESTRUCT*)l)->lpCreateParams;a->h=h;
            SetWindowLongPtrW(h,GWLP_USERDATA,(LONG_PTR)a);
        }
        if(a)try{return a->handle(m,w,l);}catch(exception& ex){a->warn(wide(ex.what()));return 0;}
        return DefWindowProcW(h,m,w,l);
    }
    int runApp(Instance& instance,const Restart& restart){
        if(!openData())return 0;mark("load");
        auto& pref=ui();
        if(pref["library_id"]!=store.lib["library_id"]){
            pref["library_id"]=store.lib["library_id"];pref["events"]=pref["chains"]=nullptr;
        }
        if(pref.contains("widths")){left=pref["widths"][0];middle=pref["widths"][1];}
        init();mark("graphics");
        WNDCLASSW wc{};wc.hInstance=inst;wc.style=CS_DBLCLKS;wc.lpfnWndProc=proc;
        wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hIcon=LoadIcon(inst,MAKEINTRESOURCE(101));wc.lpszClassName=ClassName;
        RegisterClassW(&wc);wc.lpfnWndProc=barProc;wc.lpszClassName=L"MacroTool.Bar";RegisterClassW(&wc);
        bool defaults=!pref.contains("geometry");
        if(!defaults){
            auto& g=pref["geometry"];
            normal={g[0],g[1],g[2],g[3]};
        }
        if(restart.tab>=0){defaults=false;normal=Geometry::capture(restart.rect,screenDpi(MonitorFromRect(&restart.rect,MONITOR_DEFAULTTONEAREST)));}
        auto monitor=normal.monitor();
        auto work=Geometry::work(monitor);
        dpi=screenDpi(monitor);
        auto target=normal.fit(work,dpi,defaults);
        h=CreateWindowExW(WS_EX_APPWINDOW,ClassName,L"MacroTool",WS_OVERLAPPED|WS_CAPTION|WS_THICKFRAME|WS_MINIMIZEBOX|WS_SYSMENU|WS_CLIPCHILDREN,
            target.left,target.top,target.right-target.left,target.bottom-target.top,nullptr,nullptr,inst,this);
        if(!h)throw runtime_error("无法创建主窗口");
        dpi=GetDpiForWindow(h);
        target=normal.fit(work,dpi,defaults);
        place(target);
        normal=Geometry::capture(target,dpi);
#ifdef MEASURE
        wchar_t value[8]{};
        if(GetEnvironmentVariableW(L"MT_TEST_DPI",value,8)){
            int target=_wtoi(value);
            if(target==96||target==120||target==144||target==192){
                dpi=target;
                SetWindowPos(h,nullptr,0,0,px(1198),px(780),SWP_NOACTIVATE|SWP_NOZORDER);
            }
        }
#endif
        BOOL enabled=FALSE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0);animations=enabled;
        BOOL yes=TRUE;DwmSetWindowAttribute(h,20,&yes,sizeof(yes));
        controls();click=store.click;clickInit();
        ni.hWnd=h;ni.uID=1;ni.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;ni.uCallbackMessage=TrayMsg;ni.hIcon=wc.hIcon;updateIcons();
        trayText();engine.init(h);auto issues=engine.bind(store.settings["hotkeys"]);
        started=true;switchPage(restart.tab==1||(restart.tab!=0&&pref["page"]=="chains"));if(restart.tab==2)showClick(true);setPin(pref["pin"]);instance.listen(h);
        mark("controls");ShowWindow(h,SW_SHOW);UpdateWindow(h);
        if(restart.tab>=0)SetForegroundWindow(h);
        initTrigger();clickReset();layout();
        if(!issues.empty()||!store.warnings.empty())warn(issues+store.warnings);
        MSG msg;
        while(GetMessageW(&msg,nullptr,0,0)>0){
            if(captureTrigger(msg))continue;
            if(state==Clicking&&msg.message>=WM_MOUSEFIRST&&msg.message<=WM_MOUSELAST&&GetMessageExtraInfo()==0x4D54494E)continue;
            if(!clickPage&&msg.message==WM_KEYDOWN&&msg.wParam=='S'&&(GetKeyState(VK_CONTROL)&0x8000)&&state==Idle){
                try{action(Save);}catch(exception& e){warn(wide(e.what()));}continue;
            }
            if(msg.message==WM_KEYDOWN&&msg.wParam==VK_TAB){
                try{tab(GetKeyState(VK_SHIFT)<0);}catch(exception& e){warn(wide(e.what()));}continue;
            }
            if(msg.message==WM_KEYDOWN&&msg.hwnd!=h&&(msg.wParam==VK_NEXT||msg.wParam==VK_PRIOR)){
                SendMessageW(h,WM_KEYDOWN,msg.wParam,msg.lParam);continue;
            }
            if(msg.hwnd==keyTarget&&msg.message==WM_KEYDOWN){
                try{if(!((msg.lParam&(1LL<<30))&&(msg.wParam==VK_RETURN||msg.wParam==VK_SPACE||msg.wParam=='D')))keyboard(msg.wParam);}
                catch(exception& ex){warn(wide(ex.what()));}
                continue;
            }
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        DeleteObject(font);DeleteObject(editBrush);return 0;
    }
};
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR args,int){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int code=0;
    if(FAILED(RoInitialize(RO_INIT_SINGLETHREADED))){MessageBoxW(nullptr,L"无法初始化 Windows 运行时",L"MacroTool",MB_ICONERROR);return 1;}
    try{
        Instance instance;
        Restart restart;
        if(restart.receive(args)&&instance.first()){
            mark("instance");INITCOMMONCONTROLSEX c{sizeof(c),ICC_STANDARD_CLASSES|ICC_WIN95_CLASSES};InitCommonControlsEx(&c);
            App app;code=app.runApp(instance,restart);
        }
    }catch(exception& e){MessageBoxW(nullptr,wide(e.what()).c_str(),L"MacroTool",MB_ICONERROR);code=1;}
    RoUninitialize();return code;
}
