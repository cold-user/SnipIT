#include "../src/visual.hpp"
#define snip reference_snip
#define presentation reference
#include "reference-visual-1.6.hpp"
#undef snip
#undef presentation
#include <cassert>
#include <chrono>
#include <cstring>
#include <iostream>
#include <vector>
// Compare with extracted MIT-licensed SnipIT 1.6.0 source. The build script
// stages headers under a distinct namespace; neither implementation changes.
using Clock=std::chrono::steady_clock;
volatile std::uint32_t sink;
void consume(const std::uint32_t* array) {
    // Don't let GCC elide pixels the benchmark does not explicitly read.
    asm volatile("" : : "r"(array) : "memory");
}
template<class A,class B> void compare(A old,B now,const char* label) {
    std::vector<double> elapsed[2];
    for(int n=0;n<41;++n) {
        for(int test:{n%2,1-n%2}) {
            auto a=Clock::now();
            sink=test?now():old();
            auto b=Clock::now();
            if(n>4) elapsed[test].push_back(std::chrono::duration<double,std::milli>(b-a).count());
        }
    }
    for(auto& set:elapsed) std::sort(set.begin(),set.end());
    std::cout<<label<<": "<<elapsed[0][18]<<" ms -> "<<elapsed[1][18]<<" ms median; "<<sink<<"\n";
}
int main() {
    constexpr int w=3840,h=2160;
    std::vector<std::uint32_t> frame(w*h);
    std::uint32_t state=81923;
    for(auto& p:frame) { state=1664525u*state+1013904223; p=state; }
    for(auto r:{snip::Rect{0,0,w,h},{27,48,293,442},{-3,-9,127,13},{3811,2110,3847,2209}}) {
        auto old=reference_snip::crop(frame.data(),w,h,{r.left,r.top,r.right,r.bottom});
        auto now=snip::crop(frame.data(),w,h,r);
        assert(old.width==now.width && old.height==now.height);
        assert(memcmp(old.pixels.data(),now.pixels.get(),now.pixelCount()*4)==0);
    }
    compare([&]{
        auto bitmap=reference_snip::crop(frame.data(),w,h,{0,0,w,h});
        consume(bitmap.pixels.data());
        return bitmap.pixels[bitmap.pixels.size()-1];
    },[&]{
        auto bitmap=snip::crop(frame.data(),w,h,{0,0,w,h});
        consume(bitmap.pixels.get());
        return bitmap.pixels[bitmap.pixelCount()-1];
    },"4K rectangular pixel crop (allocation + copy)");
    for(int scale:{1,2,3}) for(bool glass:{false,true}) for(int offset:{1,309,3571}) {
        const snip::Rect b{offset,42,offset+280*scale,42+56*scale}, tile{offset+12,53,offset+12+34*scale,53+34*scale},
            key{offset+203,57,offset+203+34*scale,57+25*scale};
        const auto oldR=[](snip::Rect r) { return reference_snip::Rect{r.left,r.top,r.right,r.bottom}; };
        const presentation::Backdrop desktop{glass?frame.data():nullptr,w,h};
        const reference::Backdrop oldDesktop{desktop.pixels,w,h};
        auto oldPixel=[&](int x,int y) {
            return reference::panelPixel(x,y,oldR(b),oldR(tile),oldR(key),19*scale,10*scale,scale,7*scale,oldDesktop);
        };
        auto newPixel=[&](int x,int y) {
            return presentation::panelPixel(x,y,b,tile,key,19*scale,10*scale,scale,7*scale,desktop);
        };
        for(int y=b.top-7*scale;y<b.bottom+14*scale;++y)
            for(int x=b.left-7*scale;x<b.right+7*scale;++x)
                assert(oldPixel(x,y)==newPixel(x,y));
        if(glass && offset==309 && scale<=2) {
            auto sample=[&](auto pixel){
                std::uint32_t hash=0;
                for(int y=b.top-7*scale;y<b.bottom+14*scale;++y)
                    for(int x=b.left-7*scale;x<b.right+7*scale;++x) hash+=pixel(x,y);
                return hash;
            };
            compare([&]{return sample(oldPixel);},[&]{return sample(newPixel);},
                    scale==1?"Glass at 100% DPI":"Glass at 200% DPI");
        }
    }
    std::vector<std::uint32_t> out(std::size_t(w)*h);
    const auto oldClip=[&]{
        auto dest=out.data();
        for(int y=h-1;y>=0;--y) {
            auto row=frame.data()+std::size_t(y)*w;
            for(int x=0;x<w;++x) *dest++=(row[x]&0xff000000u)?(row[x]&0xffffffu):0xffffffu;
        }
        consume(out.data());
        return out.back();
    };
    const auto newClip=[&]{
        auto dest=out.data();
        for(int y=h-1;y>=0;--y) {
            snip::clipboardBgrCopy(dest,frame.data()+std::size_t(y)*w,w);
            dest+=w;
        }
        consume(out.data());
        return out.back();
    };
    oldClip();
    const auto oldClipboard=out;
    newClip();
    assert(oldClipboard==out);
    compare(oldClip,newClip,"4K fallback clipboard pixel conversion (preallocated)");
    const snip::Rect prev{30,44,3530,2000},next{30,44,3531,2001};
    unsigned area=0;
    for(auto r:snip::selectionDamage(prev,next,3)) if(!r.empty()) area+=r.width()*r.height();
    const auto oldDirty=snip::expanded(next,3);
    std::cout<<"Drag representative invalidated pixels: "<<oldDirty.width()*oldDirty.height()<<" -> "<<area<<"\n";
    std::cout<<"Rectangle and glass pixel comparisons matched.\n";
}
