// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
// Use the application's actual message handlers, without installing hooks or injecting input.
#define CLICK_TEST_OUTPUT
#include "main.cpp"
#include <cassert>
#include <iostream>

struct TriggerTest {
    App app;
    ClickTrigger& trigger=app.trigger;
    bool edge(bool up,int flags=0,bool protectedArea=false){
        return trigger.dispatch(VK_XBUTTON1,up,flags,protectedArea);
    }
    void deliver(UINT kind){
        MSG m{};
        assert(GetMessageW(&m,app.h,kind,kind)>0);
        app.handle(m.message,m.wParam,m.lParam);
    }
    bool queued(){
        MSG m{};
        return PeekMessageW(&m,app.h,ClickEdge,ClickEdge,PM_NOREMOVE);
    }
    void run(){
        app.h=trigger.owner=CreateWindowW(L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,nullptr,nullptr);
        assert(app.h);
        app.engine.init(app.h);
        app.ui()["floating"]=false;
        app.clickPage=true;
        app.click.vk=VK_XBUTTON1;app.click.button=3;app.click.block=app.click.pressedMode=true;
        app.click.interval=5000;
        trigger.config=app.boundClick=app.click;
        app.clickInit();
        auto edit=[&](const wchar_t* value){
            SetWindowTextW(app.clickEdits[0],value);
            app.clickRead();app.clickPending=false; // fixture never persists settings
        };
        edit(L"");
        assert(!edge(false)&&!edge(true)&&!queued());
        assert(!edge(false));
        edit(L"100");
        assert(!edge(true)&&!queued()); // an accepted down cannot acquire a swallowed up
        assert(edge(false));
        edit(L"0");
        assert(edge(true)); // finish swallowing only the matching up
        edit(L"5000");
        deliver(ClickEdge);
        assert(app.state==App::Idle);
        assert(!edge(false,0,true)&&!edge(true));
        assert(edge(false)&&edge(true));
        deliver(ClickEdge);
        assert(!app.clicker.runId); // released while the UI was stalled

        auto& cfg=trigger.config;
        cfg.mods=MOD_CONTROL;
        assert(!edge(false)&&!edge(true));
        assert(edge(false,MOD_CONTROL));
        trigger.dispatch(VK_LCONTROL,true,0,false);
        deliver(ClickEdge);
        assert(app.state==App::Idle&&edge(true));
        assert(edge(false,MOD_CONTROL));
        deliver(ClickEdge);
        assert(edge(true,MOD_CONTROL));
        trigger.dispatch(VK_LCONTROL,true,0,false);
        deliver(ClickDone);
        assert(app.state==App::Idle);
        cfg.mods=0;

        // Deliberately deliver the new down before the old ClickDone, then reverse order.
        assert(edge(false));deliver(ClickEdge);
        for(int i=0;i<500;++i){
            auto old=app.clicker.runId;
            assert(edge(false)&&!queued()); // repeat
            assert(edge(true)&&edge(false));
            if(i%2==0){deliver(ClickEdge);deliver(ClickDone);}
            else {deliver(ClickDone);deliver(ClickEdge);}
            assert(app.state==App::Clicking&&app.clicker.snapshot().running&&app.clicker.runId==old+1);
        }
        assert(edge(true));deliver(ClickDone);
        assert(app.state==App::Idle);

        for(int limit:{1,2}){
            app.click.limit=limit;app.click.count=1;app.click.duration=5;
            assert(edge(false));deliver(ClickEdge);deliver(ClickDone);
            assert(app.state==App::Idle&&app.stats.count==1);
            assert(edge(false)&&!queued()); // limit reached, still physically down
            assert(edge(true));
        }
        // Finish on count, but withhold ClickDone while releasing and pressing again.
        app.click.limit=1;
        assert(edge(false));deliver(ClickEdge);
        assert(WaitForSingleObject(app.clicker.cancelHandle(),2000)==WAIT_OBJECT_0);
        assert(edge(true)&&edge(false));
        app.click.limit=0;
        deliver(ClickEdge);deliver(ClickDone);
        assert(app.state==App::Clicking&&app.clicker.snapshot().running);
        assert(edge(true));deliver(ClickDone);
        app.clickAction(ClickStart,0);
        assert(app.state==App::Clicking&&app.clicker.snapshot().preparing);
        assert(edge(false)&&edge(true));deliver(ClickDone);
        assert(app.state==App::Idle&&!queued());
        cfg.pressedMode=app.click.pressedMode=false;
        auto tap=[&]{assert(edge(false)&&edge(true));};
        tap();tap();deliver(ClickEdge);
        assert(app.state==App::Idle); // cancelled before dispatch
        tap();deliver(ClickEdge);
        for(int i=0;i<250;++i){
            tap();tap();deliver(ClickEdge);deliver(ClickDone);
            assert(app.state==App::Clicking&&app.clicker.snapshot().running);
        }
        tap();deliver(ClickDone);
        assert(app.state==App::Idle&&!queued());
        std::cout<<"500 hold restarts, 250 toggle restarts, validation, pairing and limits passed\n";
        // Single-key shortcuts yield to a focused edit, then resume on focus loss
        // only when the form is valid. No physical input or real hook is needed.
        app.boundClick.vk=VK_F10;
        app.started=true;
        auto focus=[&](int code){
            app.handle(WM_COMMAND,MAKEWPARAM(App::clickEditId,code),LPARAM(app.clickEdits[0]));
        };
        focus(EN_SETFOCUS);assert(!trigger.enabled);
        edit(L"");focus(EN_KILLFOCUS);assert(!trigger.enabled);
        focus(EN_SETFOCUS);edit(L"25");assert(!trigger.enabled);
        focus(EN_KILLFOCUS);assert(trigger.enabled);
        DestroyWindow(app.h);
        DeleteObject(app.editBrush);
    }
};
int main(){TriggerTest test;test.run();}
