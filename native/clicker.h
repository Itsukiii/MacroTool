// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "click_config.h"
#include <atomic>
#include <functional>
#include <mutex>
#include <thread>

constexpr UINT ClickDone=WM_APP+50,ClickEdge=WM_APP+51;
struct ClickStats {
    bool preparing=false,running=false;
    double elapsed=0,cps=0,remaining=0;
    long long count=0;
    std::wstring error;
};
struct Clicker {
    using Output=std::function<bool(int,bool)>;
    using Guard=std::function<bool()>;
    void start(HWND window,const ClickConfig&,bool prepare,Output={},Guard={});
    HANDLE cancelHandle()const{return stop;}
    void cancel(){SetEvent(stop);}
    ClickStats snapshot();
    ClickStats finish();
    ~Clicker();
private:
    HANDLE stop=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    std::thread worker;
    std::mutex lock;
    ClickStats result;
    void run(const ClickConfig&,bool,Output,Guard);
};

struct TriggerState {
    bool down=false,held=false,swallowed=false;
    struct Result {bool eat=false,start=false,stop=false;};
    Result edge(const ClickConfig&,int key,bool up,int modifiers,bool allowed);
};
struct ClickTrigger {
    std::atomic_bool enabled=false;
    std::atomic<HANDLE> activeStop=nullptr;
    bool enable(bool on);
    std::atomic_uint generation=0;
    bool bind(HWND,const ClickConfig&);
    void reset();
    ~ClickTrigger(){reset();}
private:
    static thread_local ClickTrigger* current;
    static LRESULT CALLBACK keyboard(int,WPARAM,LPARAM);
    static LRESULT CALLBACK mouse(int,WPARAM,LPARAM);
    bool edge(int,bool,POINT*);
    ClickConfig config;
    TriggerState keys;
    HWND owner{};
    std::thread listener;
    DWORD threadId=0;
    bool registered=false;
};
