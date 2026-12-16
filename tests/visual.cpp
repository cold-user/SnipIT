#include "../src/visual.hpp"
#include "../src/shade.hpp"
#include <cassert>
#include <iostream>
#include <vector>

int main() {
    using namespace presentation;
    static_assert(darkness(false)>118 && darkness(true)>darkness(false));
    assert(brightness(true)<brightness(false));
    std::uint32_t pattern[267]{}, dimmed[267]{};
    for(unsigned i=0;i<267;++i)
        pattern[i]=(i<<24)|(((255-i)&255)<<16)|((i&255)<<8)|(i*127&255);
    for(auto level:{0u,brightness(true),brightness(false),255u,256u}) {
        darkRow(dimmed+1,pattern+1,265,level);
        assert(dimmed[0]==0 && dimmed[266]==0);
        for(unsigned i=1;i<266;++i) {
            assert(dimmed[i]==darkPixel(pattern[i],level));
            for(unsigned shift:{0u,8u,16u}) {
                auto source=(pattern[i]>>shift)&255u;
                auto result=(dimmed[i]>>shift)&255u;
                assert(result==(source*level+128u)/256u);
                assert(result<=source);
            }
        }
        assert((dimmed[140]>>24)==255);
    }
    assert(springOffset(0)==1.f && springOffset(motionMs)==0.f);
    assert(springOffset(55)<1.f && springOffset(55)>0);
    assert(springOffset(160)<0.f && springOffset(160)>-0.18f);
    assert(std::abs(springOffset(280))<0.03f);
    const snip::Rect body{12,6,284,64}, tile{24,18,60,54}, key{212,22,247,48};
    std::vector<std::uint32_t> backdrop(300*80,0x444444u);
    auto flat=[&](int x,int y) { return panelPixel(x,y,body,tile,key,16,8,1,7); };
    auto glass=[&](int x,int y) {
        return panelPixel(x,y,body,tile,key,16,8,1,7,{backdrop.data(),300,80});
    };
    assert(flat(0,0)==0 && glass(0,0)==0);
    assert(flat(150,33)>>24==255 && glass(150,33)>>24<255);
    assert(glass(12,6)>>24<100);
    assert(glass(150,65)>>24>0 && glass(150,65)>>24<255);
    assert(glass(38,33)!=glass(150,33));
    assert(glass(227,33)!=glass(150,33));
    assert((glass(150,6)>>16&255u)>(glass(150,62)>>16&255u));
    const auto old=glass(150,33);
    // Only backdrop, not any label or data, contributes to refraction.
    for(int y=0;y<80;++y) for(int x=0;x<300;++x) backdrop[y*300+x]=x>=150?0xffffff:0u;
    assert(glass(150,33)!=old);
    assert(glass(259,33)!=glass(103,33));
    // At the edge the optical shift and cross filter sample neighboring pixels.
    std::fill(backdrop.begin(),backdrop.end(),0u);
    for(int y=0;y<80;++y) backdrop[y*300+20]=0xff0000u;
    Backdrop frame{backdrop.data(),300,80};
    assert(refract(frame,13,35,body,-0.5f,1).r>0);
    bool antialiased=false;
    for(int y=0;y<75;++y) for(int x=0;x<295;++x) {
        auto p=glass(x,y);
        auto a=p>>24;
        assert((p>>16&255)<=a && (p>>8&255)<=a && (p&255)<=a);
        if(x>=body.left && x<body.left+16 && y>=body.top && y<body.top+16 && a>85 && a<230)
            antialiased=true;
    }
    assert(antialiased);
    // Bound text contrast independently of the desktop. Use the brightest
    // backdrop and the normal dim color beneath the premultiplied panel.
    std::fill(backdrop.begin(),backdrop.end(),0xffffffu);
    const auto linear=[](unsigned s) {
        const double f=s/255.0;
        return f<=0.04045?f/12.92:std::pow((f+0.055)/1.055,2.4);
    };
    const auto luma=[&](unsigned r,unsigned g,unsigned b) {
        return 0.2126*linear(r)+0.7152*linear(g)+0.0722*linear(b);
    };
    for(int y=16;y<55;++y) for(int x=71;x<200;++x) {
        auto p=glass(x,y);
        const auto remainder=(255-(p>>24))*(255-readyDim)/255;
        const double bg=luma((p>>16&255)+remainder,(p>>8&255)+remainder,(p&255)+remainder);
        assert((luma(199,211,228)+0.05)/(bg+0.05)>=4.5);
    }
    std::cout << "Glass refraction, opaque fallback and spring tests passed.\n";
}
