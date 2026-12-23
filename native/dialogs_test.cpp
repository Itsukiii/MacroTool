#include "dialogs.h"
#include <cassert>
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
    assert(summarize(J::array({k,w,u}))[0].kind=="tap");
    assert(summarize(J::array({k,k,u})).size()==3);
    assert(summarize(J::array({a,k,b,u})).size()==4);
    J huge=J::array();
    for(int i=0;i<10000;i++) huge.push_back(move);
    auto run=summarize(huge);
    assert(run.size()==1 && run[0].end==10000);
    std::cout<<"Display span tests passed\n";
}
