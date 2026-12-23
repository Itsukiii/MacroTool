
    auto resources=[&](int i){
        GdiFlush();
        PROCESS_MEMORY_COUNTERS mem{sizeof(mem)};GetProcessMemoryInfo(GetCurrentProcess(),&mem,sizeof(mem));
        log<<"resources "<<i<<" "<<GetGuiResources(GetCurrentProcess(),0)<<" "<<GetGuiResources(GetCurrentProcess(),1)<<" "<<mem.WorkingSetSize<<" "<<threads()<<std::endl;
    };
    SetWindowPos(blank,HWND_TOPMOST,10,10,700,580,SWP_SHOWWINDOW);pump();
    int matches=0,through=0,accepted=0,wrong=0;
    for(int i=0;i<50;i++){
        Overlay o;
        if(!o.show({500,500},true))throw std::runtime_error("pick");
        pump();o.aim({500,500});
        POINT hole{540,500};
        HWND receiver=WindowFromPoint(hole);
        if(receiver==o.wnd){
            ++matches;
            POINT click=hole;ScreenToClient(receiver,&click);
            SendMessage(receiver,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(click.x,click.y));
            SendMessage(receiver,WM_LBUTTONUP,0,MAKELPARAM(click.x,click.y));
            accepted+=o.ok&&o.point.x==hole.x&&o.point.y==hole.y;
        }else if(receiver==blank)++wrong;
        o.clear();pump();
        SetForegroundWindow(blank);SetFocus(blank);
        if(!i)log<<"before preview "<<(WindowFromPoint({200,200})==blank)<<" focus "<<(GetFocus()==blank)<<std::endl;
        preview(500,500);pump();
        if(!i)log<<"during preview "<<(WindowFromPoint({200,200})==blank)<<" focus "<<(GetFocus()==blank)<<" overlay "<<(WindowFromPoint({200,200})==active->wnd)<<std::endl;
        through+=WindowFromPoint({200,200})==blank&&GetFocus()==blank;
        clearPreview();pump();
        if(i%10==0||i==49)resources(i);
    }
    log<<"hitHole "<<matches<<" blankDuringPick "<<wrong<<" previewPass "<<through<<" clickOK "<<accepted<<std::endl;
    {
        Overlay o;
        if(o.show({500,500},true)){
            for(int y:{400,2,-2,-400,2,400}){
                POINT p{600,y};
                if(!MonitorFromPoint(p,MONITOR_DEFAULTTONULL))continue;
                bool ok=o.aim(p);
                auto idx=(p.y-o.y)*o.w+p.x-o.x;
                log<<"cross dpi="<<screenDpi(o.monitor)<<" radius="<<o.radius<<" dot="<<(o.pixels[idx]==Overlay::orange)<<" hole="<<(o.pixels[idx+20]==0x01000000)<<" submit="<<ok<<std::endl;
            }
            SendMessage(o.wnd,WM_DISPLAYCHANGE,0,0);
            log<<"displayCancel "<<(o.done&&!o.ok)<<std::endl;
        }
    }
    preview(500,500);preview(200,200);pump();
    auto until=now5()+1400;
    while(now5()<until){pump();Sleep(8);}
    log<<"previewExpired "<<!active.has_value()<<" captureReleased "<<(GetCapture()==nullptr)<<std::endl;
    resources(51);DestroyWindow(blank);
}
