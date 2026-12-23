#include "paint.h"
#include "engine.h"
#include "dialogs.h"
#include "store.h"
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
enum Cmd {Settings=1,Pin,Minimize,Close,Events,Groups,Sidebar,New,Copy,Delete,Up,Down,Record,Redo,Append,AddEvent,Pause,Save,Full,Add,Edit,Clone,Earlier,Later,Clear,Play,Mode,Unit,Speeds,Capture,Select=100,Row=200,Locate,Remove,SplitA,SplitB,ScrollA,ScrollB};
enum Field {Search,Name,Hrs,Mins,Secs,Millis,Jitter,Speed,Delay,Count,Duration,Fields};
struct Hit {Box rect;int cmd,index;bool enabled;};
struct App:Canvas {
    HWND h{},bar{},tip{},input[Fields]{};
    HFONT font{};HBRUSH editBrush=CreateSolidBrush(RGB(68,68,68));
    int dpi=96,W=0,H=0,left=264,middle=250,configTop=0,configMax=0,listTop=0,top=0,sel=-1,rawSel=-1;
    bool side=true,group=false,dirty=false,loading=false,modal=false,exiting=false,inTray=false,autoMin=false,programSize=false;
    bool started=false,painted=false,changing=false,settling=false;
    int hover=-1,pressed=-1,drag=-1,scrollY=0;
    enum State{Idle,Recording,Playing} state=Idle;
    vector<Hit> hits;
    vector<int> visible;
    vector<Span> spans;
    map<Id,int> eventMap;
    vector<wstring> estimates;
    Box listBox{},tableBox{};
    Store store;
    Engine engine;
    J draft,oldDraft;
    bool oldDirty=false;
    Id uid=0,previous=0;
    int initial=0,how=0;
    wstring status=L"就绪",error;
    Clock::time_point since;
    NOTIFYICONDATAW ni{sizeof(ni)};
    wstring hint;
    TOOLINFOW hintInfo{sizeof(hintInfo)};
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
        Modal(App& a):a(a){clearPreview();a.modal=true;a.engine.mute(true);}
        ~Modal(){a.engine.mute(false);a.modal=false;}
    };
    int ask(wstring s,UINT type=MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2){
        Modal m(*this);return MessageBoxW(h,s.c_str(),L"MacroTool",type);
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
    void controls(){
        for(int i=0;i<Fields;i++){
            input[i]=CreateWindowExW(0,L"EDIT",nullptr,WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL|(i>=Hrs?ES_CENTER:0),
                0,0,0,0,h,(HMENU)(INT_PTR)(1000+i),inst,nullptr);
            SendMessage(input[i],EM_SETLIMITTEXT,i<2?1024:22,0);
        }
        SendMessage(input[Search],EM_SETCUEBANNER,TRUE,(LPARAM)L"搜索名称或 ID");
        SendMessage(input[Name],EM_SETCUEBANNER,TRUE,(LPARAM)L"输入名称");
        setFont();
        tip=CreateWindowEx(WS_EX_TOPMOST,TOOLTIPS_CLASS,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,0,0,0,0,h,nullptr,inst,nullptr);
        hintInfo.hwnd=h;hintInfo.uFlags=TTF_SUBCLASS;hintInfo.uId=1;hintInfo.lpszText=(LPWSTR)L" ";
        SendMessage(tip,TTM_ADDTOOL,0,(LPARAM)&hintInfo);
    }
    void layout(){
        RECT r; GetClientRect(h,&r); W=dip(r.right);H=dip(r.bottom);
        if(!started||IsIconic(h))return;
        int a=side?clamp(left,238,max(238,W-658)):0;
        int x=side?a+24:14;
        int b=clamp(middle,205,max(205,W-x-438)),d=x+b+10;
        listBox={x+10,142,b-20,H-268};
        tableBox={d+12,218,W-d-38,H-298};
        configMax=max(0,(group?445:617)-(H-156));
        configTop=clamp(configTop,0,configMax);
        auto move=[&](int id,int x,int y,int width,bool show=true){
            HWND e=input[id];
            if(id>=Hrs){y-=configTop;show=show&&side&&y>=90&&y+30<=H-68;}
            if(show)SetWindowPos(e,nullptr,px(x+5),px(y+5),px(width-10),px(21),SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW);
            else ShowWindow(e,SW_HIDE);
            EnableWindow(e,state==Idle);
        };
        move(Search,x+10,100,b-88);move(Name,d+91,140,W-d-194);
        int step=(a-20)/4;
        for(int i=0;i<4;i++)move(Hrs+i,26+i*step,155,step-5);
        move(Jitter,99,216,a-115);move(Speed,99,255,a-115);move(Delay,99,294,a-115);
        move(Count,26,420,a-60,run()["mode"]=="count");
        move(Duration,26,420,a-104,run()["mode"]=="time");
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
        visible.clear();wstring query=readText(input[Search]);int i=0;
        for(auto& x:items()){
            wstring name=str(x["name"])+L" #"+to_wstring(x["id"].get<Id>());
            if(query.empty()||FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,FIND_FROMSTART|NORM_IGNORECASE,name.c_str(),-1,query.c_str(),-1,nullptr,nullptr,0,0)>=0)
                visible.push_back(i);
            i++;
        }
        listTop=0;refresh();
    }
    void rebuild(){
        eventMap.clear();estimates.clear();
        map<Id,double> times;
        int i=0;
        for(auto& e:store.lib["events"]){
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
        spans=compressed()?summarize(rows()):vector<Span>{};
        rawSel=min(raw,int(rows().size())-1);
        sel=visual(rawSel);reveal();
    }
    void load(Id id,bool fresh=false){
        int n=index(id);uid=n<0?0:id;loading=true;
        draft=n<0?J{{"name",fresh?utf8((group?L"事件组 ":L"事件 ")+to_wstring(next())):""},{"id",next()},{field(),J::array()}}:items()[n];
        if(!draft.contains("run"))run()=store.settings["defaults"][page()];
        put(Name,str(draft["name"]));loadRun();
        loading=dirty=false;top=0;status=L"就绪";
        ui()[page()]=uid?J(uid):J(nullptr);ui()["page"]=page();
        mapRows();layout();defer();
        auto it=find(visible.begin(),visible.end(),n);
        if(it!=visible.end()){
            int k=int(it-visible.begin());listTop=clamp(listTop,max(0,k-capacity(listBox,58)+1),k);
        }
    }
    void switchPage(bool g){
        group=g;configTop=0;put(Search,L"");rebuild();
        auto& x=ui()[page()];load(x.is_number_integer()?x.get<Id>():0);
    }
    void commit(J lib,Id select){
        store.saveLibrary(move(lib));put(Search,L"");rebuild();load(select);status=L"已保存";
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
    void shift(int i,int dest){
        if(i<0||dest<0||i>=count()||dest>=count()||i==dest)return;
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
        if(existing&&sel<0)return;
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
    int menu(initializer_list<const wchar_t*> names){
        HMENU m=CreatePopupMenu();int id=0;for(auto v:names)AppendMenuW(m,MF_STRING,++id,v);
        POINT pt{120,120};GetCursorPos(&pt);SetForegroundWindow(h);
        int result=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,h,nullptr);
        DestroyMenu(m);PostMessage(h,WM_NULL,0,0);return result;
    }
    void setPin(bool on){
        if(!SetWindowPos(h,on?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE))
            throw runtime_error("置顶切换失败");
        ui()["pin"]=on;invalidate({W-128,5,38,36});defer();
    }
    void persist(){
        KillTimer(h,2);
        if(!IsIconic(h)){
            RECT r;GetWindowRect(h,&r);ui()["geometry"]={r.left,r.top,W,H};
        }
        store.saveSettings(store.settings);
    }
    void action(int cmd,int i=0){
        if(modal||exiting)return;
        if((cmd==Remove||cmd==Locate||cmd==Row)&&(i<0||i>=count()))return;
        clearPreview();
        if(cmd==Close){close(false);return;}
        if(cmd==Minimize){autoMin=false;ShowWindow(h,SW_MINIMIZE);return;}
        if(cmd==Pin){setPin(!ui()["pin"].get<bool>());return;}
        if(cmd==Sidebar){side=!side;layout();return;}
        if(state!=Idle){
            if((state==Playing&&cmd==Play)||(state==Recording&&cmd==Record))stop();
            return;
        }
        switch(cmd){
        case Events:case Groups:if(group!=(cmd==Groups)&&protect())switchPage(cmd==Groups);break;
        case Settings:{
            Modal m(*this);
            preferences(h,store.settings,[&](const J& data)->wstring{
                auto e=engine.bind(data.at("hotkeys"));if(!e.empty())return e;
                try{store.saveSettings(data);}catch(exception& ex){engine.bind(store.settings["hotkeys"]);return wide(ex.what());}
                return {};
            });refresh();break;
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
        case Play:play();break;
        case Full:toggle();break;
        case Add:case Edit:case AddEvent:case Pause:edit(cmd);break;
        case Clone:if(sel>=0)change(sel+1,sel+1,J::array({rows()[sel]}));break;
        case Earlier:case Later:shift(sel,sel+(cmd==Earlier?-1:1));break;
        case Clear:if(ask(L"清空当前全部内容？")==IDYES)change(0,int(rows().size()),J::array());break;
        case Remove:{auto s=span(i);change(s.start,s.end,J::array());break;}
        case Row:sel=i;rawSel=span(i).start;refresh();break;
        case Locate:{
            auto s=span(i);int n=s.start;
            if(s.kind=="drag"||s.kind=="endpoints"||s.kind=="move"){
                int c=menu({L"预览起点",L"预览终点"});if(!c)break;if(c==2)n=s.end-1;
            }
            auto& a=rows()[n];preview(a["x"],a["y"]);break;
        }
        case Capture:{auto& v=store.settings["capture"][array{"buttons","wheel","keyboard","move"}[i]];v=!v.get<bool>();defer();refresh();break;}
        case Speeds:{int k=menu({L"0.25×",L"0.5×",L"1×",L"1.5×",L"2×",L"5×",L"10×"});
            if(k)put(Speed,array{L"0.25",L"0.5",L"1",L"1.5",L"2",L"5",L"10"}[k-1]);break;}
        case Mode:case Unit:{
            int k=cmd==Mode?menu({L"按完整轮数",L"按实际时长",L"手动停止"}):menu({L"毫秒",L"秒",L"分",L"时"});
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


    void trayText(){
        auto title=state==Recording?L"MacroTool · 录制中":state==Playing?L"MacroTool · 执行中":L"MacroTool";
        SetWindowTextW(h,title);lstrcpynW(ni.szTip,title,128);
        if(inTray)Shell_NotifyIconW(NIM_MODIFY,&ni);
    }
    void restore(){
        autoMin=false;
        if(inTray){Shell_NotifyIconW(NIM_DELETE,&ni);inTray=false;}
        if(!IsWindowVisible(h)||IsIconic(h))ShowWindow(h,SW_RESTORE);
        HWND target=GetLastActivePopup(h);
        if(!SetForegroundWindow(target)){FLASHWINFO f{sizeof(f),target,FLASHW_TRAY,3,0};FlashWindowEx(&f);}
        if(!error.empty()&&!modal){auto e=exchange(error,{});warn(e);}
    }
    void mini(const char* option){
        if(ui()[option]==true&&!inTray&&!IsIconic(h)){
            programSize=true;ShowWindow(h,SW_MINIMIZE);programSize=false;autoMin=true;
        }
    }
    void close(bool direct){
        if(exiting||modal)return;
        if(!direct){
            auto pref=ui()["close"];bool remember=false;
            int c=pref=="exit"?2:pref=="tray"?1:0;
            if(!c){Modal m(*this);c=askClose(h,remember);}
            if(!c)return;
            if(c==1){
                if(!Shell_NotifyIconW(NIM_ADD,&ni)){warn(L"无法添加托盘图标，主窗口将保持可见");return;}
                inTray=true;autoMin=false;ShowWindow(h,SW_HIDE);
            }
            if(remember){ui()["close"]=c==1?"tray":"exit";defer();}
            if(c==1)return;
        }
        exiting=true;
        try{
            clearPreview();
            if(state==Playing){engine.stop();engine.shutdown();state=Idle;finish();engine.bind(store.settings["hotkeys"]);}
            if(state==Recording)stop();
            if(dirty&&(inTray||IsIconic(h)))restore();
            if(!protect()){exiting=false;return;}
            try{persist();}catch(exception& e){
                if(ask(wide(e.what())+L"\n放弃本次设置变更并退出？")!=IDYES){exiting=false;return;}
            }
        }catch(...){exiting=false;restore();throw;}
        if(inTray)Shell_NotifyIconW(NIM_DELETE,&ni);
        engine.shutdown();DestroyWindow(h);
    }
    static LRESULT CALLBACK barProc(HWND b,UINT msg,WPARAM wp,LPARAM lp){
        auto a=(App*)GetWindowLongPtrW(b,GWLP_USERDATA);
        if(msg==WM_NCCREATE){a=(App*)((CREATESTRUCT*)lp)->lpCreateParams;SetWindowLongPtrW(b,GWLP_USERDATA,(LONG_PTR)a);}
        if(a){
            RECT rc;GetClientRect(b,&rc);int edge=rc.right-MulDiv(66,GetDpiForWindow(b),96);
            if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
            if(msg==WM_NCHITTEST){POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(b,&p);return p.x<edge?HTCAPTION:HTCLIENT;}
            if(msg==WM_LBUTTONUP||msg==WM_CLOSE){PostMessage(a->h,WM_APP+42,0,0);return 0;}
            if(msg==WM_PAINT){
                PAINTSTRUCT ps;auto dc=BeginPaint(b,&ps);
                SetBkMode(dc,TRANSPARENT);auto old=SelectObject(dc,a->font);
                SetDCBrushColor(dc,RGB(48,48,48));FillRect(dc,&rc,(HBRUSH)GetStockObject(DC_BRUSH));
                RECT right{edge,0,rc.right,rc.bottom};SetDCBrushColor(dc,RGB(172,64,52));FillRect(dc,&right,(HBRUSH)GetStockObject(DC_BRUSH));
                SetTextColor(dc,RGB(255,255,255));DrawTextW(dc,L"停止",-1,&right,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
                rc.left=10;rc.right=edge-6;SetTextColor(dc,RGB(243,185,104));
                DrawTextW(dc,a->status.c_str(),-1,&rc,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
                SelectObject(dc,old);EndPaint(b,&ps);return 0;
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
        int w=px(332),height=px(40);
        for(int y=mi.rcWork.top+12;y+height<mi.rcWork.bottom;y+=height+4)
          for(int x=mi.rcWork.right-12-w;x>mi.rcWork.left;x-=w+4){
            RECT r{x-2,y-2,x+w+2,y+height+2};
            if(any_of(points.begin(),points.end(),[&](POINT p){return PtInRect(&r,p);}))continue;
            bar=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE,L"MacroTool.Bar",L"MacroTool",WS_POPUP,
                 x,y,w,height,nullptr,nullptr,inst,this);
            if(!bar)throw runtime_error("无法创建悬浮窗");
            ShowWindow(bar,SW_SHOWNOACTIVATE);return;
          }
        throw runtime_error("悬浮窗无法避开目标坐标，请在设置中关闭悬浮窗");
    }
    void finish(){
        KillTimer(h,1);
        if(bar){DestroyWindow(bar);bar=nullptr;}
        state=Idle;settling=false;trayText();layout();
        if(autoMin&&!exiting&&!inTray&&IsIconic(h))restore();
        autoMin=false;
    }
    void record(int cmd){
        if(group){if(!protect())return;switchPage(false);}
        if(cmd==Record&&!protect())return;
        if(cmd==Redo&&ask(L"重新录制将覆盖当前动作。继续吗？")!=IDYES)return;
        previous=uid;how=cmd;oldDirty=dirty;
        if(cmd==Redo)oldDraft=draft;
        status=L"录制准备中";
        try{
            showBar(false);
            engine.record(store.settings["capture"]);
        }catch(...){finish();throw;}
        state=Recording;
        if(cmd==Record)load(0,true);
        if(cmd==Redo)rows()=J::array();
        initial=int(rows().size());mapRows();top=max(0,initial-capacity(tableBox,34));
        since=Clock::now();status=L"录制中";layout();trayText();mini("auto_record");SetTimer(h,1,30,nullptr);
    }
    void play(){
        if(rows().empty())return;
        sync();
        auto& events=store.lib["events"];
        auto prompt=engine.check(draft,events);
        if(!prompt.empty()&&ask(prompt)!=IDYES)return;
        status=L"准备执行";
        try{
            showBar(true);mini("auto_play");
            engine.play(draft,events);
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


    bool hit(Box b,int cmd,int i=0,bool enabled=true){
        if(cmd==Mode||cmd==Unit||cmd==Speeds||cmd==Capture){
            int bottom=min(b.y+b.h,H-69);
            b.y=max(b.y,89);b.h=max(0,bottom-b.y);
        }
        hits.push_back({b,cmd,i,enabled});
        return enabled&&int(hits.size())-1==hover;
    }
    void button(Box b,int cmd,wstring label,bool enabled=true,int style=0,int f=0){
        bool over=hit(b,cmd,0,enabled);
        unsigned bg=style==2?gold:style==3?0xaa4339:style==1?0x56422e:style==4?dark:0x434343;
        if(!enabled)bg=0x393939;
        else if(over)bg=cmd==Close?0xb83434:style==2?0xffcc86:style==3?0xbd5144:style==1?0x704f2a:0x535353;
        fill(b,bg);if(style==1&&enabled)rt->DrawRoundedRectangle(D2D1::RoundedRect(b.rect(),4,4),color(0x886440));
        if(cmd==Pin)pin(b,ui()["pin"]);else text(b,label,!enabled?0x969696:style==2?0x272322:style==1?gold:white,f,true);
    }
    void scroll(Box b,int size,int line,int& offset,int cmd){
        int cap=capacity(b,line);
        offset=clamp(offset,0,max(0,size-cap));
        if(size<=cap)return;
        int ht=max(20,b.h*cap/size);
        Box handle{b.x+b.w-7,b.y+(b.h-ht)*offset/(size-cap),6,ht};
        fill(handle,hit({handle.x-2,b.y,10,b.h},cmd)?gold:0x707070,3);
    }
    void config(){
        int width=listBox.x-34;
        fill({14,88,width,H-156},panel,7);
        int y=-configTop;
        rt->PushAxisAlignedClip(Box{14,89,width,H-158}.rect(),D2D1_ANTIALIAS_MODE_ALIASED);
        auto label=[&](int top,wstring s,int f=0,unsigned c=white){text({26,top+y,width-24,30},s,c,f);};
        label(93,(group?L"事件组  /  ":L"事件  /  ")+str(draft["name"]),0,gold);
        label(123,group?L"事件组间隔":L"轮间隔",1);
        int step=(width-20)/4;
        for(int i=0;i<4;i++)text({26+i*step,184+y,step-5,26},array{L"时",L"分",L"秒",L"毫秒"}[i],muted,2,true);
        label(216,L"随机 ±");label(255,L"倍速");label(294,L"倒计时");
        text({width-12,216+y,26,30},L"ms",muted,2);text({width-12,294+y,26,30},L"秒",muted,2);
        button({width-15,255+y,25,30},Speeds,L"⌄",state==Idle);
        label(341,L"持续时间",1);
        auto& mode=run()["mode"];
        button({26,379+y,width-24,30},Mode,mode=="manual"?L"手动停止　⌄":mode=="count"?L"按完整轮数　⌄":L"按实际时长　⌄",state==Idle);
        if(mode=="count")text({width-21,420+y,30,30},L"轮");
        if(mode=="time")button({width-71,420+y,72,30},Unit,str(run()["unit"])+L"  ⌄",state==Idle);
        if(!group){
            label(464,L"捕获设置",1);
            for(int j=0;j<4;j++){
                bool on=store.settings["capture"][array{"buttons","wheel","keyboard","move"}[j]];
                int cy=504+y+j*34;
                bool over=hit({26,cy-6,width-26,30},Capture,j,state==Idle);
                Box b{26,cy,16,16};
                fill(b,on?gold:0x494949,3);
                if(on)text(b,L"\uE73E",dark,3,true);
                else rt->DrawRoundedRectangle(D2D1::RoundedRect(b.rect(),3,3),color(over?gold:muted));
                text({50,cy-6,width-55,28},array{L"鼠标按键",L"滚轮",L"键盘",L"鼠标移动与拖动轨迹"}[j],state==Idle?white:muted);
            }
        }
        rt->PopAxisAlignedClip();
        if(configMax)fill({width+7,92+(H-195)*configTop/configMax,5,32},0x747474);
        hit({width+14,88,10,H-156},SplitA);
    }
    void drawList(){
        auto [x,y,w,height]=listBox;
        bool idle=state==Idle;
        fill({x-10,88,w+20,H-156},panel,7);
        button({x+w-60,100,60,30},New,L"＋ 新建",idle);
        fill(listBox,0x222222);
        int cap=capacity(listBox,58);
        listTop=clamp(listTop,0,max(0,int(visible.size())-cap));
        for(int n=listTop;n<min(int(visible.size()),listTop+cap);n++){
            int i=visible[n],cy=y+58*(n-listTop);
            auto& e=items()[i];Box b{x+2,cy+2,w-11,55};
            bool over=hit(b,Select,i,idle);
            if(e["id"]==uid){fill(b,0x59462f);fill({x+2,cy+4,3,51},gold);}
            else if(over)fill(b,0x383838);
            text({x+11,cy+4,w-23,25},str(e["name"])+L"   #"+to_wstring(e["id"].get<Id>()));
            text({x+11,cy+28,w-23,24},estimates[i],estimates[i].find(L"未知")!=wstring::npos?0xff9684:muted,2);
        }
        if(visible.empty())text(listBox,items().empty()?L"点击新建以开始":L"无匹配项",muted,0,true);
        scroll(listBox,int(visible.size()),58,listTop,ScrollA);
        int bw=(w-15)/4;
        for(int j=0;j<4;j++)button({x+j*(bw+5),H-109,bw,30},Copy+j,array{L"复制",L"删除",L"↑",L"↓"}[j],idle&&uid);
        hit({x+w+10,88,10,H-156},SplitB);
    }
    void drawTable(){
        auto [x,y,w,height]=tableBox;
        bool idle=state==Idle;int n=count();
        fill({x-12,88,w+24,H-156},panel,7);
        if(group){
            button({x,100,w/2-3,30},AddEvent,L"＋  添加事件",idle,1);
            button({x+w/2+3,100,w/2-3,30},Pause,L"◷  插入暂停",idle);
        }else{
            button({x,100,w-168,30},Record,state==Recording?L"■  停止录制":L"◎  开始录制",state!=Playing,state==Recording?3:1);
            button({x+w-162,100,78,30},Redo,L"重新录制",idle&&n);
            button({x+w-78,100,78,30},Append,L"追加录制",idle&&n);
        }
        text({x,140,78,30},group?L"事件组名称":L"事件名称");
        button({x+w-72,140,72,30},Save,L"保存",idle&&(uid||dirty||draft["name"]!=""));
        int right=x+w;
        auto tool=[&](int cmd,const wchar_t* name,int width,bool on){
            right-=width;button({right,179,width,30},cmd,name,idle&&on,0,2);right-=4;
        };
        tool(Clear,L"清空",42,n);tool(Later,L"↓",29,sel>=0&&sel<n-1);tool(Earlier,L"↑",29,sel>0);
        tool(Edit,L"编辑",42,sel>=0);tool(group?Clone:Add,group?L"复制":L"添加",42,group?sel>=0:true);
        if(!group)tool(Full,w<480?(compressed()?L"展开":L"简化"):(compressed()?L"显示完整信息":L"隐藏完整信息"),w<480?42:90,true);
        wstring label=(group?L"步骤 ":L"动作明细 ")+to_wstring(n);
        if(compressed()&&right-x>190)label+=L" 行 · "+to_wstring(rows().size())+L" 动作";
        text({x,179,right-x,30},label,white,right-x>150?1:2);
        fill(tableBox,0x222222);
        if(!n)text(tableBox,group?L"添加已保存的事件，或插入暂停":L"开始录制，或手动添加第一个动作",muted,0,true);
        int cap=capacity(tableBox,34);
        top=clamp(top,0,max(0,n-cap));
        for(int i=top;i<min(n,top+cap);i++){
            int cy=y+34*(i-top);
            Span s=span(i);auto& a=rows()[s.start];
            Box b{x+1,cy,w-8,33};bool over=hit(b,Row,i,idle);
            if(sel==i||over)fill(b,sel==i?0x59462f:0x383838);
            text({x+2,cy,41,33},to_wstring(i+1),muted,2,true);
            wstring content;bool missing=false;
            if(group){
                if(a["type"]=="event"){
                    auto id=a["event_id"].get<Id>();auto it=eventMap.find(id);
                    missing=it==eventMap.end();
                    content=(missing?L"事件不存在":str(store.lib["events"][it->second]["name"]))+L"　 ·  ID "+to_wstring(id);
                }else content=L"暂停　"+to_wstring(a["duration_ms"].get<Id>())+L" ms";
            }else content=describe(rows(),s);
            const wchar_t* glyph=a["type"]=="pause"||a["type"]=="wait"?L"\uE823":group?L"\uE768":a.contains("vk")?L"\uE765":L"\uE962";
            text({x+43,cy,22,33},glyph,gold,3,true);
            text({x+71,cy,w-146,33},content,missing?0xff9985:white);
            auto icon=[&](int cmd,int pos,const wchar_t* glyph){
                Box q{pos,cy+2,29,29};if(hit(q,cmd,i,idle))fill(q,0x555555);
                text(q,glyph,idle?white:muted,3,true);
            };
            if(!group&&a.contains("x"))icon(Locate,x+w-70,L"\uE707");
            icon(Remove,x+w-39,L"\uE74D");
        }
        scroll(tableBox,n,34,top,ScrollB);
    }
    void paint(HDC dc,RECT rc){
        if(!started||IsIconic(h)||!rc.right||!rc.bottom)return;
        if(!rt){device();mark("device_logo");}
        verify(rt->BindDC(dc,&rc));rt->SetDpi(float(dpi),float(dpi));
        rt->BeginDraw();rt->Clear(D2D1::ColorF(dark));hits.clear();
        if(logo)rt->DrawBitmap(logo,Box{14,10,27,27}.rect());
        text({51,4,136,38},L"MacroTool",white,1);
        text({191,4,W-420,38},status,state==Recording?0xff9684:gold);
        button({W-198,6,67,32},Settings,L"设置",state==Idle,4);
        button({W-126,6,36,32},Pin,L"",true,4);
        button({W-86,6,36,32},Minimize,L"\uE921",true,4,3);
        button({W-46,6,36,32},Close,L"\uE8BB",true,4,3);
        button({14,48,112,30},Events,L"事件列表",state==Idle,!group);
        button({132,48,112,30},Groups,L"事件组",state==Idle,group);
        button({W-112,48,98,30},Sidebar,L"运行配置");
        if(side)config();
        drawList();drawTable();
        for(int i=0;i<Fields;i++)if(GetWindowLongW(input[i],GWL_STYLE)&WS_VISIBLE){
            RECT r;GetWindowRect(input[i],&r);MapWindowPoints(nullptr,h,(POINT*)&r,2);
            Box b{dip(r.left)-5,dip(r.top)-5,dip(r.right-r.left)+10,30};
            fill(b,0x444444);
            if(GetFocus()==input[i])rt->DrawRoundedRectangle(D2D1::RoundedRect(b.rect(),4,4),color(gold));
        }
        button({14,H-56,W-28,44},Play,state==Playing?(status.find(L"倒计时")!=wstring::npos?L"取消倒计时":L"■  停止执行"):(group?L"▷  执行事件组":L"▷  执行所选事件"),state!=Recording&&count(),state==Playing?3:2,1);
        if(FAILED(rt->EndDraw())){reset();refresh();}
        if(!painted){painted=true;mark("paint");
#ifdef MEASURE
            ofstream f("startup.txt");for(auto& [k,t]:marks)f<<k<<" "<<t<<"\n";
#endif
        }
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
                (a?listTop:top)=clamp(MulDiv(y-b.y,n,b.h),0,max(0,n-cap));refresh();return;
            }
            if(hover!=t){
                hover=t;refresh();
                TRACKMOUSEEVENT tr{sizeof(tr),TME_LEAVE,h};TrackMouseEvent(&tr);
                hint=L"";
                if(t>=0){
                    auto &v=hits[t];
                    if(v.cmd==Pin)hint=ui()["pin"]==true?L"取消置顶":L"置顶";
                    if(v.cmd==Full)hint=compressed()?L"显示完整信息":L"隐藏完整信息";
                    if(v.cmd==Locate)hint=L"定位预览";
                    if(v.cmd==Remove)hint=L"删除";
                    if(v.cmd==Row&&!group&&v.index<count())hint=describe(rows(),span(v.index));
                    auto b=v.rect;hintInfo.rect={px(b.x),px(b.y),px(b.x+b.w),px(b.y+b.h)};
                }
                hintInfo.lpszText=hint.data();SendMessage(tip,TTM_POP,0,0);
                SendMessage(tip,TTM_NEWTOOLRECT,0,(LPARAM)&hintInfo);
                SendMessage(tip,TTM_UPDATETIPTEXT,0,(LPARAM)&hintInfo);
            }
            return;
        }
        if(msg==WM_LBUTTONUP){
            int prev=exchange(pressed,-1);int old=exchange(drag,-1);
            if(GetCapture()==h)ReleaseCapture();
            if(t<0||!hits[t].enabled)return;
            auto v=hits[t];
            if(old==Row&&v.cmd==Row&&group&&v.index!=sel){shift(sel,v.index);return;}
            if(t==prev&&v.cmd!=Row)action(v.cmd,v.index);
            return;
        }
        if(t<0||!hits[t].enabled)return;
        SetFocus(h);auto v=hits[t];
        if(msg==WM_LBUTTONDBLCLK&&v.cmd==Row){action(Edit);return;}
        pressed=t;drag=v.cmd;SetCapture(h);
        if(v.cmd==Row)action(Row,v.index);
        if(v.cmd==ScrollA||v.cmd==ScrollB)pointer(WM_MOUSEMOVE,x,y);
    }
    LRESULT handle(UINT m,WPARAM w,LPARAM l){
        if(m==taskbar&&inTray){if(!Shell_NotifyIconW(NIM_ADD,&ni))restore();return 0;}
        switch(m){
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
        case WM_GETMINMAXINFO:((MINMAXINFO*)l)->ptMinTrackSize={px(903),px(460)};return 0;
        case WM_NCLBUTTONDBLCLK:return 0;
        case WM_SYSCOMMAND:if((w&0xfff0)==SC_MAXIMIZE)return 0;break;
        case WM_DPICHANGED:{
            dpi=HIWORD(w);auto r=(RECT*)l;
            if(started)setFont();
            SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
            layout();return 0;
        }
        case WM_SIZE:
            if(!programSize&&w!=SIZE_MINIMIZED)autoMin=false;
            if(w!=SIZE_MINIMIZED)layout();
            defer();return 0;
        case WM_MOVE:defer();return 0;
        case WM_PAINT:case WM_PRINTCLIENT:{
            PAINTSTRUCT ps{};RECT rc;GetClientRect(h,&rc);
            HDC dc=m==WM_PAINT?BeginPaint(h,&ps):(HDC)w;
            try{paint(dc,rc);}catch(...){if(m==WM_PAINT)EndPaint(h,&ps);throw;}
            if(m==WM_PAINT)EndPaint(h,&ps);return 0;
        }
        case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:{
            HDC dc=(HDC)w;SetBkColor(dc,RGB(68,68,68));SetTextColor(dc,RGB(238,238,238));return (LRESULT)editBrush;
        }
        case WM_COMMAND:
            if(started&&!loading&&state==Idle&&HIWORD(w)==EN_CHANGE){
                int id=LOWORD(w)-1000;
                if(id==Search)filter();
                else if(id==Name){draft["name"]=utf8(readText(input[id]));dirty=true;status=L"未保存";refresh();}
                else if(id>0&&id<Fields)changed();
            }return 0;
        case WM_MOUSELEAVE:hover=-1;refresh();return 0;
        case WM_CAPTURECHANGED:pressed=drag=-1;return 0;
        case WM_MOUSEMOVE:case WM_LBUTTONDBLCLK:case WM_LBUTTONDOWN:case WM_LBUTTONUP:
            pointer(m,dip(GET_X_LPARAM(l)),dip(GET_Y_LPARAM(l)));return 0;
        case WM_MOUSEWHEEL:{
            POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(h,&p);
            int x=dip(p.x),n=GET_WHEEL_DELTA_WPARAM(w)>0?-3:3;
            if(x<listBox.x&&side){configTop+=n*24;layout();}
            else {if(x<tableBox.x)listTop+=n;else top+=n;refresh();}
            return 0;
        }
        case WM_KEYDOWN:
            if(state==Idle&&sel>=0){
                if(w==VK_DELETE)action(Remove,sel);
                if(w==VK_RETURN)action(Edit);
                if(w==VK_UP||w==VK_DOWN){sel=clamp(sel+(w==VK_UP?-1:1),0,count()-1);rawSel=span(sel).start;reveal();}
            }return 0;
        case WM_HOTKEY:if(!modal&&state==Idle&&(w==1||w==2))action(engine.hotkey(w)?Record:Play);return 0;
        case WM_APP+41:if(state==Recording)stop();return 0;
        case WM_APP+42:if(!modal)stop();return 0;
        case WM_TIMER:
            if(w==1)tick();
            if(w==2)persist();return 0;
        case RestoreMsg:restore();return 0;
        case TrayMsg:
            if(l==WM_LBUTTONDBLCLK)restore();
            if(l==WM_RBUTTONUP){
                int c=menu({L"显示主窗口",L"退出程序"});
                if(c==1)restore();if(c==2)close(true);
            }return 0;
        case WM_CLOSE:close(false);return 0;
        case WM_DESTROY:PostQuitMessage(0);return 0;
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
    int runApp(Instance& instance){
        wchar_t path[32768];GetModuleFileNameW(nullptr,path,32768);
        store.load(filesystem::path(path).parent_path());mark("load");
        auto& pref=ui();
        if(pref["library_id"]!=store.lib["library_id"]){
            pref["library_id"]=store.lib["library_id"];pref["events"]=pref["chains"]=nullptr;
        }
        if(pref.contains("widths")){left=pref["widths"][0];middle=pref["widths"][1];}
        init();mark("graphics");
        WNDCLASSW wc{};wc.hInstance=inst;wc.style=CS_DBLCLKS;wc.lpfnWndProc=proc;
        wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hIcon=LoadIcon(inst,MAKEINTRESOURCE(101));wc.lpszClassName=ClassName;
        RegisterClassW(&wc);wc.lpfnWndProc=barProc;wc.lpszClassName=L"MacroTool.Bar";RegisterClassW(&wc);
        dpi=GetDpiForSystem();
        RECT work;SystemParametersInfo(SPI_GETWORKAREA,0,&work,0);
        int width=min(px(1198),int(work.right-work.left)),height=min(px(780),int(work.bottom-work.top));
        int x=work.left+(work.right-work.left-width)/2,y=work.top+(work.bottom-work.top-height)/2;
        if(pref.contains("geometry")){
            auto& g=pref["geometry"];RECT test{g[0],g[1],g[0].get<int>()+120,g[1].get<int>()+40};
            if(MonitorFromRect(&test,MONITOR_DEFAULTTONULL)){
                x=g[0];y=g[1];width=px(g[2]);height=px(g[3]);
            }
        }
        h=CreateWindowExW(WS_EX_APPWINDOW,ClassName,L"MacroTool",WS_POPUP|WS_THICKFRAME|WS_MINIMIZEBOX|WS_SYSMENU|WS_CLIPCHILDREN,
            x,y,width,height,nullptr,nullptr,inst,this);
        if(!h)throw runtime_error("无法创建主窗口");
        dpi=GetDpiForWindow(h);
#ifdef MEASURE
        wchar_t value[8]{};
        if(GetEnvironmentVariableW(L"MT_TEST_DPI",value,8)){
            int target=_wtoi(value);
            if(target==96||target==120||target==144){
                dpi=target;
                SetWindowPos(h,nullptr,0,0,px(1198),px(780),SWP_NOACTIVATE|SWP_NOZORDER);
            }
        }
#endif
        controls();
        ni.hWnd=h;ni.uID=1;ni.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;ni.uCallbackMessage=TrayMsg;ni.hIcon=wc.hIcon;
        trayText();engine.init(h);auto issues=engine.bind(store.settings["hotkeys"]);
        started=true;switchPage(pref["page"]=="chains");setPin(pref["pin"]);instance.listen(h);
        mark("controls");ShowWindow(h,SW_SHOW);UpdateWindow(h);
        if(!issues.empty()||!store.warnings.empty())warn(issues+store.warnings);
        MSG msg;
        while(GetMessageW(&msg,nullptr,0,0)>0){
            if(msg.message==WM_KEYDOWN&&msg.wParam=='S'&&(GetKeyState(VK_CONTROL)&0x8000)&&state==Idle){
                try{action(Save);}catch(exception& e){warn(wide(e.what()));}continue;
            }
            if(msg.message==WM_KEYDOWN&&msg.wParam==VK_TAB){
                auto next=GetNextDlgTabItem(h,GetFocus(),GetKeyState(VK_SHIFT)<0);if(next)SetFocus(next);continue;
            }
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        DeleteObject(font);DeleteObject(editBrush);return 0;
    }
};
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int code=0;
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    try{
        Instance instance;
        if(instance.first()){
            mark("instance");INITCOMMONCONTROLSEX c{sizeof(c),ICC_STANDARD_CLASSES|ICC_WIN95_CLASSES};InitCommonControlsEx(&c);
            App app;code=app.runApp(instance);
        }
    }catch(exception& e){MessageBoxW(nullptr,wide(e.what()).c_str(),L"MacroTool",MB_ICONERROR);code=1;}
    CoUninitialize();return code;
}

