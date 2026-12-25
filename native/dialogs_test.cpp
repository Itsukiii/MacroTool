#include "dialogs.h"
#include <cassert>
#include <chrono>
#include <iostream>

int main(){
    J a={{"type","down"},{"x",-500},{"y",42},{"button","left"}};
    J b=a;b["type"]="up";
    J w={{"type","wait"},{"duration_us",100000}};
    J move={{"type","move"},{"x",-120},{"y",41}};
    auto spans=summarize(J::array({a,w,b}));
    assert(spans.size()==1 && spans[0].kind=="click");
    assert(describe(J::array({a,w,b}),spans[0]).find(L"100 ms")!=std::wstring::npos);
    J shortWait={{"type","wait"},{"duration_us",1}};
    J sequence=J::array({a,shortWait,b,shortWait,a,w,b,w,move,move,w,a,move,b});
    J snapshot=sequence;
    spans=summarize(sequence);
    assert(spans.size()==5 && spans[0].kind=="double" && spans[2].kind=="move" && spans[4].kind=="drag");
    int next=0;
    for(auto& s:spans){
        assert(next==s.start);
        next=s.end;
        assert(!describe(sequence,s).empty());
    }
    assert(sequence==snapshot && next==int(sequence.size()));
    J jitter=move;jitter["x"]=-499;
    J subtle=J::array({a,jitter,b});
    auto click=summarize(subtle);
    assert(click.size()==1 && click[0].kind=="click");
    assert(editAction(nullptr,subtle,click[0])=="full");
    b["x"]=1;
    assert(summarize(J::array({a,w,b}))[0].kind=="endpoints");
    b["x"]=-500;
    w["duration_us"]=500000;
    assert(summarize(J::array({a,w,b}))[0].kind=="hold");
    J k={{"type","key_down"},{"vk",65},{"scan",30},{"extended",false}},u=k;
    u["type"]="key_up";
    assert(summarize(J::array({k,w,u}))[0].kind=="long");
    assert(summarize(J::array({k,k,u})).size()==3);
    assert(summarize(J::array({a,k,b,u})).size()==4);
    auto key=[](int vk,bool up=false)->J{
        return {{"type",up?"key_up":"key_down"},{"vk",vk},{"scan",0},{"extended",false}};
    };
    auto d=[&](int vk){return key(vk);};
    auto uKey=[&](int vk){return key(vk,true);};
    auto check=[](J rows){
        auto before=rows.dump();
        auto result=summarize(rows);
        int next=0;
        for(auto& s:result){
            assert(next==s.start&&s.end>s.start&&!describe(rows,s).empty());
            next=s.end;
        }
        assert(next==int(rows.size())&&!result.back().linked&&rows.dump()==before);
        return result;
    };
    auto ctrl=d(VK_RCONTROL),release=uKey(VK_RCONTROL),shift=d(VK_SHIFT),off=uKey(VK_SHIFT);
    auto save=check({shift,ctrl,w,d('S'),off,w,release,uKey('S')});
    assert(save.size()==1&&save[0].kind=="chord"&&save[0].value==L"Ctrl + Shift + S"&&save[0].elapsed==1000000);
    assert(check({ctrl,d(VK_MENU),d(VK_DELETE),uKey(VK_DELETE),release,uKey(VK_MENU)})[0].value==L"Ctrl + Alt + Delete");
    assert(check({d(VK_RWIN),d('E'),uKey('E'),uKey(VK_RWIN)})[0].value==L"Win + E");
    assert(check({d(VK_LMENU),d(VK_F4),uKey(VK_F4),uKey(VK_LMENU)})[0].value==L"Alt + F4");
    auto pair=check({ctrl,d('C'),uKey('C'),w,d('V'),uKey('V'),release});
    assert(pair.size()==3&&pair[0].linked&&pair[1].linked&&pair[0].value==L"Ctrl + C"&&pair[2].value==L"Ctrl + V");
    assert(check({ctrl,w,release})[0].kind=="tap");
    auto typed=check({shift,d('H'),uKey('H'),off,w,d('I'),uKey('I'),d(VK_OEM_COMMA),uKey(VK_OEM_COMMA),
        d(' '),uKey(' '),shift,d('W'),uKey('W'),d('1'),uKey('1'),off});
    assert(typed.size()==1&&typed[0].kind=="text"&&typed[0].value==L"Hi, W!"&&typed[0].elapsed==500000);
    assert(check({k,u,w,shortWait,k,u}).size()==4);
    assert(check({k,u,w,shift,shortWait,k,u,off}).size()==3);
    auto split=check({shift,k,u,w,shortWait,k,u,off});
    assert(split.size()==4&&split[0].linked&&split[2].linked);
    for(int code:{VK_TAB,VK_RETURN,VK_BACK,VK_DELETE,VK_LEFT,VK_F5}){
        auto special=check({k,u,d(code),w,uKey(code),k,u});
        assert(special.size()==3&&special[1].kind=="long");
    }
    assert(check({k,u,a,b,k,u}).size()==3);
    assert(check({k,u,ctrl,k,u,release,k,u}).size()==3);
    assert(check({k,w,w,w,u})[0].elapsed==1500000);
    for(auto bad:{J::array({k,w,k,u}),J::array({ctrl,k,u}),J::array({k,d(VK_RETURN),u,uKey(VK_RETURN)}),
                  J::array({ctrl,k,k,u,release}),J::array({k,move,u}),J::array({u,k}),J::array({k,uKey('A')})}){
        auto raw=check(bad);
        assert(raw.size()==bad.size());
    }
    auto delay=[](int us)->J{return {{"type","wait"},{"duration_us",us}};};
    auto asd=check({delay(1707648),k,delay(65964),d('S'),delay(56003),u,delay(21982),d('D'),delay(35966),uKey('S'),delay(58022),uKey('D')});
    assert(asd.size()==2&&asd[1].start==1&&asd[1].end==12&&asd[1].value==L"asd"&&asd[1].elapsed==237937);
    assert(check({d('H'),d('E'),uKey('H'),d('L'),uKey('E'),uKey('L'),d('L'),d('O'),uKey('O'),uKey('L')})[0].value==L"hello");
    assert(check({k,d('B'),uKey('B'),u})[0].value==L"ab");
    assert(check({k,shift,d('B'),off,uKey('B'),u})[0].value==L"aB");
    assert(check({k,u,w,k,u})[0].value==L"aa");
    assert(check({k,w,w,w,u,d('B'),uKey('B')})[0].kind=="long");
    assert(check({k,w,w,w,u,d('B'),uKey('B')}).size()==2);
    assert(check({ctrl,shift,release,off})[0].value==L"Ctrl + Shift");
    assert(check({ctrl,release,shift,off}).size()==2);

    auto wheel=[](int delta,int x=1,bool h=false)->J{
        return {{"type","wheel"},{"x",x},{"y",2},{"delta",delta},{"horizontal",h}};
    };
    J v=wheel(-120),pos=wheel(30),small={{"type","move"},{"x",9},{"y",-6}};
    J series={w,v,delay(32000),v,delay(28000),v,delay(41000),v,w};
    auto scroll=check(series);
    assert(scroll.size()==3&&scroll[1].start==1&&scroll[1].end==8&&scroll[1].elapsed==101000&&scroll[1].delta==-480);
    assert(describe(series,scroll[1]).find(L"向下滚动　4 格")!=std::wstring::npos);
    J fractional={pos,delay(250000),small,delay(250000),pos};
    auto pairWheel=check(fractional);
    assert(pairWheel.size()==1&&describe(fractional,pairWheel[0]).find(L"0.5 格")!=std::wstring::npos);
    assert(check({v,w,shortWait,v}).size()==4);
    assert(check({v,v,move,w,v}).size()==4);
    assert(check({v,wheel(-60,9),wheel(-60,10)}).size()==2);
    assert(check({v,pos,wheel(0),pos,wheel(30,1,true)}).size()==5);
    for(int sign:{-1,1}){
        auto row=wheel(sign*120,5,true);
        assert(check({row,row})[0].value==(sign>0?L"向右滚动":L"向左滚动"));
    }
    for(int vk:{VK_CONTROL,VK_LCONTROL,VK_RCONTROL}){
        auto zoom=check({d(vk),w,pos,w,pos,w,uKey(vk)});
        assert(zoom.size()==1&&zoom[0].wheel==2&&zoom[0].elapsed==1500000&&zoom[0].value==L"Ctrl + 向上滚动");
    }
    auto shared=check({ctrl,v,v,w,pos,pos,d('A'),uKey('A'),release});
    assert(shared.size()==7&&shared[1].delta==-240&&shared[3].delta==60);
    for(size_t i=0;i+1<shared.size();++i)assert(shared[i].linked);
    assert(check({v,a,v,b,v}).size()==5&&check({v,d('X'),uKey('X'),v}).size()==3);
    auto changed=check({v,ctrl,v,release,v});
    assert(changed.size()==3&&changed[1].wheel==2);
    assert(editAction(nullptr,series,scroll[1])=="full");
    J restored=J::array();
    for(auto& span:scroll)restored.insert(restored.end(),series.begin()+span.start,series.begin()+span.end);
    assert(restored.dump()==series.dump());
    J largeWheel=J::array();
    for(int i=0;i<10000;++i)largeWheel.push_back(v);
    auto start=std::chrono::steady_clock::now();
    auto compactWheel=summarize(largeWheel);
    assert(compactWheel.size()==1&&compactWheel.front().delta==-1200000);
    std::cout<<"10k wheel us: "<<std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count()<<"\n";
    J pad=J::array();
    for(int v:{VK_NUMPAD1,VK_ADD,VK_SUBTRACT,VK_MULTIPLY,VK_DIVIDE,VK_DECIMAL,VK_NUMPAD0,VK_RETURN}){pad.push_back(d(v));pad.push_back(uKey(v));}
    auto calc=check(pad);assert(calc.size()==2&&calc[0].value==L"1+-*/.0");
    J many=J::array();
    for(int i=0;i<5000;++i){many.push_back(k);many.push_back(u);}
    auto compact=check(many);
    assert(compact.size()==1&&compact[0].end==10000&&compact[0].value.back()==L'…');
    J huge=J::array();
    for(int i=0;i<10000;i++) huge.push_back(move);
    auto run=summarize(huge);
    assert(run.size()==1 && run[0].end==10000);
    std::cout<<"Display span tests passed\n";
}
