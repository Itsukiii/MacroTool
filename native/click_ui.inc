// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
// App's clicker page. Invalid text stays in the native edits, never in ClickConfig.
    enum ClickCmd {CButton=34,CRandom,CHold,CTrigger,CBlock,CLimit,CEdit};
    enum ClickField {CFixed,CLow,CHigh,CPress,CTimes,CSeconds,CFields};
    static constexpr const wchar_t* clickLimits[]={L"无限",L"次数",L"时长"};
    static constexpr int clickEditId=2100;
    HWND clickEdits[CFields]{};
    Box clickFields[CFields]{},clickStatsBox,clickStartBox;
    struct ClickPanel {Box panel; int x,width;} clickLeft,clickRight;
    int clickLine=0,clickFirst=0,clickSecond=0,clickThird=0,clickCheck=0,clickHeight=0,clickKeyHeight=0;
    bool clickCompact=false,clickLoaded=false,clickVisible=false,clickPending=false;
    bool clickRandom=false,clickManual=false;
    int clickLimit=0,clickBad=-1,shownLow=100,shownHigh=100;
    wstring clickHint;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> clickFigures;
    int figureSize=0;
    struct ClickFade {int cmd=0,from=0,to=0;double start=0;} clickFade;
    double clickTransition=0;
    bool clickBusy=false;

    static wstring clickNumber(double n,int digits=2){
        wchar_t s[48];
        swprintf_s(s,L"%.*f",digits,n);
        return s;
    }
    static wstring clickTime(double seconds){
        auto t=static_cast<long long>(seconds*10);
        wchar_t buf[64];
        if(t>=36000)swprintf_s(buf,L"%02lld:%02lld:%02lld.%lld",t/36000,t/600%60,t/10%60,t%10);
        else swprintf_s(buf,L"%02lld:%02lld.%lld",t/600,t/10%60,t%10);
        return buf;
    }
    void clickReset(){
        clickLoaded=false;
        clickBad=-1;clickHint.clear();
        clickManual=click.manual;clickRandom=click.random;clickLimit=click.limit;
        shownLow=click.random?click.low:click.interval;shownHigh=click.random?click.high:click.interval;
        int values[]={click.interval,click.low,click.high,click.hold,click.count};
        for(int i=0;i<CSeconds;++i)SetWindowTextW(clickEdits[i],to_wstring(values[i]).c_str());
        auto seconds=clickNumber(click.duration/1000.,3);
        while(seconds.back()==L'0')seconds.pop_back();
        if(seconds.back()==L'.')seconds.pop_back();
        SetWindowTextW(clickEdits[CSeconds],seconds.c_str());
        clickLoaded=true;
        if(boundClick.vk)enableTrigger();
    }
    static LRESULT CALLBACK clickEditProc(HWND edit,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR context){
        auto app=reinterpret_cast<App*>(context);
        if(m==WM_KEYDOWN&&(w==VK_RETURN||w==VK_ESCAPE)){
            if(w==VK_ESCAPE)app->clickReset();
            SetFocus(app->h);
            return 0;
        }
        if(m==WM_CHAR&&(w==VK_RETURN||w==VK_ESCAPE))return 0;
        return DefSubclassProc(edit,m,w,l);
    }
    void clickInit(){
        for(int i=0;i<CFields;++i){
            auto e=clickEdits[i]=CreateWindowExW(0,L"EDIT",nullptr,WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL|ES_CENTER,
                0,0,0,0,h,(HMENU)(INT_PTR)(clickEditId+i),inst,nullptr);
            if(!e)throw runtime_error("无法创建连点器输入框");
            SendMessageW(e,EM_SETLIMITTEXT,24,0);
            SetWindowSubclass(e,clickEditProc,i,reinterpret_cast<DWORD_PTR>(this));
        }
        clickReset();
    }
    // Parse as decimal integers. Seconds allow three fractional digits, without rounding.
    int clickValue(int i){
        auto s=readText(clickEdits[i]);
        if(s.empty())return -1;
        long long n=0;
        int fraction=-1;
        for(wchar_t ch:s){
            if(ch==L'.'&&i==CSeconds&&fraction==-1){fraction=0;continue;}
            if(ch<L'0'||ch>L'9'||fraction==3)return -1;
            n=n*10+ch-L'0';
            if(n>INT_MAX)return -1;
            if(fraction>=0)++fraction;
        }
        if(i==CSeconds){
            if(!fraction)return -1;
            for(int j=max(0,fraction);j<3;j++)n*=10;
        }
        return n>INT_MAX?-1:int(n);
    }
    void clickRead(){
        bool valid=clickValid();
        readClickFields();
        if(boundClick.vk&&valid!=clickValid())enableTrigger();
    }
    void readClickFields(){
        auto next=click;
        next.random=clickRandom;next.manual=clickManual;next.limit=clickLimit;
        int* fields[]={&next.interval,&next.low,&next.high,&next.hold,&next.count,&next.duration};
        clickBad=-1;clickHint.clear();
        for(int i=0;i<CFields;i++){
            if((i==CFixed&&clickRandom)||((i==CLow||i==CHigh)&&!clickRandom)||
               (i==CPress&&!clickManual)||(i==CTimes&&clickLimit!=1)||(i==CSeconds&&clickLimit!=2))continue;
            int n=*fields[i]=clickValue(i);
            if(i==CFixed)shownLow=shownHigh=n;
            if(i==CLow)shownLow=n;
            if(i==CHigh)shownHigh=n;
            if(i==CHigh&&next.low>next.high&&n>=1){clickBad=CHigh;clickHint=L"最小间隔不能超过最大值";return;}
            if(n<(i==CPress?0:1)||(i<=CHigh&&n>86400000)){
                clickBad=i;
                clickHint=i<=CHigh?L"请输入 1–86400000 ms":i==CPress?L"请输入非负整数":
                          i==CTimes?L"请输入 1–2147483647 次":L"请输入 0.001–2147483.647 秒";
                return;
            }
        }
        int shortest=next.random?next.low:next.interval;
        if(next.manual&&next.hold>=shortest){clickBad=CPress;clickHint=L"按下时长必须小于最短间隔";return;}
        if(auto problem=next.error();!problem.empty()){clickBad=CPress;clickHint=problem;return;}
        click=next;
        clickPending=true;
        SetTimer(h,4,450,nullptr);
    }
    bool clickValid()const{return clickBad<0;}
    void clickFlush(){
        KillTimer(h,4);
        if(clickPending){
            clickPending=!saveClick();
            if(clickPage)refresh();
        }
    }
    void clickChanged(int id,int code){
        const int index=id-clickEditId;
        if(!clickLoaded||!clickPage||index<0||index>=CFields)return;
        if(code==EN_CHANGE&&state==Idle){clickRead();refresh();}
        if(code==EN_SETFOCUS||code==EN_KILLFOCUS){
            invalidate(clickFields[index]);InvalidateRect(clickEdits[index],nullptr,TRUE);
            if(code==EN_KILLFOCUS&&clickPending)clickFlush();
        }
    }
    static int clickInset(Box b){return clamp(b.w-146,7,37);}
    void clickLayout(){
        if(!clickLoaded)return;
        if(!clickPage){
            clickFade={};clickTransition=0;
            if(clickVisible){
                for(HWND e:clickEdits)ShowWindow(e,SW_HIDE);
                clickReset();clickVisible=false;
            }
            return;
        }
        clickVisible=true;
        if((state==Clicking)!=clickBusy){
            clickBusy=state==Clicking;
            clickTransition=motion();
        }
        clickStartBox={14,H-56,W-28,44};
        int gap=H<540?8:12,statsH=H<460?max(40,H-396):min(64+(H-460)/6,128);
        clickStatsBox={14,H-68-statsH,W-28,statsH};
        int height=clickStatsBox.y-gap-88;
        int split=(W-40)*54/100,pad=clamp((W-500)/26,14,34);
        clickLeft={{14,88,split,height},14+pad,split-2*pad};
        clickRight={{26+split,88,W-40-split,height},26+split+pad,W-40-split-2*pad};
        auto& a=clickLeft;auto& b=clickRight;
        clickCompact=height<340;
        auto scale=[&](int lo,int hi){return lo+(hi-lo)*clamp(height-232,0,270)/270;};
        clickLine=88+scale(35,64);
        clickHeight=scale(32,44);
        clickKeyHeight=scale(36,56);
        clickFirst=clickLine+(clickCompact?scale(6,14):scale(28,46));
        int lower=88+height;
        clickThird=lower-clickHeight-scale(10,44);
        int free=clickThird-clickFirst-clickKeyHeight;
        clickSecond=clickFirst+clickKeyHeight+free*scale(28,33)/100;
        clickCheck=clickSecond+clickHeight+scale(4,15);
        clickFields[CFixed]={a.x,clickSecond,a.width,clickHeight};
        int half=(a.width-32)/2;
        clickFields[CLow]={a.x,clickSecond,half,clickHeight};
        clickFields[CHigh]={a.x+a.width-half,clickSecond,half,clickHeight};
        clickFields[CPress]={a.x+a.width*55/100+12,clickThird,a.width-a.width*55/100-12,clickHeight};
        clickFields[CTimes]=clickFields[CSeconds]={b.x+b.width*57/100+12,clickThird,b.width-b.width*57/100-12,clickHeight};
        for(int i=0;i<CFields;++i){
            HWND e=clickEdits[i];
            bool show=i==CFixed?!clickRandom:i<=CHigh?clickRandom:i==CPress?clickManual:i==CTimes?clickLimit==1:clickLimit==2;
            if(!show||state!=Idle){
                ShowWindow(e,SW_HIDE);continue;
            }
            auto pos=clickFields[i];
            SendMessageW(e,WM_SETFONT,(WPARAM)font,FALSE);
            int inset=clickInset(pos);
            SetWindowPos(e,nullptr,px(pos.x+inset),px(pos.y+(pos.h-20)/2),px(pos.w-inset-37),px(21),
                SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW);
        }
    }

    wstring clickLabel(int cmd,int index){
        switch(cmd){
        case ClickStart:return state==Clicking?(stats.preparing?L"取消准备":L"停止连点"):L"开始连点";
        case ClickBind:return listening?L"请按下触发键":L"连点触发键 "+click.keyName();
        case ClickClear:return L"清除触发键";
        case CButton:return ClickConfig::names[index];
        case CRandom:return clickRandom?L"随机间隔 已勾选":L"随机间隔";
        case CHold:return index?L"手动按下时长":L"自动按下时长";
        case CTrigger:return index?L"按住触发":L"切换触发";
        case CBlock:return click.block?L"拦截触发按键 已勾选":L"拦截触发按键";
        case CLimit:return clickLimits[index];
        default:return L"";
        }
    }
    void clickTab(bool backwards){
        UpdateWindow(h);
        vector<int> order;
        int current=-1;
        for(int i=0;i<int(hits.size());i++){
            auto& v=hits[i];
            if(!v.enabled||v.rect.h<=0||v.cmd>=SplitA)continue;
            if(v.cmd==CEdit?GetFocus()==clickEdits[v.index]:GetFocus()==keyTarget&&focus==i)
                current=int(order.size());
            order.push_back(i);
        }
        if(order.empty())return;
        int n=int(order.size());
        int k=order[(current+n+(backwards?-1:1)+(current<0&&backwards))%n];
        auto entry=hits[k];
        if(entry.cmd==CEdit){byKey=false;SetFocus(clickEdits[entry.index]);SendMessageW(clickEdits[entry.index],EM_SETSEL,0,-1);}
        else keyFocus(k);
    }
    bool clickKey(WPARAM key){
        if(!clickPage||!byKey||GetFocus()!=keyTarget||state!=Idle||listening)return false;
        int n=focusCommand==CButton?5:focusCommand==CLimit?3:
              focusCommand==CHold||focusCommand==CTrigger?2:0;
        if(!n||!(key==VK_LEFT||key==VK_RIGHT||key==VK_UP||key==VK_DOWN))return false;
        const int next=(focusItem+(key==VK_LEFT||key==VK_UP?n-1:1))%n;
        for(int i=0;i<int(hits.size());i++){
            auto entry=hits[i];
            if(entry.cmd==focusCommand&&entry.index==next&&entry.enabled){
                action(entry.cmd,entry.index);UpdateWindow(h);keyFocus(i);break;
            }
        }
        return true;
    }
    void clickOption(int cmd,int index){
        if(cmd==CEdit){SetFocus(clickEdits[index]);return;}
        int old=0;
        switch(cmd){
        case CButton:old=exchange(click.button,index);break;
        case CRandom:old=clickRandom;clickRandom=!clickRandom;break;
        case CHold:old=exchange(clickManual,index!=0);break;
        case CTrigger:if(!click.vk)return;old=exchange(click.pressedMode,index!=0);break;
        case CBlock:old=click.block;click.block=!click.block;break;
        case CLimit:old=exchange(clickLimit,index);break;
        default:return;
        }
        if(cmd==CButton||cmd==CTrigger||cmd==CBlock)clickPending=true;
        clickRead();clickFlush();
        clickFade={cmd,old,index,motion()};
        clickLayout();refresh();
    }
    bool clickAnimate(){
        if(!animations||!clickPage||modal||!frameTimer){
            clickFade={};clickTransition=0;return false;
        }
        if(clickFade.start){
            auto& a=clickFade.cmd==CBlock||clickFade.cmd==CLimit||clickFade.cmd==CTrigger?clickRight:clickLeft;
            invalidate(a.panel);
            if(amount(clickFade.start,145)>=1)clickFade={};
        }
        if(clickTransition){
            invalidate(clickStartBox);
            if(amount(clickTransition,150)>=1)clickTransition=0;
        }
        return clickFade.start||clickTransition;
    }
    void clickMouse(int cx,int cy,int part,unsigned ink,unsigned bg){
        // A single normalized contour with separate lit keycaps, wheel and thumb buttons.
        Box shell{cx-7,cy-10,14,20};
        fill(shell,ink,7);
        auto brush=[&](int key){return key==part?ink:bg;};
        fill({cx-6,cy-9,12,18},bg,6);
        for(int key=0;key<2;++key){
            int x=key==0?cx-5:cx+1;
            fill({x,cy-7,4,6},brush(key),1.8f);
            fill({x,cy-4,4,3},brush(key),.6f);
        }
        fill({cx-1,cy-7,2,6},brush(2),1);
        if(part>2)fill({cx-10,cy+(part==3?-4:2),2,5},ink,1);
    }
    void clickSegments(Box bar,int cmd,int active,initializer_list<const wchar_t*> names){
        int n=int(names.size());
        fill(bar,listBg,7);
        bool mouse=cmd==CButton;
        bool unbound=cmd==CTrigger&&!click.vk;
        for(int i=0;i<n;++i){
            auto entry=names.begin()[i];
            Box slot{bar.x+bar.w*i/n+2,bar.y+2,bar.w*(i+1)/n-bar.w*i/n-4,bar.h-4};
            bool on=active==i;
            hit({slot.x-2,bar.y,slot.w+4,bar.h},cmd,i,state==Idle&&!unbound);
            if(unbound){text(slot,entry,dim,4,true);continue;}
            float selected=on?1.f:0.f;
            if(clickFade.cmd==cmd&&clickFade.from!=clickFade.to){
                float t=amount(clickFade.start,145);
                if(on)selected=t;else if(i==clickFade.from)selected=1-t;
            }
            unsigned ink=mix(clickBusy?0x999ba1:muted,clickBusy?0xd6b78e:gold,selected);
            unsigned bg=mix(listBg,selectedBg,selected);
            bg=mix(bg,on?0x554536:0x393a3d,heat());
            if(pressed==last())bg=mix(bg,dark,.28f);
            fill(slot,bg,5);
            if(selected>0)frame(slot,mix(bg,clickBusy?0x69543e:0xac804b,selected),5);
            if(mouse){
                int start=slot.x+(slot.w-(i<3?55:65))/2;
                int center=slot.y+slot.h/2;
                if(slot.w>=68){
                    clickMouse(start+10,center,i,ink,bg);
                    text({start+26,slot.y,slot.w-start+slot.x-26,slot.h},entry,ink,4);
                }else text(slot,entry,ink,2,true);
            }else text(slot,entry,ink,4,true);
        }
    }
    void clickCheckBox(int x,int cmd,bool checked,const wchar_t* title){
        int width=cmd==CRandom?90:118;
        Box box{x,clickCheck,width,clickCompact?20:28};
        hit(box,cmd,0,state==Idle);
        float t=clickFade.cmd==cmd?amount(clickFade.start,145):1.f;
        check({x,box.y+(box.h-16)/2,16,16},checked,heat()>.01f,t);
        text({x+24,box.y,width-24,box.h},title,clickBusy?dim:mix(white,gold,heat()));
    }
    void clickField(int id,const wchar_t* suffix){
        Box area=clickFields[id];
        hit(area,CEdit,id,state==Idle);
        fill(area,fieldBg,6);
        const bool focused=GetFocus()==clickEdits[id];
        bool invalid=clickBad==id||(id==CLow&&clickBad==CHigh&&shownHigh>0&&shownLow>shownHigh);
        if(focused||heat()||invalid)frame(area,invalid?danger:focused?0x66676b:mix(fieldBg,0x57585b,heat()),6);
        if(focused)fill({area.x+5,area.y+area.h-2,area.w-10,2},invalid?danger:gold,1);
        if(clickBusy)text({area.x+clickInset(area),area.y,area.w-clickInset(area)-37,area.h},readText(clickEdits[id]),muted,0,true);
        text({area.x+area.w-35,area.y,32,area.h},suffix,muted,2,true);
    }
    void clickRightText(Box b,const wstring& s,unsigned ink=muted,int fontIndex=2){
        auto fmt=fonts[fontIndex];
        fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
        rt->DrawText(s.data(),UINT(s.size()),fmt,b.rect(),color(ink),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void drawClickStart(bool partial=false){
        bool busy=state==Clicking;
        bool enabled=busy||(clickValid()&&state==Idle&&!listening);
        auto b=clickStartBox;
        if(!partial)hit(b,ClickStart,0,enabled);
        float hoverAmount=partial?(hover==last()?1.f:0.f):heat();
        auto bg=mix(busy?0xc94c47:gold,busy?0xe15c53:0xffcd85,hoverAmount);
        if(clickTransition)bg=mix(busy?gold:0xc94c47,bg,amount(clickTransition,150));
        if(pressed==last())bg=mix(bg,dark,.16f);
        fill(b,enabled?bg:0x3d3e42,8);
        unsigned ink=!enabled?dim:busy?white:0x261d12;
        if(busy&&stats.preparing){
            int cx=b.x+b.w/2;
            icon({cx-72,b.y,24,b.h},Icon::Stop,ink,19);
            text({cx-43,b.y,77,b.h},L"取消准备",ink,1);
            text({cx+33,b.y,65,b.h},clickNumber(max(.1,stats.remaining),1)+L" s",ink,1);
        }else labelIcon(b,busy?Icon::Stop:Icon::Play,busy?L"停止连点":L"开始连点",ink,1,20);
    }

    void drawClickStats(){
        const auto b=clickStatsBox;
        fill(b,panel,10);
        int size=clamp((b.h+10)/4,20,31);
        if(figureSize!=size){
            // Regular Segoe UI has equal digit advances. Semibold shifts the decimal point.
            verify(dw->CreateTextFormat(L"Segoe UI",nullptr,DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,float(size),L"en-US",clickFigures.ReleaseAndGetAddressOf()));
            clickFigures->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            clickFigures->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            clickFigures->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            figureSize=size;
        }
        int y=b.y+(b.h-28-size)/2;
        const wstring values[]={to_wstring(stats.count),clickNumber(stats.cps),clickTime(stats.elapsed)};
        for(int i=0;i<3;i++){
            int x=b.x+b.w*i/3,w=b.w/3;
            if(i)fill({x,b.y+b.h/4,1,b.h/2},0x444549,0);
            bool inlineStats=b.h<56;
            text(inlineStats?Box{x,b.y,w/2,b.h}:Box{x,y-1,w,20},array{L"本次点击",L"实际频率  ·  CPS",L"运行时间"}[i],muted,clickCompact?2:0,true);
            auto rect=inlineStats?Box{x+w/2,b.y,w/2,b.h}:Box{x,y+20,w,size+7};
            rt->DrawText(values[i].data(),UINT(values[i].size()),clickFigures.Get(),rect.rect(),
                color(i==0&&clickBusy?gold:white),D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
    }
    void drawClick(){
        auto heading=[&](ClickPanel& p,Icon glyph,const wchar_t* label){
            fill(p.panel,panel,10);
            int top=88+(clickLine-88-28)/2;
            icon({p.x,top,21,28},glyph,gold,19);
            text({p.x+29,top,p.width-28,28},label,white,1);
            fill({p.x,clickLine,p.width,1},0x3d3e41,0);
        };
        auto caption=[&](ClickPanel& p,int row,const wchar_t* label){
            text({p.x,row-(clickCompact?24:32),80,22},label,clickBusy?muted:white,clickCompact?2:0);
            return Box{p.x+80,row-(clickCompact?24:32),p.width-80,22};
        };
        auto& a=clickLeft;auto& b=clickRight;
        heading(a,Icon::Mouse,L"点击设置");
        heading(b,Icon::Keyboard,L"触发与执行");
        auto hint=clickIssue;
        bool caution=click.vk==VK_LBUTTON||click.vk==VK_RBUTTON;
        if(hint.empty()&&caution)hint=L"全局触发可能影响日常操作";
        if(!clickCompact){
            caption(a,clickFirst,L"点击按键");
            clickRightText(caption(b,clickFirst,L"触发键"),hint,clickIssue.empty()?gold:danger);
        }else{
            int y=88+(clickLine-88-26)/2;
            clickRightText({b.x+114,y,b.width-114,26},hint.empty()?L"触发键":hint,
                hint.empty()?muted:clickIssue.empty()?gold:danger);
        }
        clickSegments({a.x,clickFirst,a.width,clickKeyHeight},CButton,click.button,
                      {L"左键",L"右键",L"中键",L"侧键 1",L"侧键 2"});
        Box hotkey{b.x,clickFirst,b.width-78,clickKeyHeight};
        hit(hotkey,ClickBind,0,!clickBusy);
        fill(hotkey,listening?selectedBg:mix(fieldBg,0x424346,heat()),6);
        if(listening)frame(hotkey,gold,6);
        if(!listening&&!click.vk)labelIcon(hotkey,Icon::Plus,L"点击录入触发键",muted,0,16);
        else text(hotkey,listening?L"请按下触发键":click.keyName(),listening?gold:clickBusy?muted:white,4,true);
        Box clear{hotkey.x+hotkey.w+8,clickFirst,70,clickKeyHeight};
        hit(clear,ClickClear,0,!clickBusy&&click.vk);
        fill(clear,mix(fieldBg,0x583739,heat()),6);
        text(clear,L"清除",hits.back().enabled?mix(white,danger,heat()):dim,0,true);

        auto rate=caption(a,clickSecond,L"点击间隔");
        int low=shownLow,high=shownHigh;
        bool intervalBad=clickBad>=CFixed&&clickBad<=CHigh;
        if(intervalBad)clickRightText(rate,clickHint,danger);
        else{
            auto cps=clickNumber(1000./high);
            if(low!=high)cps+=L"–"+clickNumber(1000./low);
            clickRightText(rate,L"理论频率   "+cps+L" CPS",clickBusy?muted:gold);
        }
        if(clickRandom){
            clickField(CLow,L"ms");clickField(CHigh,L"ms");
            text({a.x+(a.width-32)/2,clickSecond,32,clickHeight},L"至",muted,2,true);
        }else clickField(CFixed,L"ms");
        clickCheckBox(a.x,CRandom,clickRandom,L"随机间隔");
        if(!intervalBad&&low<10)
            clickRightText({a.x+91,clickCheck,a.width-91,clickCompact?20:28},
                L"间隔过短，实际频率受系统调度及目标程序影响。",gold);
        auto triggerCaption=caption(b,clickSecond,L"触发方式");
        if(!click.vk)clickRightText(triggerCaption,L"未设置触发键",clickBusy?muted:gold);
        clickSegments({b.x,clickSecond,b.width,clickHeight},CTrigger,int(click.pressedMode),{L"切换",L"按住"});
        Box note{b.x,clickCheck,b.width,clickCompact?20:28};
        if(click.mouse())clickCheckBox(b.x,CBlock,click.block,L"拦截触发按键");
        else text(note,clickBusy&&stats.preparing?L"请移开鼠标，或再次点击下方按钮取消。":
                  clickBusy?L"指针在本程序内时暂停点击，计时继续。":!click.vk?L"使用下方按钮时，预留 1 秒移开鼠标。":
                  click.pressedMode?L"按住触发键开始，松开停止。":L"按一下开始，再按一下停止。",muted,2);

        auto holdCaption=caption(a,clickThird,L"按下时长");
        if(clickBad==CPress)clickRightText(holdCaption,clickHint,danger);
        clickSegments({a.x,clickThird,a.width*55/100,clickHeight},CHold,int(clickManual),{L"自动",L"手动"});
        if(clickManual)clickField(CPress,L"ms");
        else{
            auto from=min(20,low/2),to=min(20,high/2);
            wstring value=to_wstring(from);
            if(from!=to)value+=L"–"+to_wstring(to);
            auto area=clickFields[CPress];
            fill(area,listBg,6);
            text(area,intervalBad?L"—":value+L" ms",muted,0,true);
        }
        auto limitCaption=caption(b,clickThird,L"连点规则");
        if(clickBad>=CTimes)clickRightText(limitCaption,clickHint,danger);
        clickSegments({b.x,clickThird,b.width*57/100,clickHeight},CLimit,clickLimit,{L"无限",L"次数",L"时长"});
        if(clickLimit==1)clickField(CTimes,L"次");
        else if(clickLimit==2)clickField(CSeconds,L"秒");
        else{
            auto area=clickFields[CTimes];
            fill(area,listBg,6);
            text(area,L"手动停止",muted,0,true);
        }
        drawClickStats();drawClickStart();
    }
