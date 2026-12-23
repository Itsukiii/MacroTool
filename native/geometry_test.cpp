#include "geometry.h"
#include <cassert>
#include <cstdio>
int main(){
    RECT primary{0,0,3840,2100},left{-3840,-120,0,2040},above{0,-2160,3840,0};
    for(auto pair:{std::pair{96,120},{96,144},{120,144},{144,192}}){
        for(int sys:{pair.first,pair.second})for(int dpi:{pair.first,pair.second}){
            auto area=sys==dpi?primary:left;
            Geometry g{area.left+40,0,1040,690};
            for(int i=1;i<=10;i++){
                RECT r=g.fit(area,dpi);
                g=Geometry::capture(r,dpi);
                assert(g.x==area.left+40&&g.width==1040&&g.height==690);
                if(i==1||i==10)printf("%d %d %d %dx%d %ldx%ld\n",sys,dpi,i,g.width,g.height,r.right-r.left,r.bottom-r.top);
            }
            auto other=Geometry{50,-2100,1136,734}.fit(above,sys);
            g=Geometry::capture(other,sys);
            auto back=g.fit(area,dpi);g=Geometry::capture(back,dpi);
            assert(g.width==1136&&g.height==734&&back.top>=area.top&&back.left>=area.left&&back.right<=area.right);
        }
    }
    auto clipped=Geometry{-9999,-5000,1200,600}.fit({0,0,900,500},144);
    assert(clipped.left==0&&clipped.top==0&&clipped.right==900&&clipped.bottom==500);
}
