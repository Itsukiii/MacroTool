
        SetWindowPos(h,nullptr,0,0,px(1198),px(1020),SWP_NOZORDER|SWP_NOACTIVATE);pump(180);
        auto sample=[&](const char* stage){
            pump(250);
            HDC dc=GetDC(h);int count=0,invalid=0;
            for(int i=0;i<20;i++){
                auto c=GetPixel(dc,px(578),px(235+i*34));
                if(c==CLR_INVALID)++invalid;
                else if(c!=RGB(34,35,38))++count;
            }
            ReleaseDC(h,dc);
            log<<stage<<" nonBase="<<count<<" invalid="<<invalid<<" hover="<<(hover>=0)<<" fade="<<(fade>=0)<<" timer="<<frameTimer<<std::endl;
        };
        sample("initial");
        for(int j=0;j<40;j++){
            over(this->target(808,235+(j<20?j:39-j)*34));
            pump(8);
        }
        sample("row");
        over(this->target(1147,235));sample("remove");
        over(this->target(800,100));sample("outside");
        over(-1);sample("leave");
        over(this->target(808,235));SendMessage(h,WM_ACTIVATE,WA_INACTIVE,0);sample("deactivate");
        animations=false;
        action(Groups);pump(70);action(Events);sample("animationOff");
        log<<"selected "<<group<<" position "<<slidePosition<<std::endl;
        return 0;
