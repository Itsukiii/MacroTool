// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#include "engine.h"
#ifdef ENGINE_TEST
#include "dialogs.h"
#endif
#include <mmsystem.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <limits>
#include <map>
#include <mutex>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
using namespace std;
using Id = long long;
using Key = unsigned long long;
constexpr ULONG_PTR tag = 0x4D54494E;
constexpr UINT recordDone = WM_APP+41;
enum Type { Wait, Move, Wheel, Down, Up, KeyDown, KeyUp };
struct Action {
    Type type = Wait;
    int x=0, y=0, vk=0, scan=0, delta=0;
    bool extended=false, horizontal=false;
    long long micros=0;

    bool key() const { return type==KeyDown || type==KeyUp; }
    bool down() const { return type==Down || type==KeyDown; }
    Key id() const {
        return !key() ? vk : (Key(2+extended)<<32) | (Key(scan)<<8) | vk;
    }
};
struct MouseButton { int vk; const char* name; UINT down, up, data; };
constexpr MouseButton buttons[]{
    {VK_LBUTTON,"left",MOUSEEVENTF_LEFTDOWN,MOUSEEVENTF_LEFTUP,0},
    {VK_RBUTTON,"right",MOUSEEVENTF_RIGHTDOWN,MOUSEEVENTF_RIGHTUP,0},
    {VK_MBUTTON,"middle",MOUSEEVENTF_MIDDLEDOWN,MOUSEEVENTF_MIDDLEUP,0},
    {VK_XBUTTON1,"x1",MOUSEEVENTF_XDOWN,MOUSEEVENTF_XUP,XBUTTON1},
    {VK_XBUTTON2,"x2",MOUSEEVENTF_XDOWN,MOUSEEVENTF_XUP,XBUTTON2}
};
const MouseButton& button(int vk) {
    for (const auto& b:buttons) if (vk==b.vk) return b;
    throw runtime_error("未知鼠标按键");
}
bool inProcess(HWND w) {
    DWORD pid=0;
    return w && GetWindowThreadProcessId(w,&pid) && pid==GetCurrentProcessId();
}
Action decode(const J& a) {
    Action v;
    auto t=a.at("type").get<string>();
    if (t=="wait") {
        v.micros=a.at("duration_us");
        if (v.micros<=0) throw runtime_error("等待必须大于零");
    } else if (t=="key_down" || t=="key_up") {
        v.type=t=="key_down" ? KeyDown : KeyUp;
        v.vk=a.at("vk"); v.scan=a.at("scan"); v.extended=a.at("extended");
        if (v.vk<=0 || v.vk>254 || v.scan<0 || v.scan>65535)
            throw runtime_error("按键参数无效");
    } else {
        v.x=a.at("x"); v.y=a.at("y");
        if (t=="move") v.type=Move;
        else if (t=="wheel") {
            v.type=Wheel; v.delta=a.at("delta"); v.horizontal=a.at("horizontal");
            if (!v.delta || v.delta<SHRT_MIN || v.delta>SHRT_MAX)
                throw runtime_error("滚动量无效");
        } else if (t=="down" || t=="up") {
            v.type=t=="down" ? Down : Up;
            for (auto& b:buttons) if (a.at("button")==b.name) v.vk=b.vk;
            if (!v.vk) throw runtime_error("未知鼠标按键");
        } else throw runtime_error("未知动作类型");
    }
    return v;
}
struct EventData { string name; vector<Action> actions; };
struct Step { Id id=0; long long pause=0; };
struct Plan {
    bool group=false;
    map<Id,EventData> events;
    vector<Step> steps;
    string name, mode, missing;
    long long count, limit, interval, jitter, delay;
    double speed;
};

Plan prepare(const J& item,const J& events,bool test=false) {
    Plan p;
    p.group=item.contains("steps");
    p.name=item.at("name");
    const auto& r=item.at("run");
    p.mode=r.at("mode"); p.count=r.at("count"); p.speed=r.at("speed");
    p.delay=r.at("countdown_ms"); p.limit=r.at("duration_ms");
    p.interval=r.at("interval_ms"); p.jitter=r.at("jitter_ms");
    if (p.count<=0 || p.limit<=0 || p.speed<=0 || !isfinite(p.speed)
        || p.interval<0 || p.jitter<0 || p.delay<0
        || (p.mode!="time" && p.mode!="count" && p.mode!="manual"))
        throw runtime_error("请检查运行设置");
    map<Id,const J*> refs;
    if (p.group) {
        for (const auto& e:events) refs.emplace(e.at("id").get<Id>(),&e);
        for (const auto& s:item.at("steps")) {
            if (s.at("type")=="event") {
                auto id=s.at("event_id").get<Id>();
                if (id<=0) throw runtime_error("事件 ID 无效");
                p.steps.push_back({id,0});
            } else if (s.at("type")=="pause") {
                auto ms=s.at("duration_ms").get<long long>();
                if (ms<=0) throw runtime_error("暂停必须大于零");
                p.steps.push_back({0,ms});
            } else throw runtime_error("未知事件组步骤");
        }
    } else {
        refs[1]=&item;
        p.steps.push_back({1,0});
    }
    bool hasEvent=false, timed=false;
    int step=0;
    for (auto s:p.steps) {
        ++step;
        if (s.pause) { timed=true; continue; }
        hasEvent=true;
        if (p.events.count(s.id)) continue;
        if (!refs.count(s.id)) {
            p.missing+="第 "+to_string(step)+" 步 · 找不到事件 ID "+to_string(s.id)+"\n";
            continue;
        }
        const auto& e=*refs.at(s.id);
        auto& dest=p.events[s.id];
        dest.name=e.at("name");
        string prefix=(p.group ? "第 "+to_string(step)+" 步 " : "")+"事件「"+dest.name+"」";
        const auto& rows=e.at("actions");
        if (rows.empty()) throw runtime_error(prefix+"为空，请添加动作");
        dest.actions.reserve(rows.size());
        map<Key,size_t> held;
        for (const auto& a:rows) {
            auto line=dest.actions.size()+1;
            try {
                Action v=decode(a);
                if (v.type==Wait) timed=true;
                else if (!v.key() && !test && !MonitorFromPoint({v.x,v.y},MONITOR_DEFAULTTONULL))
                    throw runtime_error("坐标已不在可见屏幕内，请重新取点");
                if (v.down()) {
                    if (!held.emplace(v.id(),line).second && !v.key())
                        throw runtime_error("重复按下，请先补充抬起");
                } else if ((v.type==Up || v.type==KeyUp) && !held.erase(v.id()))
                    throw runtime_error("缺少对应按下，请补充或删除此行");
                dest.actions.push_back(v);
            } catch (const exception& ex) {
                throw runtime_error(prefix+"第 "+to_string(line)+" 行："+ex.what());
            }
        }
        if (!held.empty()) throw runtime_error(prefix+"第 "+to_string(held.begin()->second)+" 行未配对，请补充抬起");
    }
    if (!hasEvent) throw runtime_error("请至少添加一个事件");
    if (!p.missing.empty()) p.missing="事件组「"+p.name+"」\n"+p.missing+"继续后前面的有效步骤可能产生真实操作，到达失效步骤将报错停止。是否继续？";
    else if (!timed && !p.interval && p.mode!="count") throw runtime_error("连续执行请先添加等待或设置轮间隔");
    return p;
}

struct Desktop {
    HANDLE cancel;
    virtual ~Desktop()=default;
    explicit Desktop(HANDLE c):cancel(c){}
    virtual double now() const {
        return chrono::duration<double,milli>(chrono::steady_clock::now().time_since_epoch()).count();
    }
    virtual void wait(double ms) {
        WaitForSingleObject(cancel,static_cast<DWORD>(ceil(min(ms,3600000.0))));
    }
    virtual bool pressed(int vk) const { return GetAsyncKeyState(vk)<0; }
    virtual bool held(const Action& a) const { return pressed(a.vk); }
    virtual void send(const Action& a,bool release) {
        INPUT i{};
        if (a.key()) {
            if (!release && inProcess(GetForegroundWindow()))
                throw runtime_error("焦点在 MacroTool，请设置倒计时或启用执行时自动最小化");
            i.type=INPUT_KEYBOARD;
            bool byScan=a.scan && a.vk!=VK_PAUSE && a.vk!=VK_SNAPSHOT;
            i.ki.wVk=byScan ? 0 : WORD(a.vk);
            i.ki.wScan=byScan ? WORD(a.scan) : 0;
            i.ki.dwFlags=(byScan ? KEYEVENTF_SCANCODE : 0) |
                (a.extended ? KEYEVENTF_EXTENDEDKEY : 0) |
                (a.down() && !release ? 0 : KEYEVENTF_KEYUP);
            i.ki.dwExtraInfo=tag;
        } else {
            if (!release) {
                POINT pt;
                if (!MonitorFromPoint({a.x,a.y},MONITOR_DEFAULTTONULL)
                    || !SetCursorPos(a.x,a.y) || !GetCursorPos(&pt) || pt.x!=a.x || pt.y!=a.y)
                    throw runtime_error("定位失败，请检查桌面权限或重新取点");
                if (a.type==Move) return;
                if (inProcess(WindowFromPoint(pt)))
                    throw runtime_error("目标被 MacroTool 遮挡，请移开窗口或启用执行时自动最小化");
            }
            i.type=INPUT_MOUSE;
            i.mi.dwExtraInfo=tag;
            if (a.type==Wheel) {
                i.mi.dwFlags=a.horizontal ? MOUSEEVENTF_HWHEEL : MOUSEEVENTF_WHEEL;
                i.mi.mouseData=DWORD(a.delta);
            } else {
                const auto& b=button(a.vk);
                i.mi.dwFlags=a.down() && !release ? b.down : b.up;
                i.mi.mouseData=b.data;
            }
        }
        if (!release && WaitForSingleObject(cancel,0)==WAIT_OBJECT_0) throw runtime_error("已停止");
        if (SendInput(1,&i,sizeof(i))!=1)
            throw runtime_error("SendInput 失败 ("+to_string(GetLastError())+")，请检查桌面和目标权限");
    }
};

struct Snapshot {
    int row=-1;
    long long round=0;
    double start=0, until=0;
    string label="准备执行", error;
};
class Player {
    const Plan& p;
    Desktop& io;
    mutex mx;
    Snapshot view,st;
    vector<const Action*> held;
    double target=0, deadline=numeric_limits<double>::max();
    struct Stopped { const char* why; };

    void publish() { lock_guard lock(mx); view=st; }
    void guard() const {
        if (WaitForSingleObject(io.cancel,0)==WAIT_OBJECT_0) throw Stopped{"已停止"};
        if (io.now()>=deadline) throw Stopped{"已到时限"};
    }
    void sleep(double ms,bool visible) {
        target+=ms;
        st.until=visible ? target : 0;
        publish();
        for (;;) {
            guard();
            double left=min(target,deadline)-io.now();
            if (left<=0) { guard(); break; }
            io.wait(left);
        }
        st.until=0;
    }
    void fire(const Action& a) {
        auto pos=find_if(held.begin(),held.end(),[&](auto b){return a.id()==b->id();});
        bool take=a.down() && pos==held.end();
        if (take && io.held(a)) throw runtime_error("用户已按住该键，请先松开");
        guard();
        io.send(a,false);
        if (take) held.push_back(&a);
        else if (!a.down() && pos!=held.end()) held.erase(pos);
    }
    void event(const EventData& e,int step) {
        if (p.group) st.label="第 "+to_string(step)+" 步 "+e.name;
        int index=0;
        for (const auto& a:e.actions) {
            guard();
            if (!p.group) {
                st.row=index;
                st.label="动作 "+to_string(index+1);
            }
            ++index;
            if (a.type==Wait) sleep(a.micros/(1000*p.speed),false);
            else {
                publish();
                try { fire(a); }
                catch (const exception& ex) {
                    guard();
                    throw runtime_error(st.label+" · "+e.name+" 第 "+to_string(index)+" 行："+ex.what());
                }
            }
        }
    }
public:
    Player(const Plan& plan,Desktop& sink):p(plan),io(sink){}
    Snapshot get() { lock_guard lock(mx); return view; }
    void run(int trigger=0,int mods=0) {
        try {
            if(trigger){
                auto pressed=[&]{
                    return io.pressed(trigger)
                        || ((mods&MOD_CONTROL) && (io.pressed(VK_LCONTROL)||io.pressed(VK_RCONTROL)))
                        || ((mods&MOD_SHIFT) && (io.pressed(VK_LSHIFT)||io.pressed(VK_RSHIFT)))
                        || ((mods&MOD_ALT) && (io.pressed(VK_LMENU)||io.pressed(VK_RMENU)))
                        || ((mods&MOD_WIN) && (io.pressed(VK_LWIN)||io.pressed(VK_RWIN)));
                };
                st.label="等待松开执行快捷键";
                publish();
                // A low-level key-up callback can run before Windows updates the
                // async key state. Check it on this worker, never on the UI thread.
                while(pressed()){guard();io.wait(4);}
                guard();
            }
            held.reserve(256);
            target=io.now();
            if (p.delay) {
                st.label="启动倒计时";
                sleep(double(p.delay),true);
            }
            target=st.start=io.now();
            if (p.mode=="time") deadline=target+p.limit;
            minstd_rand rng(static_cast<unsigned>(fmod(target,4294967295.0)));
            for (;;) {
                ++st.round;
                auto before=io.now();
                int n=0;
                for (const auto& step:p.steps) {
                    guard();
                    st.row=n++;
                    if (step.pause) {
                        st.label="第 "+to_string(n)+" 步 暂停";
                        target=max(target,io.now());
                        sleep(double(step.pause),true);
                    } else if (!p.events.count(step.id)) {
                        throw runtime_error("事件组「"+p.name+"」第 "+to_string(n)+" 步失败，找不到事件 ID "+to_string(step.id));
                    } else event(p.events.at(step.id),n);
                }
                guard();
                if (p.mode=="count" && st.round>=p.count) {
                    st.label="已完成";
                    break;
                }
                st.label=p.group ? "事件组轮间等待" : "轮间等待";
                target=io.now();
                auto jitter=p.jitter ? uniform_int_distribution<long long>(-p.jitter,p.jitter)(rng) : 0;
                auto gap=max(0.,double(p.interval)+jitter);
                if (p.mode!="count" || p.count>100) gap=max(gap,before+2-target);
                sleep(gap,true);
            }
        } catch (const Stopped& end) { st.label=end.why; }
          catch (const exception& ex) { st.error=ex.what(); st.label="执行失败"; }
        for (auto it=held.rbegin();it!=held.rend();++it) {
            try { io.send(**it,true); }
            catch (const exception& ex) { st.error+=string("\n释放失败，请手动松开按键：")+ex.what(); }
        }
        held.clear();
        st.until=0;
        publish();
    }
};


struct Binding {
    int mods=0,vk=0;
    Binding()=default;
    explicit Binding(const J& v) {
        if (v.empty()) return;
        mods=v.at(0); vk=v.at(1);
        if (mods<0 || mods>15 || vk<1 || vk>254) throw runtime_error("快捷键无效");
    }
    bool operator==(const Binding&) const=default;
};
using Bindings=array<Binding,2>;

int modifier(int k) {
    switch(k) {
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return MOD_SHIFT;
    case VK_MENU: case VK_LMENU: case VK_RMENU: return MOD_ALT;
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return MOD_CONTROL;
    case VK_LWIN: case VK_RWIN: return MOD_WIN;
    default: return 0;
    }
}
struct Sample {
    Action a;
    long long time;
    bool control=false;
};
struct Capture {
    bool buttons=false,move=false,wheel=false,keyboard=false;
};
struct Filter {
    array<bool,256> down{},blocked{},skip{};
    Bindings hotkeys;
    int initialTrigger=0;
    void seed(bool recordingKeys) {
        for (int k=1;k<=254;++k) {
            if (k==VK_SHIFT || k==VK_CONTROL || k==VK_MENU) continue;
            if (!recordingKeys && !modifier(k) && hotkeys[0].vk!=k && hotkeys[1].vk!=k) continue;
            if (GetAsyncKeyState(k)<0) down[k]=skip[k]=true;
        }
    }
    int key(int vk,bool up) {
        bool repeated=down[vk];
        down[vk]=!up;
        if (blocked[vk] || skip[vk]) {
            // Suppress trigger auto-repeat but let its original release through.
            bool handled=blocked[vk] || (!up && vk==initialTrigger);
            if (up) blocked[vk]=skip[vk]=false;
            return handled ? -2 : -1;
        }
        if (!repeated && !up) for (int i=0;i<2;++i) {
            if (vk!=hotkeys[i].vk) continue;
            int mask=0;
            for (int k=1;k<255;++k) if (down[k]) mask|=modifier(k);
            if (mask==hotkeys[i].mods) { blocked[vk]=true; return i+1; }
        }
        return 0;
    }
};
struct Session {
    HWND owner{},bar{};
    HANDLE stop{};
    Capture cap;
    bool record=false;
#ifdef ENGINE_TEST
    bool timingOnly=false;
    bool testOwn=false;
    int lookups=0;
#endif
    atomic_bool muted=false, failed=false;
    Filter filter;
    thread pump;
    DWORD tid=0;
    mutex startup;
    bool ready=false;
    condition_variable cv;
    DWORD error=0;

    // Single producer (LL callbacks), single consumer (the UI timer).
    vector<Sample> samples;
    atomic<unsigned> head=0,tail=0;
    bool finishing=false;
    vector<Sample> pending;
    array<bool,256> ignored{},externalKeys{};
    unsigned localButtons=0,externalButtons=0;
    long long last=-1;
    atomic<long long> cutoff=0;
    vector<Action> heldInputs;
    bool ambiguous=false;
    void stopClock(){
        long long unset=0;
        cutoff.compare_exchange_strong(unset,stamp());
    }
    static thread_local Session* current;

    ~Session() { close(); }
    void close() {
        if (pump.joinable()) {
            PostThreadMessageW(tid,WM_QUIT,0,0);
            pump.join();
        }
    }
    void finish(bool bad=false) {
        if (bad) failed=true;
        if (finishing) return;
        stopClock();
        finishing=true;
        if (record) PostMessageW(owner,recordDone,0,0);
        else SetEvent(stop);
    }
    static long long stamp() {
        return chrono::duration_cast<chrono::microseconds>(chrono::steady_clock::now().time_since_epoch()).count();
    }
    void push(Action a, bool control=false, long long time=stamp()) {
        if (finishing || cutoff.load(memory_order_relaxed) || muted.load(memory_order_relaxed)) return;
        auto pos=head.load(memory_order_relaxed);
        if (pos-tail.load(memory_order_acquire)>=samples.size()) { finish(true); return; }
        samples[pos%samples.size()]={a,time,control};
        head.store(pos+1,memory_order_release);
    }
    bool keyboard(const KBDLLHOOKSTRUCT& k) {
        if (k.flags&LLKHF_INJECTED || k.dwExtraInfo==tag || !k.vkCode || k.vkCode>=255) return false;
        bool up=(k.flags&LLKHF_UP)!=0;
        bool wasDown=filter.down[k.vkCode];
        int cmd=filter.key(k.vkCode,up);
        if (cmd<0) return cmd==-2;
        if (cmd>0) {
            if (record) {
                if (cap.keyboard) push({},true);
                if (cmd==1 && !muted) finish();
            } else if (cmd==2) finish();
            return true;
        }
        if (record && cap.keyboard && !muted) {
            // A focus change must not turn a local press into an external release.
            if(!up&&!wasDown)externalKeys[k.vkCode]=!inProcess(GetForegroundWindow());
            if(!externalKeys[k.vkCode])return false;
            if(up)externalKeys[k.vkCode]=false;
            Action a;
            a.type=up ? KeyUp : KeyDown;
            a.vk=k.vkCode; a.scan=k.scanCode; a.extended=(k.flags&LLKHF_EXTENDED)!=0;
            push(a);
        }
        return false;
    }
    bool own(POINT p,bool freeMove=false) {
#ifdef ENGINE_TEST
        ++lookups;
        return testOwn;
#else
        // The hook thread has no application windows. For ordinary moves
        // outside our two windows avoid a desktop hit test entirely.
        if(freeMove) {
            auto contains=[&](HWND w){
                RECT r;
                return w && GetWindowRect(w,&r) && PtInRect(&r,p) && IsWindowVisible(w);
            };
            if(!contains(owner)&&!contains(bar))return false;
        }
        return inProcess(WindowFromPoint(p));
#endif
    }
    void mouse(WPARAM msg,const MSLLHOOKSTRUCT& m) {
        if (m.flags&LLMHF_INJECTED || m.dwExtraInfo==tag || muted || finishing) return;
        if (msg==WM_MOUSEMOVE && !cap.move) return;
        auto time=stamp();
        Action a;
        a.x=m.pt.x; a.y=m.pt.y;
        if (msg==WM_MOUSEMOVE) {
            if (!externalButtons && (localButtons || own(m.pt,true))) return;
            a.type=Move;
        } else if (msg==WM_MOUSEWHEEL || msg==WM_MOUSEHWHEEL) {
            if (!cap.wheel || own(m.pt)) return;
            a.type=Wheel; a.horizontal=msg==WM_MOUSEHWHEEL;
            a.delta=static_cast<short>(HIWORD(m.mouseData));
            if (!a.delta) return;
        } else {
            if (!cap.buttons && !cap.move) return;
            switch(msg) {
            case WM_LBUTTONDOWN: case WM_LBUTTONUP: a.vk=VK_LBUTTON; break;
            case WM_RBUTTONDOWN: case WM_RBUTTONUP: a.vk=VK_RBUTTON; break;
            case WM_MBUTTONDOWN: case WM_MBUTTONUP: a.vk=VK_MBUTTON; break;
            case WM_XBUTTONDOWN: case WM_XBUTTONUP: a.vk=HIWORD(m.mouseData)==XBUTTON1?VK_XBUTTON1:VK_XBUTTON2; break;
            default: return;
            }
            a.type=msg==WM_LBUTTONDOWN || msg==WM_RBUTTONDOWN || msg==WM_MBUTTONDOWN || msg==WM_XBUTTONDOWN ? Down : Up;
            // Decide at press time. A popup can disappear even before the
            // next up, and a captured drag may cross another process.
            unsigned bit=1u<<a.vk;
            if(a.type==Down){
                if(own(m.pt)){localButtons|=bit;return;}
                externalButtons|=bit;
            } else {
                localButtons&=~bit;
                if(!(externalButtons&bit))return;
                externalButtons&=~bit;
            }
            if (!cap.buttons) return;
        }
        push(a,false,time);
    }
    static LRESULT CALLBACK keyProc(int code,WPARAM w,LPARAM l) {
#ifdef ENGINE_TEST
        if (current->timingOnly) return CallNextHookEx(nullptr,code,w,l);
#endif
        if (code==HC_ACTION && current->keyboard(*reinterpret_cast<const KBDLLHOOKSTRUCT*>(l))) return 1;
        return CallNextHookEx(nullptr,code,w,l);
    }
    static LRESULT CALLBACK mouseProc(int code,WPARAM w,LPARAM l) {
#ifdef ENGINE_TEST
        if (current->timingOnly) return CallNextHookEx(nullptr,code,w,l);
#endif
        if (code==HC_ACTION) current->mouse(w,*reinterpret_cast<const MSLLHOOKSTRUCT*>(l));
        return CallNextHookEx(nullptr,code,w,l);
    }
    void start() {
        bool needMouse=record && (cap.buttons || cap.wheel || cap.move);
        bool needKeys=(record && (cap.keyboard || filter.hotkeys[0].vk)) || filter.hotkeys[1].vk;
        if (!needMouse && !needKeys) return;
        if (needMouse && cap.move)bar=FindWindowW(L"MacroTool.Bar",nullptr);
        if (record) samples.resize(65536);
        pump=thread([this,needMouse,needKeys]{
            current=this;
            tid=GetCurrentThreadId();
            MSG msg{};
            PeekMessageW(&msg,nullptr,0,0,PM_NOREMOVE);
            HMODULE mod=GetModuleHandleW(nullptr);
            HHOOK kb=needKeys ? SetWindowsHookExW(WH_KEYBOARD_LL,keyProc,mod,0) : nullptr;
            if (needKeys && !kb) error=GetLastError();
#ifdef ENGINE_TEST
            if (!timingOnly)
#endif
                if (kb) filter.seed(record && cap.keyboard);
            HHOOK ms=needMouse ? SetWindowsHookExW(WH_MOUSE_LL,mouseProc,mod,0) : nullptr;
            if (needMouse && !ms) error=GetLastError();
            { lock_guard lock(startup); ready=true; }
            cv.notify_one();
            if (!error) {
                int rc;
                while ((rc=GetMessageW(&msg,nullptr,0,0))>0) DispatchMessageW(&msg);
                if (rc<0) finish(true);
            }
            if (kb) UnhookWindowsHookEx(kb);
            if (ms) UnhookWindowsHookEx(ms);
            current=nullptr;
        });
        unique_lock lock(startup);
        cv.wait(lock,[&]{return ready;});
        if (error) throw runtime_error("无法安装输入监听 ("+to_string(error)+")，请检查桌面权限");
    }
    // Consumer state spans all UI drains but belongs to one recording only.
    void append(const Sample& s,J& out) {
        const auto& input=s.a;
        if(input.type==Move){
            for(auto& button:heldInputs)if(!button.key()){
                button.x=input.x;button.y=input.y;
            }
        }else if(input.type!=Wheel){
            auto it=find_if(heldInputs.begin(),heldInputs.end(),[&](const Action& key){return key.id()==input.id();});
            if(input.down()){
                if(it==heldInputs.end())heldInputs.push_back(input);
            }else if(it!=heldInputs.end())heldInputs.erase(it);
            else ambiguous=true;
        }
        if (last>=0 && s.time>last) out.push_back({{"type","wait"},{"duration_us",s.time-last}});
        last=s.time;
        const auto& a=s.a;
        if (a.key()) {
            out.push_back({{"type",a.down()?"key_down":"key_up"},{"vk",a.vk},{"scan",a.scan},{"extended",a.extended}});
        } else {
            J r={{"x",a.x},{"y",a.y}};
            if (a.type==Move) r["type"]="move";
            else if (a.type==Wheel) {
                r["type"]="wheel"; r["delta"]=a.delta; r["horizontal"]=a.horizontal;
            } else {
                r["type"]=a.down()?"down":"up"; r["button"]=button(a.vk).name;
            }
            out.push_back(move(r));
        }
    }
    void flush(J& out,bool control) {
        for (const auto& s:pending) {
            if (control && s.a.type==KeyDown) ignored[s.a.vk]=true;
            else append(s,out);
        }
        pending.clear();
    }
    J drain(bool final) {
        J out=J::array();
        auto end=head.load(memory_order_acquire);
        while (tail.load(memory_order_relaxed)!=end) {
            auto idx=tail.load(memory_order_relaxed);
            auto s=samples[idx%samples.size()];
            tail.store(idx+1,memory_order_release);
            const auto& a=s.a;
            if (s.control) { flush(out,true); continue; }
            if (ignored[a.vk]) {
                if (!a.down()) ignored[a.vk]=false;
                continue;
            }
            // Delay bare modifiers until it is known whether they belong to a control chord.
            if ((a.type==KeyDown && modifier(a.vk)) || (!pending.empty() && a.type==Move)) {
                pending.push_back(s);
            } else {
                flush(out,false);
                append(s,out);
            }
        }
        if(final){
            flush(out,false);
            long long endTime=cutoff.load();
            if(!endTime)endTime=stamp();
            while(!heldInputs.empty()&&!ambiguous){
                auto release=heldInputs.back();
                release.type=release.key()?KeyUp:Up;
                append({release,max(last,endTime)},out);
            }
        }
        return out;
    }
};
thread_local Session* Session::current=nullptr;

wstring seconds(double ms) {
    auto t=static_cast<unsigned long long>(min(1e17,max(0.,ms))/100);
    return to_wstring(t/10)+L"."+to_wstring(t%10)+L" 秒";
}
} // namespace


struct Engine::State {
    HWND hwnd=nullptr;
    Bindings active{},configured{};
    bool muted=false, initialized=false;
    unique_ptr<Session> input;
    unique_ptr<Plan> plan;
    Desktop desktop{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
    unique_ptr<Player> player;
    thread worker;
    atomic_bool done=false;
    Progress last;
    ~State() { if (desktop.cancel) CloseHandle(desktop.cancel); }

    void unbind() {
        for (int i=0;i<2;++i) if (active[i].vk) UnregisterHotKey(hwnd,i+1);
        active={};
    }
    wstring install(Bindings keys) {
        unbind();
        wstring issues;
        for (int i=0;i<2;++i) {
            auto k=keys[i];
            if (!k.vk) continue;
            if (RegisterHotKey(hwnd,i+1,k.mods|MOD_NOREPEAT,k.vk)) {
                active[i]=k;
            } else {
                issues+=i==0 ? L"录制" : L"执行";
                issues+=L"快捷键已被占用或受系统限制 (VK "+to_wstring(k.vk)+L")\n";
            }
        }
        return issues;
    }
    wstring restore() {
        if (muted || input) return {};
        return install(configured);
    }
    void listen(bool recording, Capture cap={}, int trigger=0) {
        if (input || worker.joinable() || muted) throw runtime_error("已有任务进行中");
        if (!desktop.cancel) throw runtime_error("无法创建停止信号");
        ResetEvent(desktop.cancel);
        auto fresh=make_unique<Session>();
        fresh->owner=hwnd;
        fresh->record=recording;
        fresh->stop=desktop.cancel;
        fresh->filter.hotkeys=active;
        fresh->filter.initialTrigger=trigger;
        fresh->cap=cap;
#ifdef ENGINE_TEST
        // Tests call the filter directly; installed hooks must never read real input.
        fresh->timingOnly=true;
#endif
        fresh->start();
        unbind();
        input=move(fresh);
    }
};
Engine::Engine():state(make_unique<State>()) {}
Engine::~Engine() { shutdown(); }
void Engine::init(HWND hwnd) { state->hwnd=hwnd; }
void Engine::shutdown() {
    auto& s=*state;
    stop();
    if (s.worker.joinable()) s.worker.join();
    s.input.reset();
    s.player.reset();
    s.plan.reset();
    s.unbind();
}
wstring Engine::bind(const J& keys) {
    auto& s=*state;
    if (s.input) return L"请先停止任务";
    Bindings proposed{ Binding(keys.at("record")), Binding(keys.at("play")) };
    if (proposed[0].vk && proposed[0]==proposed[1]) return L"录制与执行快捷键不能相同";
    auto issues=s.install(proposed);
    if (issues.empty() || !s.initialized) {
        s.configured=proposed;
        s.initialized=true;
    } else s.install(s.configured);
    if (s.muted) s.unbind();
    return issues;
}
bool Engine::hotkey(WPARAM id) { return id==1; }
void Engine::mute(bool m) {
    auto& s=*state;
    s.muted=m;
    if (s.input) s.input->muted=m;
    if (m) s.unbind();
    else s.restore();
}
void Engine::record(const J& c) {
    Capture cap{c.at("buttons").get<bool>(),c.at("move").get<bool>(),c.at("wheel").get<bool>(),c.at("keyboard").get<bool>()};
    if (!cap.buttons && !cap.move && !cap.wheel && !cap.keyboard)
        throw runtime_error("请至少启用一种输入捕获");
    state->listen(true,cap);
}
J Engine::drain() {
    auto& input=state->input;
    return input && input->record ? input->drain(false) : J::array();
}
J Engine::endRecord(wstring& warning) {
    auto& s=*state;
    if (!s.input || !s.input->record) return J::array();
    auto rec=move(s.input);
    rec->stopClock();
    rec->close();
    warning=s.restore();
    if (rec->failed) warning+=L"监听中断或输入过载，请检查本次录制的末尾动作";
    auto result=rec->drain(true);
    if(rec->ambiguous)warning+=L"输入按下与抬起身份不一致，已保留原始动作，请检查配对。";
    return result;
}
wstring Engine::check(const J& item,const J& events) { return wide(prepare(item,events).missing); }
void Engine::play(const J& item,const J& events,bool fromHotkey) {
    auto& s=*state;
    if (s.input || s.worker.joinable()) throw runtime_error("已有任务进行中");
    s.plan=make_unique<Plan>(prepare(item,events));
    s.player=make_unique<Player>(*s.plan,s.desktop);
    auto trigger=fromHotkey?s.active[1]:Binding{};
    s.listen(false,{},trigger.vk);
    s.done=false;
    try {
        s.worker=thread([&s,trigger]{
            auto period=timeBeginPeriod(1)==TIMERR_NOERROR;
            s.player->run(trigger.vk,trigger.mods);
            if (period) timeEndPeriod(1);
            s.done.store(true,memory_order_release);
        });
    } catch (...) {
        s.input.reset();
        s.restore();
        throw;
    }
}
void Engine::stop() {
    if (state->desktop.cancel) SetEvent(state->desktop.cancel);
}
Progress Engine::endPlay() {
    auto& s=*state;
    if(!s.worker.joinable())return s.last;
    stop();
    s.worker.join();
    return progress();
}
Progress Engine::progress() {
    auto& s=*state;
    if (!s.input || s.input->record) return s.last;
    bool finished=s.done.load(memory_order_acquire);
    Snapshot v=s.player->get();
    Progress output{!finished,v.row,wide(v.label),wide(v.error)};
    if (finished) {
        if(s.worker.joinable())s.worker.join();
        s.input.reset();
        s.player.reset();
        s.plan.reset();
        output.error+=s.restore();
        s.last=output;
    } else {
        auto now=s.desktop.now();
        if (v.until>0) output.text+=L" "+seconds(v.until-now);
        if (v.start>0) output.text=L"第 "+to_wstring(v.round)+L" 轮 · "+output.text+L" · "+seconds(now-v.start);
        output.text=wide(s.plan->name)+L" · "+output.text;
    }
    return output;
}


#ifdef ENGINE_TEST
#include <cassert>
void engine_unit_tests() {
    HANDLE cancel=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    assert(cancel);
    // Time only installation and pump readiness. Neither callback examines its packet.
    for (int n=0;n<6;++n) {
        Session timing;
        timing.timingOnly=true;
        timing.record=true;
        timing.cap={true,true,true,true};
        auto t=Session::stamp();
        timing.start();
        auto ready=Session::stamp();
        timing.close();
        assert(timing.head==0);
        printf("No-op hook install + queue + thread %d: %lld us, teardown %lld us\n",n+1,ready-t,Session::stamp()-ready);
    }
    {
        Engine e;
        for (int i=0;i<4;i++) {
            e.record({{"move",false},{"keyboard",true},{"wheel",true},{"buttons",true}});
            Action a{KeyDown,0,0,65+i,30+i};
            e.state->input->push(a);
            auto first=e.drain();
            assert(first.size()==1 && first[0]["type"]=="key_down" && first[0]["vk"]==65+i);
            a.type=KeyUp;
            e.state->input->push(a);
            wstring warning;
            if(i==3)e.state->input->failed=true;
            auto last=e.endRecord(warning);
            assert(warning.empty()==(i!=3));
            assert(last.back()["type"]=="key_up" && last.back()["vk"]==65+i);
            assert(e.drain().empty() && !e.state->input);
        }
    }
    for (int cycle=0;cycle<4;++cycle) {
        Session s;
        s.samples.resize(65536);
        s.record=true;
        s.cap={true,cycle%2!=0,true,true};
        MSLLHOOKSTRUCT m{};
        m.pt={-30+cycle,170};
        s.mouse(WM_LBUTTONDOWN,m);
        m.pt.x+=10;
        s.mouse(WM_MOUSEMOVE,m);
        m.pt.y+=10;
        s.mouse(WM_LBUTTONUP,m);
        m.mouseData=MAKELONG(0,-120);
        s.mouse(WM_MOUSEWHEEL,m);
        m.mouseData=MAKELONG(0,120);
        s.mouse(WM_MOUSEHWHEEL,m);
        auto rows=s.drain(false);
        J inputs=J::array();
        for (auto& a:rows) if (a["type"]!="wait") inputs.push_back(a);
        assert(inputs.size()==size_t(4+cycle%2));
        assert(inputs[0]["type"]=="down" && inputs[0]["x"]==-30+cycle);
        assert(inputs[1+cycle%2]["type"]=="up");
        assert(inputs[2+cycle%2]["delta"]==-120 && inputs.back()["horizontal"]==true);
        KBDLLHOOKSTRUCT key{};
        key.vkCode=VK_F8;
        s.filter.hotkeys[0]={};
        s.filter.hotkeys[0].vk=VK_F8;
        key.flags=LLKHF_INJECTED;
        assert(!s.keyboard(key) && !s.finishing);
        key.flags=0;
        assert(s.keyboard(key) && s.finishing);
        assert(s.drain(true).empty());
    }
    {
        Session s;
        s.stop=cancel;
        s.filter.hotkeys[1].vk=VK_F8;
        s.filter.hotkeys[1].mods=MOD_CONTROL;
        KBDLLHOOKSTRUCT key{};
        key.vkCode=VK_LCONTROL;
        assert(!s.keyboard(key));
        key.vkCode=VK_F8;
        key.flags=LLKHF_INJECTED;
        assert(!s.keyboard(key) && !s.finishing);
        key.flags=0;
        assert(s.keyboard(key) && WaitForSingleObject(cancel,0)==WAIT_OBJECT_0);
        ResetEvent(cancel);
        s.finishing=false;
        assert(s.keyboard(key) && !s.finishing);
        key.flags=LLKHF_UP;
        assert(s.keyboard(key));
        key.flags=0;
        assert(s.keyboard(key) && s.finishing);
    }
    {
        // A popup dismisses itself on down and reveals MacroTool before drain.
        Session s;
        s.samples.resize(256);
        s.cap={true,true,true,false};
        MSLLHOOKSTRUCT m{};
        m.pt={-500,320};
        s.mouse(WM_LBUTTONDOWN,m);
        s.testOwn=true;
        m.pt.x=20;
        s.mouse(WM_MOUSEMOVE,m);
        s.mouse(WM_LBUTTONUP,m);
        auto rows=s.drain(false);
        vector<string> types;
        for(auto& a:rows)if(a["type"]!="wait")types.push_back(a["type"]);
        assert(types==vector<string>({"down","move","up"}) && s.lookups==1);
        // A main window or floating stop button vanishes before we drain.
        s.mouse(WM_LBUTTONDOWN,m);
        s.testOwn=false;
        s.mouse(WM_MOUSEMOVE,m);
        s.mouse(WM_LBUTTONUP,m);
        assert(s.drain(true).empty() && s.lookups==2);
        // Ownership and original timestamps survive a UI timer tick mid-drag.
        s.cap.move=false;
        s.mouse(WM_RBUTTONDOWN,m);
        auto down=s.drain(false);
        assert(!down.empty() && down.back()["type"]=="down");
        auto before=s.last;
        s.testOwn=true;
        for(int i=0;i<10000;++i)s.mouse(WM_MOUSEMOVE,m);
        s.mouse(WM_RBUTTONUP,m);
        auto after=s.samples[s.head.load()-1].time;
        auto up=s.drain(true);
        assert(up.size()==2 && up[0]["duration_us"]==after-before && up[1]["type"]=="up");
        assert(s.lookups==3);
        m.mouseData=MAKELONG(0,120);
        s.mouse(WM_MOUSEWHEEL,m);
        s.testOwn=false;
        s.mouse(WM_MOUSEWHEEL,m);
        s.testOwn=true;
        auto wheel=s.drain(true);
        assert(wheel.back()["type"]=="wheel" && s.lookups==5);
        puts("Press-time attribution: window change, own stop/hidden, cross-window drag, wheel OK");
    }
    {
        Session s;
        s.stop=cancel;
        ResetEvent(cancel);
        auto& f=s.filter;
        f.hotkeys[1].vk=VK_F8;
        f.hotkeys[1].mods=MOD_CONTROL;
        f.initialTrigger=VK_F8;
        f.down[VK_RCONTROL]=f.skip[VK_RCONTROL]=f.down[VK_F8]=f.skip[VK_F8]=true;
        KBDLLHOOKSTRUCT k{};k.vkCode=VK_F8;
        assert(s.keyboard(k) && !s.finishing);
        k.flags=LLKHF_UP;
        assert(!s.keyboard(k) && !s.finishing);
        k.flags=0;
        assert(s.keyboard(k) && WaitForSingleObject(cancel,0)==WAIT_OBJECT_0);
        ResetEvent(cancel);
    }
    {
        Session s;
        s.samples.resize(65536);
        Action mod; mod.type=KeyDown; mod.vk=VK_LCONTROL;
        Action key; key.type=KeyDown; key.vk=65;
        s.push(mod); s.push(key); key.type=KeyUp; s.push(key);
        mod.type=KeyUp; s.push(mod);
        mod.type=KeyDown; s.push(mod); s.push({},true);
        mod.type=KeyUp; s.push(mod);
        auto rows=s.drain(false);
        int n=0;
        for (const auto& a:rows) n+=a.contains("vk");
        assert(n==4);
        s.cap={true,true,true,true};
        MSLLHOOKSTRUCT m{};
        auto begin=Session::stamp();
        s.mouse(WM_LBUTTONDOWN,m);
        for (int i=0;i<10000;++i) {
            m.pt.x=i;
            s.mouse(WM_MOUSEMOVE,m);
        }
        s.mouse(WM_LBUTTONUP,m);
        auto queued=Session::stamp();
        assert(s.lookups==1);
        rows=s.drain(true);
        int x=0;
        for (const auto& a:rows) if (a["type"]=="move") assert(a.at("x")==x++);
        assert(x==10000 && rows.back()["type"]=="up" && s.drain(true).empty());
        printf("Recording: four sessions; synthetic 10000-move drag, one hit test, queued in %lld us, verified in %lld us total\n",queued-begin,Session::stamp()-begin);
    }
    struct Fake final: Desktop {
        explicit Fake(HANDLE c):Desktop(c) { ResetEvent(cancel); }
        double time=0;
        int stopWait=-1, waits=0, released=0;
        bool physical=false;
        vector<int> starts;
        vector<tuple<double,Type,Key,bool,int,int,int,bool>> trace;
        double now() const override { return time; }
        void wait(double delay) override {
            if (++waits==stopWait) SetEvent(cancel);
            else time+=delay;
        }
        bool held(const Action&) const override { return physical; }
        void send(const Action& a,bool release) override {
            trace.emplace_back(time,a.type,a.id(),release,a.x,a.y,a.delta,a.horizontal);
            if (release) ++released;
            else if (a.down()) starts.push_back(int(time));
        }
        Snapshot run(const Plan& p) {
            Player player(p,*this); player.run(); return player.get();
        }
    };
    J r={{"mode","count"},{"speed",1},{"count",2},{"interval_ms",500},{"jitter_ms",0},{"countdown_ms",0},{"duration_ms",120}};
    J events=J::array(),steps=J::array();
    for (int i=1;i<=3;++i) {
        J down={{"type","key_down"},{"vk",i==1?VK_LCONTROL:65+i},{"scan",i},{"extended",false}};
        J up=down; up["type"]="key_up";
        J wait={{"type","wait"},{"duration_us",i*100000}};
        events.push_back({{"id",100+i},{"name",to_string(i)},{"actions",J::array({down,wait,up})}});
    }
    for (int i:{101,0,101,0,102,103}) {
        if (i) steps.push_back({{"type","event"},{"event_id",i}});
        else steps.push_back({{"type","pause"},{"duration_ms",1000}});
    }
    J group={{"name","test"},{"steps",steps},{"run",r}};
    auto p=prepare(group,events,true);
    {
        Fake f(cancel);
        assert(f.run(p).error.empty());
        assert(f.starts==vector<int>({0,1100,2200,2400,3200,4300,5400,5600}) && f.time==5900);
        p.count=1; p.speed=2;
        Fake fast(cancel); fast.run(p); assert(fast.time==2350);
        auto changed=events; changed[1]["id"]=902;
        auto missing=prepare(group,changed,true);
        Fake stop(cancel);
        auto result=stop.run(missing);
        assert(result.row==4 && result.error.find("102")!=string::npos && stop.starts.size()==2);
        changed[1]["id"]=102;
        changed[1]["name"]="replacement";
        changed[1]["actions"][1]["duration_us"]=250000;
        Fake recovered(cancel);
        assert(recovered.run(prepare(group,changed,true)).error.empty() && recovered.time==6000);
    }
    {
        Session s;s.record=true;s.cap.keyboard=true;s.samples.resize(32);
        s.filter.hotkeys[0].mods=MOD_CONTROL;s.filter.hotkeys[0].vk=VK_F7;
        s.filter.down[VK_LCONTROL]=true;
        Action ctrl{KeyDown,0,0,VK_LCONTROL,29},c{KeyDown,0,0,'C',46};
        s.push(ctrl,false,1000);s.push(c,false,1200);c.type=KeyUp;s.push(c,false,1450);
        auto data=s.drain(false);
        KBDLLHOOKSTRUCT k{};k.vkCode=VK_F7;assert(s.keyboard(k)&&s.finishing);
        s.cutoff=1750;
        auto tail=s.drain(true);assert(tail.size()==2&&tail[0]["duration_us"]==300&&tail[1]["scan"]==29);
        data.insert(data.end(),tail.begin(),tail.end());
        assert(data.size()==7&&summarize(data)[0].value==L"Ctrl + C");
        J item=events[0];item["run"]=r;item["run"]["count"]=1;item["actions"]=data;
        Fake f(cancel);assert(f.run(prepare(item,events,true)).error.empty());
        assert(f.trace.size()==4&&f.released==0&&abs(f.time-.75)<.0001);
        Session pure;pure.samples.resize(8);pure.push(ctrl);pure.push({},true);
        assert(pure.drain(true).empty());
        Session drag;drag.samples.resize(16);
        drag.push({Down,-20,50,VK_LBUTTON},false,5);
        drag.push({Move,-100,82},false,10);
        c.type=KeyDown;c.extended=true;drag.push(c,false,15);drag.push(c,false,20);
        auto start=drag.drain(false);drag.cutoff=30;
        auto end=drag.drain(true);
        assert(start.size()==7&&end.size()==3&&end[0]["duration_us"]==10&&end[1]["extended"]==true);
        assert(end[2]["type"]=="up"&&end[2]["x"]==-100&&end[2]["y"]==82);
        assert(drag.drain(true).empty());
        Session singleKey;singleKey.samples.resize(4);singleKey.push(c,false,100);singleKey.cutoff=131;
        auto only=singleKey.drain(true);assert(only.size()==3&&only[1]["duration_us"]==31);
    }
    J single=events[0]; single["run"]=r;
    single["actions"].push_back({{"type","wait"},{"duration_us",900000}});
    for (const auto& a:events[0]["actions"]) single["actions"].push_back(a);
    {
        J example=single;
        auto& data=example["actions"];data=J::array();
        for(int code:{162,67,-67,86,-86,-162,160,72,-72,-160,73,-73,13,-13,65,65,-65}){
            data.push_back({{"type",code>0?"key_down":"key_up"},{"vk",abs(code)},{"scan",0},{"extended",false}});
            data.push_back({{"type","wait"},{"duration_us",12345}});
        }
        for(int code:{65,83,-65,68,-83,-68}){
            data.push_back({{"type",code>0?"key_down":"key_up"},{"vk",abs(code)},{"scan",0},{"extended",false}});
            data.push_back({{"type","wait"},{"duration_us",22111}});
        }
        data.push_back({{"type","key_down"},{"vk",162},{"scan",29},{"extended",false}});
        for(int delta:{30,30,-120,-120}){
            data.push_back({{"type","wait"},{"duration_us",32001}});
            data.push_back({{"type","wheel"},{"x",80},{"y",60},{"delta",delta},{"horizontal",false}});
        }
        data.push_back({{"type","key_up"},{"vk",162},{"scan",29},{"extended",false}});
        auto before=data.dump();
        Fake first(cancel);assert(first.run(prepare(example,events,true)).error.empty());
        for(int i=0;i<3;++i){
            auto spans=summarize(data);
            assert(spans.size()<data.size());
            for(auto& s:spans)assert(!describe(data,s).empty());
            for(int j=0;j<int(data.size());++j)assert(!describe(data,{j,j+1,{}}).empty());
        }
        Fake second(cancel);assert(second.run(prepare(example,events,true)).error.empty());
        assert(before==data.dump()&&first.trace.size()>=23&&first.trace==second.trace&&first.time==second.time);
    }
    auto e=prepare(single,events,true);
    {
        struct TriggerTest: Desktop {
            explicit TriggerTest(HANDLE c):Desktop(c){ResetEvent(c);}
            double time=0, first=-1;
            int modifier=0;
            bool reverse=false,cancelOnWait=false;
            double now() const override{return time;}
            bool pressed(int vk) const override{
                if (modifier) return vk==modifier && time<40;
                if (vk==VK_F8) return time<(reverse?80:24);
                if (vk==VK_LCONTROL) return time<20;
                if (vk==VK_RCONTROL) return time<(reverse?24:80);
                return false;
            }
            bool held(const Action&) const override{return false;}
            void wait(double ms) override{
                time+=ms;
                if(cancelOnWait)SetEvent(cancel);
            }
            void send(const Action& a,bool release) override {
                assert(!release);
                if(first<0){assert(a.vk=='A');first=time;}
            }
        };
        auto trial=e;
        trial.count=1;trial.delay=100;
        auto& seq=trial.events.at(1).actions;
        seq={{KeyDown,0,0,'A'},{KeyUp,0,0,'A'}};
        for(bool reverse:{false,true}){
            TriggerTest io(cancel);io.reverse=reverse;
            Player player(trial,io);player.run(VK_F8,MOD_CONTROL);
            assert(io.first==180 && player.get().error.empty());
            printf("Ctrl+F8 reverse=%d first A at %.0f ms (expected 180 ms)\n",reverse,io.first);
        }
        trial.delay=0;
        TriggerTest immediate(cancel);
        Player(trial,immediate).run(VK_F8,MOD_CONTROL);
        assert(immediate.first==80);
        for(int key:{VK_LCONTROL,VK_RCONTROL,VK_LMENU,VK_RMENU,VK_LSHIFT,VK_RSHIFT,VK_LWIN,VK_RWIN}){
            TriggerTest side(cancel);side.modifier=key;
            Player(trial,side).run(VK_F8,modifier(key));
            assert(side.first==40);
        }
        TriggerTest button(cancel);
        Player(trial,button).run();
        assert(button.first==0);
        TriggerTest abort(cancel);abort.cancelOnWait=true;
        Player stopped(trial,abort);stopped.run(VK_F8,MOD_CONTROL);
        assert(stopped.get().label=="已停止" && abort.first<0);
        ResetEvent(cancel);
    }
    e.interval=3000; e.speed=2;
    Fake test(cancel); test.run(e);
    assert(test.time==4100 && test.starts[2]==3550);
    e.speed=1; e.events.at(1).actions.resize(3);
    auto& actions=e.events.at(1).actions;
    actions[1].micros=60000000;
    Fake ctrl(cancel); ctrl.stopWait=1; ctrl.run(e);
    assert(ctrl.released==1 && ctrl.starts.size()==1);
    actions[0]={Down,2,2,VK_LBUTTON}; actions[2]={Up,2,2,VK_LBUTTON};
    Fake drag(cancel); drag.stopWait=1; drag.run(e);
    assert(drag.released==1);
    Fake prior(cancel);
    prior.physical=true;
    assert(!prior.run(e).error.empty() && prior.released==0 && prior.starts.empty());
    e.mode="time";
    Fake limited(cancel); limited.run(e);
    assert(limited.time==120 && limited.released==1);
    e.mode="count"; actions[1].micros=100;
    Fake gap(cancel); gap.stopWait=2; gap.run(e);
    assert(gap.starts.size()==1 && gap.released==0);
    Fake pause(cancel); pause.stopWait=2; pause.run(p);
    assert(pause.starts.size()==1 && pause.released==0);
    printf("Fake clock: event 4100 ms, group 5900/2350 ms; cancellation and ownership checks passed\n");
    // Real clock, no OS input: use exactly the same scheduler with a passive sink.
    struct Passive final: Desktop {
        using Desktop::Desktop;
        bool held(const Action&) const override { return false; }
        void send(const Action&,bool) override {}
    } io(cancel);
    ResetEvent(cancel);
    p.count=2; p.speed=1;
    Player wall(p,io);
    bool fine=timeBeginPeriod(1)==TIMERR_NOERROR;
    auto start=io.now();
    wall.run();
    auto elapsed=io.now()-start;
    if (fine) timeEndPeriod(1);
    assert(wall.get().error.empty() && elapsed>=5899 && elapsed<6700);
    printf("Two rounds with passive sink (wall clock): %.2f ms\n",elapsed);
    CloseHandle(cancel);
}
#endif
