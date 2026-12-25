// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#include "clicker.h"
#include <chrono>
#include <random>
#include <deque>
#include <mmsystem.h>

namespace {
using namespace std;
using Clock=chrono::steady_clock;
using Ms=chrono::milliseconds;
constexpr ULONG_PTR tag=0x4D54494E;
bool protectedPoint(POINT p){
    HWND target=WindowFromPoint(p);
    if(!target)return true;
    DWORD pid=0;
    GetWindowThreadProcessId(target,&pid);
    if(pid==GetCurrentProcessId())return true;
    wchar_t cls[96]{};
    GetClassNameW(GetAncestor(target,GA_ROOT),cls,96);
    return !wcscmp(cls,L"Shell_TrayWnd")||!wcscmp(cls,L"Shell_SecondaryTrayWnd")||
           !wcscmp(cls,L"NotifyIconOverflowWindow")||!wcscmp(cls,L"TopLevelWindowForOverflowXamlIsland")||
           !wcscmp(cls,L"#32768");
}
bool paused(){
    POINT p{};
    return !GetCursorPos(&p)||protectedPoint(p);
}
bool emit(int index,bool up){
    constexpr DWORD downFlags[]={MOUSEEVENTF_LEFTDOWN,MOUSEEVENTF_RIGHTDOWN,MOUSEEVENTF_MIDDLEDOWN,MOUSEEVENTF_XDOWN,MOUSEEVENTF_XDOWN};
    INPUT i{};i.type=INPUT_MOUSE;i.mi.dwExtraInfo=tag;
    i.mi.dwFlags=downFlags[index]*(up?2:1);
    if(index>=3)i.mi.mouseData=index-2;
    return SendInput(1,&i,sizeof(i))==1;
}
struct Timer {
    HANDLE stop;
    HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
    bool resolution=!timer&&timeBeginPeriod(1)==TIMERR_NOERROR;
    ~Timer(){if(timer)CloseHandle(timer);if(resolution)timeEndPeriod(1);}
    bool until(Clock::time_point deadline){
        auto delay=deadline-Clock::now();
        if(delay<=Clock::duration::zero())return WaitForSingleObject(stop,0)==WAIT_TIMEOUT;
        LARGE_INTEGER due;
        due.QuadPart=-max(1LL,chrono::duration_cast<chrono::nanoseconds>(delay).count()/100);
        if(timer&&SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)){
            HANDLE events[]={stop,timer};
            return WaitForMultipleObjects(2,events,FALSE,INFINITE)==WAIT_OBJECT_0+1;
        }
        return WaitForSingleObject(stop,DWORD(chrono::ceil<Ms>(delay).count()))==WAIT_TIMEOUT;
    }
};
}

ClickStats Clicker::snapshot(){std::lock_guard guard(lock);return result;}
ClickStats Clicker::finish(){
    cancel();
    if(worker.joinable())worker.join();
    return snapshot();
}
Clicker::~Clicker(){finish();if(stop)CloseHandle(stop);}
void Clicker::start(HWND window,const ClickConfig& c,bool prepare,Output output,Guard blocked){
    if(!stop||worker.joinable()||!c.error().empty())throw std::runtime_error("连点器无法启动，请检查参数");
    ResetEvent(stop);
    const auto id=++runId;
    auto last=snapshot();
    {
        std::lock_guard guard(lock);
        if(!prepare)result={};
        result.error.clear();result.running=true;result.preparing=prepare;result.remaining=prepare?1:0;
    }
    try{
        worker=std::thread([=,this]{
            try{run(c,prepare,output?output:emit,blocked?blocked:paused);}
            catch(...){std::lock_guard guard(lock);result.error=L"连点任务异常终止";}
            {
                std::lock_guard guard(lock);
                result.running=result.preparing=false;result.remaining=0;
            }
            SetEvent(stop); // Natural completion may precede UI cleanup.
            if(window)PostMessageW(window,ClickDone,id,0);
        });
    }catch(...){std::lock_guard guard(lock);result=last;throw;}
}
void Clicker::run(const ClickConfig& c,bool prepare,Output output,Guard blocked){
    using namespace std;
    Timer wait{stop};
    if(prepare){
        const auto deadline=Clock::now()+Ms(1000);
        while(Clock::now()<deadline){
            if(!wait.until(min(deadline,Clock::now()+Ms(50))))return;
            lock_guard guard(lock);
            result.remaining=max(0.,chrono::duration<double>(deadline-Clock::now()).count());
        }
    }
    mt19937 rng(GetTickCount()^GetCurrentThreadId());
    uniform_int_distribution<int> between(c.low,c.high);
    deque<Clock::time_point> recent;
    ClickStats stats{};stats.running=true;
    auto begin=Clock::now(),next=begin;
    const auto deadline=c.limit==2?begin+Ms(c.duration):Clock::time_point::max();
    auto publish=[&]{
        auto now=Clock::now();
        while(!recent.empty()&&recent.front()<=now-Ms(1000))recent.pop_front();
        stats.elapsed=chrono::duration<double>(now-begin).count();
        stats.cps=recent.size()/clamp(stats.elapsed,.001,1.);
        lock_guard guard(lock);result=stats;
    };
    auto waitThrough=[&](Clock::time_point limit){
        while(limit>Clock::now()+Ms(100)){
            if(!wait.until(Clock::now()+Ms(100)))return false;
            publish();
        }
        return wait.until(limit);
    };
    publish();
    while(waitThrough(next)){
        if(Clock::now()>=deadline)break;
        if(blocked()){
            publish();next=min(deadline,Clock::now()+Ms(16));continue;
        }
        int period=c.random?between(rng):c.interval;
        auto start=Clock::now();
        if(start>=deadline||WaitForSingleObject(stop,0)!=WAIT_TIMEOUT)break;
        if(!output(c.button,false)){stats.error=L"按下发送失败，请检查目标权限。";break;}
        int hold=c.holdFor(period);
        if(hold)waitThrough(min(deadline,start+Ms(hold)));
        // The up belongs to this worker even if the wait ended through cancellation.
        bool ok=output(c.button,true);
        for(int tries=0;!ok&&tries<3;tries++)ok=output(c.button,true);
        if(!ok){stats.error=L"抬起发送失败，请检查权限并手动按下后松开该鼠标键。";break;}
        recent.push_back(Clock::now());++stats.count;
        publish();
        if(c.limit==1&&stats.count>=c.count)break;
        next+=Ms(period);
        auto now=Clock::now();
        if(next<=now)next=now+Ms(period);
        next=min(next,deadline);
    }
    publish();
}

TriggerState::Result TriggerState::edge(const ClickConfig& c,int key,bool up,int modifiers,bool allowed){
    Result result;
    if(key==c.vk){
        if(up){
            result.eat=swallowed;result.stop=held;
            down=held=swallowed=false;
        }else if(!down){
            down=true;
            if(allowed&&modifiers==c.mods){
                held=c.pressedMode;result.start=true;
                swallowed=c.mouse()&&c.block;
            }
            result.eat=swallowed;
        }else result.eat=swallowed;
    }else if(held&&up&&(ClickConfig::modifier(key)&c.mods)){
        held=false;result.stop=true;
    }
    return result;
}

thread_local ClickTrigger* ClickTrigger::current=nullptr;
bool ClickTrigger::edge(int key,bool up,POINT* point){
    if(key!=config.vk&&!ClickConfig::modifier(key))return false;
    int flags=0;
    for(int k:{VK_CONTROL,VK_SHIFT,VK_MENU,VK_LWIN,VK_RWIN})
        if(GetAsyncKeyState(k)<0)flags|=ClickConfig::modifier(k);
    return dispatch(key,up,flags,point&&!up&&protectedPoint(*point));
}
bool ClickTrigger::dispatch(int key,bool up,int flags,bool protectedArea){
    std::lock_guard lock(gate);
    // Always process the release, even if the form became invalid in between.
    auto event=keys.edge(config,key,up,flags,enabled&&!protectedArea);
    if(activeStop&&WaitForSingleObject(activeStop,0)==WAIT_OBJECT_0){
        activeStop=nullptr;
        manual=false;
    }
    bool toggleOff=event.start&&!config.pressedMode&&(pending||activeStop);
    if(toggleOff||(event.start&&manual)||(event.stop&&!manual)){
        pending=0;
        if(activeStop)SetEvent(activeStop);
        activeStop=nullptr;manual=false;
    }else if(event.start){
        pending=++sequence;
        if(!PostMessageW(owner,ClickEdge,pending,0))pending=0;
    }
    return event.eat;
}
bool ClickTrigger::requested(WPARAM ticket){
    std::lock_guard lock(gate);
    return ticket&&pending==ticket;
}
void ClickTrigger::retire(bool discardPending){
    std::lock_guard lock(gate);
    activeStop=nullptr;
    manual=false;
    if(discardPending)pending=0;
}
LRESULT CALLBACK ClickTrigger::keyboard(int code,WPARAM w,LPARAM l){
    if(code==HC_ACTION){
        auto& k=*reinterpret_cast<KBDLLHOOKSTRUCT*>(l);
        if(!(k.flags&LLKHF_INJECTED))current->edge(k.vkCode,k.flags&LLKHF_UP,nullptr);
    }
    return CallNextHookEx(nullptr,code,w,l);
}
LRESULT CALLBACK ClickTrigger::mouse(int code,WPARAM w,LPARAM l){
    if(code==HC_ACTION&&w!=WM_MOUSEMOVE){
        auto& m=*reinterpret_cast<MSLLHOOKSTRUCT*>(l);
        if(!(m.flags&LLMHF_INJECTED)){
            int key=0;
            switch(w){
            case WM_LBUTTONDOWN:case WM_LBUTTONUP:key=VK_LBUTTON;break;
            case WM_RBUTTONDOWN:case WM_RBUTTONUP:key=VK_RBUTTON;break;
            case WM_MBUTTONDOWN:case WM_MBUTTONUP:key=VK_MBUTTON;break;
            case WM_XBUTTONDOWN:case WM_XBUTTONUP:key=HIWORD(m.mouseData)==XBUTTON1?VK_XBUTTON1:VK_XBUTTON2;break;
            }
            if(key&&current->edge(key,w==WM_LBUTTONUP||w==WM_MBUTTONUP||w==WM_RBUTTONUP||w==WM_XBUTTONUP,&m.pt))return 1;
        }
    }
    return CallNextHookEx(nullptr,code,w,l);
}
bool ClickTrigger::enable(bool on){
    if(on&&config.vk&&!config.mouse()&&!registered){
        registered=RegisterHotKey(owner,3,config.mods|MOD_NOREPEAT,config.vk)!=0;
        if(!registered)return false;
    }
    {
        std::lock_guard lock(gate);
        enabled=on;
        if(!on)pending=0;
    }
    if(!on&&registered){UnregisterHotKey(owner,3);registered=false;}
    return true;
}
void ClickTrigger::reset(){
    enable(false);
    if(listener.joinable()){
        PostThreadMessageW(threadId,WM_QUIT,0,0);
        listener.join();
    }
    keys={};config={};
}
bool ClickTrigger::bind(HWND h,const ClickConfig& c){
    reset();config=c;owner=h;
    if(!c.vk)return true;
    if(!c.mouse()){
        registered=RegisterHotKey(h,3,c.mods|MOD_NOREPEAT,c.vk)!=0;
        if(!registered)return false;
    }
    // Low-level hooks run outside the UI and output threads. SendInput can
    // synchronously wait on them, including during a stop/join.
    HANDLE ready=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if(!ready){reset();return false;}
    bool ok=false;
    try{
        listener=std::thread([this,ready,&ok]{
            current=this;threadId=GetCurrentThreadId();
            MSG msg;PeekMessageW(&msg,nullptr,0,0,PM_NOREMOVE);
            auto exe=GetModuleHandleW(nullptr);
            bool needKeys=!config.mouse()||(config.pressedMode&&config.mods);
            HHOOK kb=needKeys?SetWindowsHookExW(WH_KEYBOARD_LL,keyboard,exe,0):nullptr;
            HHOOK ms=config.mouse()?SetWindowsHookExW(WH_MOUSE_LL,mouse,exe,0):nullptr;
            bool success=(!needKeys||kb)&&(!config.mouse()||ms);
            ok=success;
            SetEvent(ready);
            if(success)while(GetMessageW(&msg,nullptr,0,0)>0)DispatchMessageW(&msg);
            if(ms)UnhookWindowsHookEx(ms);
            if(kb)UnhookWindowsHookEx(kb);
        });
        WaitForSingleObject(ready,INFINITE);
    }catch(...){ok=false;}
    CloseHandle(ready);
    if(!ok)reset();
    return ok;
}
