
        ShowWindow(h,SW_SHOW);UpdateWindow(h);
        ofstream log("trace.txt");
        benchAim(log);
        if(GetEnvironmentVariableW(L"ONLY_AIM",nullptr,0))return 0;
        auto pump=[&](int limit,bool move=false){
            auto end=ms5()+limit,next=ms5();MSG msg{};
            while(ms5()<end){
                if(move&&ms5()>next){pointer(WM_MOUSEMOVE,60+int(ms5())%160,57);next+=13;}
                if(PeekMessage(&msg,nullptr,0,0,PM_REMOVE))DispatchMessage(&msg);
                else MsgWaitForMultipleObjectsEx(0,nullptr,move?5:10,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            }
        };
        for(int mode=0;mode<4;++mode){
            if(mode==1)store.lib=J::parse(ifstream("fixture.json"));
            if(mode==2){
                auto& a=store.lib["events"][0]["actions"];a=J::array();
                for(int i=0;i<10000;i++)a.push_back({{"type","wait"},{"duration_us",3000}});
            }
            // reset fixture
            ui()["events"]=101;ui()["chains"]=1;switchPage(false);pump(250);
            for(int i=0;i<20;i++){
                frames5.clear();zero5=ms5();action(i%2?Events:Groups);
                double prep=ms5()-zero5;
                pump(260,mode==3);zero5=0;
                log<<"tab "<<mode<<" "<<i<<" "<<prep;
                for(auto [t,x]:frames5)log<<" "<<t<<":"<<x;
                log<<std::endl;
            }
        }
        frames5.clear();zero5=ms5();
        for(int j=0;j<4;++j){action(j%2?Events:Groups);pump(j==3?260:55);}
        log<<"rapid "<<group<<" "<<(frames5.empty()?-1:frames5.back().second)<<std::endl;
        return 0;
