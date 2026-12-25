// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#include "clicker.h"
#include <cassert>
#include <chrono>
#include <iostream>
using namespace std;
using namespace std::chrono;

int main(){
    ClickConfig c;
    assert(ClickConfig::parse(c.json())==c&&c.holdFor(1)==0&&c.holdFor(10)==5&&c.holdFor(100)==20);
    c.random=true;c.low=21;c.high=20;assert(!c.error().empty());
    c.low=20;c.hold=20;c.manual=true;assert(!c.error().empty());
    c.hold=19;assert(c.error().empty());
    c={};c.vk=VK_XBUTTON1;c.mods=MOD_CONTROL;c.pressedMode=true;c.block=true;c.button=3;
    TriggerState keys;
    assert(!keys.edge(c,c.vk,false,c.mods,false).start);
    assert(!keys.edge(c,c.vk,true,0,true).eat);
    auto edge=keys.edge(c,c.vk,false,c.mods,true);assert(edge.eat&&edge.start);
    assert(!keys.edge(c,c.vk,false,c.mods,true).start);
    assert(keys.edge(c,VK_LCONTROL,true,0,true).stop);
    assert(!keys.edge(c,c.vk,false,c.mods,true).start);
    assert(keys.edge(c,c.vk,true,0,false).eat);
    c.block=false;
    assert(keys.edge(c,c.vk,false,c.mods,true).start);
    assert(keys.edge(c,c.vk,true,0,true).stop);
    c.pressedMode=false;
    assert(keys.edge(c,c.vk,false,c.mods,true).start);
    assert(!keys.edge(c,c.vk,false,c.mods,true).start);
    assert(!keys.edge(c,c.vk,true,c.mods,true).stop);
    assert(keys.edge(c,c.vk,false,c.mods,true).start);
    c={};c.vk=VK_F9;c.mods=MOD_CONTROL;
    assert(c.conflicts(J{{"record",{2,VK_F9}},{"play",J::array()}}));
    HWND h=CreateWindowW(L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,nullptr,nullptr);
    ClickTrigger t;
    assert(t.bind(h,{}));
    if(RegisterHotKey(h,5,MOD_CONTROL,VK_F9)){
        assert(!t.bind(h,c));UnregisterHotKey(h,5);assert(t.bind(h,c));t.reset();
    }
    c.vk=VK_XBUTTON2;c.pressedMode=true;assert(t.bind(h,c));t.reset();
    DestroyWindow(h);
    Clicker click;
    auto safe=[](){return false;};
    auto done=[&](){
        auto until=steady_clock::now()+seconds(5);
        while(click.snapshot().running&&steady_clock::now()<until)Sleep(1);
        assert(!click.snapshot().running);return click.finish();
    };
    auto cpu=[](){
        FILETIME creation,exit,k,u;GetProcessTimes(GetCurrentProcess(),&creation,&exit,&k,&u);
        return (k.dwLowDateTime+double(u.dwLowDateTime))/10000.;
    };
    for(int ms:{1,9,10,100}){
        c={};c.interval=ms;c.limit=1;c.count=ms==1?1000:ms==100?10:100;
        c.random=ms==9;c.low=c.high=ms;
        int down=0,up=0;
        auto before=cpu();
        click.start(nullptr,c,false,[&](int button,bool release){
            assert(button==0);
            if(release){assert(down==up+1);++up;}else{assert(up==down);++down;}
            return true;
        },safe);
        auto result=done();
        assert(result.count==c.count&&down==up&&up==c.count&&result.error.empty());
        cout<<ms<<"ms pairs="<<up<<" time="<<result.elapsed<<" rate="<<result.cps<<" CPUms="<<cpu()-before<<endl;
    }
    c.count=1;auto send=[](int,bool){return true;};
    click.start(nullptr,c,false,send,safe);assert(done().count==1);
    click.start(nullptr,c,true,send,safe);Sleep(20);assert(click.finish().count==1);
    click.start(nullptr,c,false,send,[]{return true;});Sleep(25);assert(click.finish().count==0);
    click.start(nullptr,c,false,[](int,bool){return false;},safe);auto failure=done();assert(!failure.count&&!failure.error.empty());
    click.start(nullptr,c,false,[](int,bool up){return !up;},safe);failure=done();assert(!failure.count&&!failure.error.empty());
    int releases=0;
    click.start(nullptr,c,false,[&](int,bool up){return !up||++releases>1;},safe);
    assert(done().count==1&&releases==2);
    c.count=10;c.random=true;c.low=5;c.high=9;c.button=4;
    atomic<int> pairs=0;
    click.start(nullptr,c,false,[&](int button,bool up){
        assert(button==4);
        if(up)++pairs;
        return true;
    },safe);
    auto randomResult=done();
    assert(pairs==10&&randomResult.count==pairs&&randomResult.elapsed>=.044);
    assert(abs(randomResult.cps*randomResult.elapsed-10)<.01);
    c.random=false;
    c.limit=2;c.duration=32;c.interval=500;c.manual=true;c.hold=499;
    click.start(nullptr,c,false,send,safe);auto timed=done();
    assert(timed.count==1&&timed.elapsed<.4);
    for(int hold:{0,498}){
        c.limit=0;c.hold=hold;
        atomic<int> n=0;
        click.start(nullptr,c,false,[&](int,bool){++n;return true;},safe);
        for(int i=0;i<50&&!n;i++)Sleep(1);
        assert(n);
        auto start=steady_clock::now();
        auto stopped=click.finish();
        auto us=duration_cast<microseconds>(steady_clock::now()-start).count();
        cout<<"hold="<<hold<<" stop_us="<<us<<endl;
        assert(n==2&&stopped.count==1&&us<250000);
    }
}
