
void benchAim(std::ofstream& log){
    auto pump=[](){MSG m;while(PeekMessage(&m,nullptr,0,0,PM_REMOVE))DispatchMessage(&m);};
    auto blank=CreateWindowExW(0,L"STATIC",L"",WS_POPUP|WS_VISIBLE,10,10,700,580,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    auto threads=[](){
        HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
        THREADENTRY32 t{sizeof(t)};int count=0;
        if(Thread32First(snapshot,&t))do{if(t.th32OwnerProcessID==GetCurrentProcessId())++count;}while(Thread32Next(snapshot,&t));
        CloseHandle(snapshot);return count;
    };
    auto test=GetEnvironmentVariableW(L"ONLY_AIM",nullptr,0);
    for(int i=0;i<(test?5:50);++i){
        pump();Overlay o;shade5=ring5=cost5=draw5=0;
        ShowWindow(blank,SW_SHOW);SetFocus(blank);pump();
        begin5=now5();ShowWindow(blank,SW_HIDE);if(!o.show({500,500},true)){log<<"failed"<<std::endl;return;}
        auto shown=now5()-begin5;pump();auto end=now5()-begin5;
        HWND input=INPUT_LAYER;
        log<<"open "<<i<<" "<<shown<<" "<<shade5<<" "<<ring5<<" "<<end<<" "<<draw5<<std::endl;
        for(int j=0;j<(i==1?100:0);++j){
            draw5=cost5=0;auto t=now5();
            PostMessage(input,WM_MOUSEMOVE,0,MAKELPARAM(700+int(250*cos(j*.19)),500+int(240*sin(j*.19))));
            MSG m{};if(!PeekMessage(&m,input,WM_MOUSEMOVE,WM_MOUSEMOVE,PM_REMOVE))continue;
            auto q=now5();DispatchMessage(&m);auto sent=now5();pump();auto t2=now5();
            log<<"move "<<q-t<<" "<<cost5<<" "<<sent-q<<" "<<draw5<<" "<<t2-t<<" "<<t2-begin5<<"\n";
        }
        for(int k=0;k<64;k++)PostMessage(input,WM_MOUSEMOVE,0,MAKELPARAM(400+k,300+k));
        auto b=now5();pump();
        log<<"burst "<<now5()-b<<" ";
        bool tailOK=true;
#ifndef OLD_AIM
        tailOK=o.center.x==o.x+463&&o.center.y==o.y+363&&o.pixels[363*o.w+463]==Overlay::orange&&
          o.pixels[363*o.w+493]==0x01000000&&o.pixels[363*o.w+463+o.radius-2]==Overlay::orange&&o.pixels[0]==Overlay::dim;
#endif
        if(i%3==0)SendMessage(input,WM_KEYDOWN,VK_ESCAPE,0);
        else {
            UINT msg=i%3==1?WM_LBUTTONDOWN:WM_RBUTTONDOWN;
            SendMessage(input,msg,1,MAKELPARAM(450,380));SendMessage(input,msg+1,0,MAKELPARAM(451,379));
        }
        log<<(tailOK&&o.done&&o.ok==(i%3==1)&&(!o.ok||(o.point.x==450+o.x&&o.point.y==380+o.y)))<<std::endl;
        o.clear();ShowWindow(blank,SW_SHOW);SetFocus(blank);
        preview(500,500);pump();
        if(GetFocus()!=blank)log<<"focus changed\n";
        clearPreview();pump();GdiFlush();
        if(i%10==0||i==49){
            PROCESS_MEMORY_COUNTERS mem{sizeof(mem)};GetProcessMemoryInfo(GetCurrentProcess(),&mem,sizeof(mem));
            log<<"resources "<<i<<" "<<GetGuiResources(GetCurrentProcess(),0)<<" "<<GetGuiResources(GetCurrentProcess(),1)<<" "<<mem.WorkingSetSize<<" "<<threads()<<std::endl;
        }
    }
    if(!test){
        Overlay probe;
        if(probe.show({500,500},true)){
#ifdef OLD_AIM
            auto pixel=[&](){
                RECT rect{};GetClientRect(probe.ring,&rect);
                auto dc=GetDC(probe.ring);
                auto c=GetPixel(dc,rect.right/2,rect.bottom/2);
                ReleaseDC(probe.ring,dc);
                return c;
            };
            log<<"ringDC "<<pixel();pump();log<<" "<<pixel()<<std::endl;
#else
            auto last=probe.center;
            bool edges=true;
            for(POINT p:{POINT{probe.x,probe.y},POINT{probe.x+probe.w-1,probe.y+probe.h-1},POINT{500,500}}){
                edges&=probe.aim(p);
                edges&=probe.pixels[(p.y-probe.y)*probe.w+p.x-probe.x]==Overlay::orange;
                if(abs(p.x-last.x)>probe.radius)edges&=probe.pixels[(last.y-probe.y)*probe.w+last.x-probe.x]==Overlay::dim;
                last=p;
            }
            log<<"edges "<<edges<<std::endl;
            SendMessage(probe.wnd,WM_CAPTURECHANGED,0,0);
            log<<"captureCancel "<<(probe.done&&!probe.ok)<<std::endl;
#endif
        }
    }
    DestroyWindow(blank);
}
