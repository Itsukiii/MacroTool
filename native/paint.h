#pragma once
#include "common.h"
#include "icons.h"
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <array>
#include <cmath>

struct Box {
    int x=0,y=0,w=0,h=0;
    bool inside(int a,int b) const {return a>=x&&a<x+w&&b>=y&&b<y+h;}
    D2D1_RECT_F rect() const {return D2D1::RectF(float(x),float(y),float(x+w),float(y+h));}
};
constexpr unsigned gold=0xf3b968, white=0xf3f3f4, muted=0xadafb4, dark=0x1e1f21, panel=0x292a2d;
constexpr unsigned fieldBg=0x353639, listBg=0x222326, selectedBg=0x453a2e, dim=0x808187, danger=0xff948b;
inline unsigned mix(unsigned a,unsigned b,float t){
    unsigned c=0;
    for(int n:{0,8,16})c|=unsigned(((a>>n)&255)*(1-t)+((b>>n)&255)*t+.5f)<<n;
    return c;
}
template<class T> void drop(T*& p){if(p){p->Release(); p=nullptr;}}
inline void verify(HRESULT hr){if(FAILED(hr))throw std::runtime_error("Windows 图形初始化失败 "+std::to_string(hr));}

struct Canvas {
    ID2D1Factory* factory{};
    IDWriteFactory* dw{};
    ID2D1DCRenderTarget* rt{};
    ID2D1SolidColorBrush* pen{};
    ID2D1Bitmap* logo{};
    IDWriteTextFormat* fonts[6]{};
    void init(){
        verify(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,&factory));
        verify(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),(IUnknown**)&dw));
        for(int i=0;i<6;i++){
            auto& f=fonts[i];
            verify(dw->CreateTextFormat(i==3?L"Consolas":L"Microsoft YaHei UI",nullptr,
                (i==1||i==4||i==5)?DWRITE_FONT_WEIGHT_SEMI_BOLD:DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,i==1?16.f:i==2?12.f:i==5?18.f:i==3?14.f:13.5f,L"zh-cn",&f));
            f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER};
            IDWriteInlineObject* dots{};
            dw->CreateEllipsisTrimmingSign(f,&dots);f->SetTrimming(&trim,dots);drop(dots);
        }
    }
    void device(){
        auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE));
        verify(factory->CreateDCRenderTarget(&props,&rt));
        verify(rt->CreateSolidColorBrush(D2D1::ColorF(0u),&pen));
    }
    int logoPixels=0;
    void loadLogo(int pixels){
        if(logo&&logoPixels==pixels)return;
        drop(logo);
        logoPixels=pixels;
        // Reuse the exact PNG frame in the executable's group icon.
        auto group=FindResourceW(nullptr,MAKEINTRESOURCE(101),RT_GROUP_ICON);
        if(!group)return;
        auto data=static_cast<BYTE*>(LockResource(LoadResource(nullptr,group)));
        if(!data)return;
        int id=LookupIconIdFromDirectoryEx(data,TRUE,pixels,pixels,LR_DEFAULTCOLOR);
        IWICImagingFactory* wic{};IWICStream* stream{}; IWICBitmapDecoder* decoder{};
        IWICBitmapFrameDecode* frame{}; IWICFormatConverter* cv{};
        HRSRC res=FindResourceW(nullptr,MAKEINTRESOURCE(id),RT_ICON);
        if(res&&SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)))&&
           SUCCEEDED(wic->CreateStream(&stream))&&SUCCEEDED(stream->InitializeFromMemory((BYTE*)LockResource(LoadResource(nullptr,res)),SizeofResource(nullptr,res)))&&
           SUCCEEDED(wic->CreateDecoderFromStream(stream,nullptr,WICDecodeMetadataCacheOnLoad,&decoder))&&
           SUCCEEDED(decoder->GetFrame(0,&frame))&&SUCCEEDED(wic->CreateFormatConverter(&cv))&&
           SUCCEEDED(cv->Initialize(frame,GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))
            rt->CreateBitmapFromWicBitmap(cv,nullptr,&logo);
        drop(cv);drop(frame);drop(decoder);drop(stream);drop(wic);
    }
    void reset(){drop(logo);drop(pen);drop(rt);}
    ~Canvas(){for(auto& p:paths)drop(p);reset();for(auto& f:fonts)drop(f);drop(dw);drop(factory);}
    ID2D1Brush* color(unsigned c){pen->SetColor(D2D1::ColorF(c));return pen;}
    void fill(Box b,unsigned c,float r=4){
        rt->FillRoundedRectangle(D2D1::RoundedRect(b.rect(),r,r),color(c));
    }
    void text(Box b,const std::wstring& s,unsigned c=white,int f=0,bool center=false){
        fonts[f]->SetTextAlignment(center?DWRITE_TEXT_ALIGNMENT_CENTER:DWRITE_TEXT_ALIGNMENT_LEADING);
        rt->DrawText(s.data(),(UINT)s.size(),fonts[f],b.rect(),color(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void frame(Box b,unsigned c,float radius=5,float stroke=1){
        rt->DrawRoundedRectangle(D2D1::RoundedRect(b.rect(),radius,radius),color(c),stroke);
    }
    ID2D1PathGeometry* paths[int(Icon::Count)]{};
    void icon(Box b,Icon i,unsigned c,int size=18,float rotation=0){
        auto& geo=paths[int(i)];
        if(!geo){
            verify(factory->CreatePathGeometry(&geo));
            ID2D1GeometrySink* sink=nullptr;
            verify(geo->Open(&sink));
            sink->SetFillMode(D2D1_FILL_MODE_WINDING);
            const short* p=outline(i);
            auto point=[&](){D2D1_POINT_2F v{p[0]*.001f,p[1]*.001f};p+=2;return v;};
            bool open=false;
            auto end=[&]{if(open)sink->EndFigure(D2D1_FIGURE_END_CLOSED);open=false;};
            while(*p!=-1)switch(*p++){
                case 0:end();break;
                case 1:end();sink->BeginFigure(point(),D2D1_FIGURE_BEGIN_FILLED);open=true;break;
                case 2:sink->AddLine(point());break;
                case 3:sink->AddQuadraticBezier(D2D1_QUADRATIC_BEZIER_SEGMENT{point(),point()});break;
                case 4:sink->AddBezier(D2D1_BEZIER_SEGMENT{point(),point(),point()});break;
            }
            end();HRESULT hr=sink->Close();drop(sink);verify(hr);
        }
        D2D1_MATRIX_3X2_F before;rt->GetTransform(&before);
        rt->SetTransform(D2D1::Matrix3x2F::Rotation(rotation,{10,10})*D2D1::Matrix3x2F::Scale(size/20.f,size/20.f)*
            D2D1::Matrix3x2F::Translation(b.x+(b.w-size)*.5f,b.y+(b.h-size)*.5f)*before);
        rt->FillGeometry(geo,color(c));
        rt->SetTransform(before);
    }
    void check(Box b,bool checked,bool hovered=false,float progress=1){
        auto t=checked?progress:1-progress;
        fill(b,mix(hovered?0x404144:0x222326,gold,t),4);
        if(t<1)frame(b,mix(hovered?white:muted,gold,t),4);
        if(t>0)icon(b,Icon::Check,mix(gold,0x211b12,t),15);
    }
    void pin(Box b,bool active){
        auto center=D2D1::Point2F(float(b.x+b.w/2),float(b.y+b.h/2));
        rt->SetTransform(D2D1::Matrix3x2F::Rotation(active?-45.f:0.f,center));
        auto line=[&](int x,int y,int u,int v){rt->DrawLine({center.x+x,center.y+y},{center.x+u,center.y+v},color(active?gold:muted),1.55f);};
        line(-9,0,-1,0);line(-1,-6,-1,6);line(-1,-5,6,-3);line(-1,5,6,3);line(6,-4,6,4);
        rt->SetTransform(D2D1::Matrix3x2F::Identity());
    }
};
