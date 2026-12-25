// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
    ClickConfig click,boundClick;
    ClickStats stats;
    Clicker clicker;
    ClickTrigger trigger;
    bool clickPage=false,listening=false,editing=false;
    wstring clickIssue,macroStatus;
    int pageIndex()const{return clickPage?2:int(group);}

    void enableTrigger(){
        bool typing=editing&&!boundClick.mouse()&&!boundClick.mods;
        bool ready=state==Idle&&clickValid()&&!typing;
        if(!trigger.enable(!listening&&!modal&&!exiting&&(ready||state==Clicking)))
            clickIssue=L"触发键被占用，请重新绑定";
    }
    bool bindClick(const ClickConfig& next){
        if(next.conflicts(store.settings.at("hotkeys"))){
            clickIssue=L"与录制或执行快捷键冲突";return false;
        }
        if(!trigger.bind(h,next)){
            trigger.bind(h,boundClick);enableTrigger();
            clickIssue=L"触发键已占用或注册失败";return false;
        }
        boundClick=next;
        enableTrigger();return true;
    }
    bool saveClick(){
        if(switched)return false;
        bool rebind=click.vk!=boundClick.vk||click.mods!=boundClick.mods||
                    click.pressedMode!=boundClick.pressedMode||click.block!=boundClick.block;
        auto previous=boundClick;
        if(rebind&&!bindClick(click)){
            click.vk=previous.vk;click.mods=previous.mods;
            click.block=previous.block;click.pressedMode=previous.pressedMode;
            return false;
        }
        try{
            if(click!=store.click)store.saveClick(click);
            clickIssue.clear();return true;
        }catch(const exception& e){
            if(rebind){click=store.click;bindClick(previous);clickReset();}
            clickIssue=L"保存失败，请检查数据目录";status=wide(e.what());
            return false;
        }
    }
    void endCapture(int vk=-1){
        if(!listening)return;
        listening=false;
        if(vk>=0&&vk!=VK_ESCAPE){
            click.vk=vk;click.mods=0;
            if(vk){
                if(GetKeyState(VK_CONTROL)<0)click.mods|=MOD_CONTROL;
                if(GetKeyState(VK_MENU)<0)click.mods|=MOD_ALT;
                if(GetKeyState(VK_SHIFT)<0)click.mods|=MOD_SHIFT;
                if(GetKeyState(VK_LWIN)<0||GetKeyState(VK_RWIN)<0)click.mods|=MOD_WIN;
            }
            if(!click.mouse())click.block=false;
            if(!click.error().empty()){clickIssue=click.error();click=store.click;}
            else saveClick();
        }
        engine.mute(false);
        if(!boundClick.vk&&click.vk&&click==store.click&&!location.confirmTrigger)bindClick(click);
        enableTrigger();clickLayout();refresh();
    }
    bool captureTrigger(const MSG& m){
        if(!listening)return false;
        int key=0;
        switch(m.message){
        case WM_KEYDOWN:case WM_SYSKEYDOWN:
            if((m.lParam&(1LL<<30))||ClickConfig::modifier(int(m.wParam)))return true;
            key=int(m.wParam);break;
        case WM_LBUTTONDOWN:case WM_LBUTTONDBLCLK:key=VK_LBUTTON;break;
        case WM_RBUTTONDOWN:key=VK_RBUTTON;break;
        case WM_MBUTTONDOWN:key=VK_MBUTTON;break;
        case WM_XBUTTONDOWN:key=HIWORD(m.wParam)==XBUTTON1?VK_XBUTTON1:VK_XBUTTON2;break;
        default:return false;
        }
        endCapture(key);return true;
    }
    void showClick(bool show){
        if(clickPage==show)return;
        endCapture();clickFlush();
        slideFrom=slidePosition;
        byKey=false;focus=-1;SetFocus(h);
        if(show){macroStatus=status;status=L"就绪";}else status=dirty?L"未保存":macroStatus;
        clickPage=show;layout();slideStart=motion();
    }
    void clickAction(int cmd,int index,WPARAM ticket=0){
        if(cmd==ClickStart&&state==Clicking){stopClick();return;}
        if(state!=Idle||modal||exiting)return;
        if(cmd==ClickBind){
            clickFlush();listening=true;clickIssue.clear();trigger.enable(false);
            engine.mute(true);SetFocus(h);refresh();return;
        }
        if(cmd==ClickClear){
            clickFlush();click.vk=click.mods=0;click.block=false;saveClick();clickLayout();refresh();return;
        }
        if(cmd!=ClickStart){clickOption(cmd,index);return;}
        showClick(true);
        if(!clickValid())return;
        clickFlush();
        bool shortcut=ticket!=0;
        engine.mute(true);
        try{
            state=Clicking;
            if(boundClick.vk)enableTrigger(); // Editing must never suppress the stop key.
            showBar(false);
            bool launched=trigger.launch(ticket,clicker.cancelHandle(),[&]{
#ifdef CLICK_TEST_OUTPUT
                // Screenshot and scheduling tests never inject input into the desktop.
                clicker.start(h,click,!shortcut,[](int,bool){return true;},[]{return false;});
#else
                clicker.start(h,click,!shortcut);
#endif
            });
            if(!launched){engine.mute(false);finish();return;}
            stats=clicker.snapshot();
            status=shortcut?L"连点中":L"准备连点";
            trayText();layout();SetTimer(h,1,100,nullptr);
        }catch(...){trigger.retire(true);clicker.finish();engine.mute(false);finish();throw;}
    }
    void stopClick(bool discardPending=true){
        if(state!=Clicking)return;
        trigger.retire(discardPending);
        stats=clicker.finish();
        status=stats.error.empty()?L"已停止 · "+to_wstring(stats.count)+L" 次":stats.error;
        engine.mute(false);finish();
        if(!stats.error.empty())warn(stats.error);
    }
    void updateClick(){
        bool preparing=stats.preparing;
        stats=clicker.snapshot();
        if(!stats.running){stopClick(false);return;}
        if(preparing&&!stats.preparing){status=L"连点中";refresh();}
        else if(preparing)invalidate(clickStartBox);
        else invalidate(clickStatsBox);
        if(bar)InvalidateRect(bar,nullptr,FALSE);
    }
    void initTrigger(){
        click=store.click;
        if(!store.clickWarning.empty()){
            clickIssue=L"配置损坏，已使用临时默认值";
            store.warnings+=store.clickWarning+L"\n";
        }
        if(location.confirmTrigger){
            if(click.vk&&ask(L"此库设置了全局连点触发键 "+click.keyName()+
                (click.mouse()&&click.block?L"，会拦截触发按键。":L"。")+
                L"\n是否允许使用？取消后可在连点器中重新绑定。")!=IDYES){
                click.vk=click.mods=0;click.block=false;clickIssue=L"外部触发键未启用";
                return;
            }
            location.allowTrigger();
        }
        if(click.vk&&!bindClick(click)){
            store.warnings+=L"连点器："+clickIssue+L"\n";
            click.vk=click.mods=0;click.block=false;
        }
    }
    bool paintClickPart(HDC dc,RECT rc){
        if(!clickPage||state!=Clicking||!rt||IsIconic(h))return false;
        bool main=rc.top>=px(clickStartBox.y);
        auto b=main?clickStartBox:clickStatsBox;
        if(rc.left<px(b.x)||rc.top<px(b.y)||rc.right>px(b.x+b.w)||rc.bottom>px(b.y+b.h))return false;
        RECT part{px(b.x),px(b.y),px(b.x+b.w),px(b.y+b.h)};
        verify(rt->BindDC(dc,&part));rt->SetDpi(float(dpi),float(dpi));
        frameTime=nowMs();
        rt->BeginDraw();rt->Clear(D2D1::ColorF(dark));
        rt->SetTransform(D2D1::Matrix3x2F::Translation(-float(b.x),-float(b.y)));
        if(main)drawClickStart(true);else drawClickStats();
        rt->SetTransform(D2D1::Matrix3x2F::Identity());
        if(FAILED(rt->EndDraw())){reset();refresh();}
        return true;
    }
