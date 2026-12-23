#pragma once
#include "common.h"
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
constexpr unsigned gold=0xf3b968, white=0xeeeeee, muted=0xbfbfbf, dark=0x292929, panel=0x373737;
template<class T> void drop(T*& p){if(p){p->Release(); p=nullptr;}}
inline void verify(HRESULT hr){if(FAILED(hr))throw std::runtime_error("Windows 图形初始化失败 "+std::to_string(hr));}

struct Canvas {
    ID2D1Factory* factory{};
    IDWriteFactory* dw{};
    ID2D1DCRenderTarget* rt{};
    ID2D1SolidColorBrush* pen{};
    ID2D1Bitmap* logo{};
    IDWriteTextFormat* fonts[4]{};
    void init(){
        verify(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,&factory));
        verify(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),(IUnknown**)&dw));
        for(int i=0;i<4;i++){
            auto& f=fonts[i];
            verify(dw->CreateTextFormat(i==3?L"Segoe MDL2 Assets":L"Microsoft YaHei UI",nullptr,
                i==1?DWRITE_FONT_WEIGHT_SEMI_BOLD:DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,i==1?16.f:i==2?12.f:i==3?15.f:13.f,L"zh-cn",&f));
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
        IWICImagingFactory* wic{};IWICStream* stream{}; IWICBitmapDecoder* decoder{};
        IWICBitmapFrameDecode* frame{}; IWICFormatConverter* cv{};
        HRSRC res=FindResourceW(nullptr,MAKEINTRESOURCE(102),RT_RCDATA);
        if(res&&SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)))&&
           SUCCEEDED(wic->CreateStream(&stream))&&SUCCEEDED(stream->InitializeFromMemory((BYTE*)LockResource(LoadResource(nullptr,res)),SizeofResource(nullptr,res)))&&
           SUCCEEDED(wic->CreateDecoderFromStream(stream,nullptr,WICDecodeMetadataCacheOnLoad,&decoder))&&
           SUCCEEDED(decoder->GetFrame(0,&frame))&&SUCCEEDED(wic->CreateFormatConverter(&cv))&&
           SUCCEEDED(cv->Initialize(frame,GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))
            rt->CreateBitmapFromWicBitmap(cv,nullptr,&logo);
        drop(cv);drop(frame);drop(decoder);drop(stream);drop(wic);
    }
    void reset(){drop(logo);drop(pen);drop(rt);}
    ~Canvas(){reset();for(auto& f:fonts)drop(f);drop(dw);drop(factory);}
    ID2D1Brush* color(unsigned c){pen->SetColor(D2D1::ColorF(c));return pen;}
    void fill(Box b,unsigned c,float r=4){
        rt->FillRoundedRectangle(D2D1::RoundedRect(b.rect(),r,r),color(c));
    }
    void text(Box b,const std::wstring& s,unsigned c=white,int f=0,bool center=false){
        fonts[f]->SetTextAlignment(center?DWRITE_TEXT_ALIGNMENT_CENTER:DWRITE_TEXT_ALIGNMENT_LEADING);
        rt->DrawText(s.data(),(UINT)s.size(),fonts[f],b.rect(),color(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void pin(Box b,bool active){
        auto center=D2D1::Point2F(float(b.x+b.w/2),float(b.y+b.h/2));
        rt->SetTransform(D2D1::Matrix3x2F::Rotation(active?-45.f:0.f,center));
        auto line=[&](int x,int y,int u,int v){rt->DrawLine({center.x+x,center.y+y},{center.x+u,center.y+v},color(active?gold:muted),1.55f);};
        line(-9,0,-1,0);line(-1,-6,-1,6);line(-1,-5,6,-3);line(-1,5,6,3);line(6,-4,6,4);
        rt->SetTransform(D2D1::Matrix3x2F::Identity());
    }
};
