#include "../src/dim_strip.hpp"
#include "../src/surface.hpp"
#include <cassert>
#include <iostream>

int main() {
    // Exercise the same opaque GDI blit as the real overlay, but in an isolated
    // top-down DIB so it doesn't depend on a particular monitor or compositor.
    constexpr int width=19,height=211;
    const auto desktop=GetDC(nullptr);
    assert(desktop);
    Surface original,destination;
    assert(original.create(desktop,width,height) && destination.create(desktop,width,height));
    assert(ReleaseDC(nullptr,desktop));
    for(int y=0;y<height;++y) for(int x=0;x<width;++x)
        original.pixels[y*width+x]=0xff000000u|(unsigned(y)<<16)|(unsigned(x)*13u<<8)|155u;
    presentation::DimStrip strip;
    assert(strip.prepare(width));

    const auto verify=[&](snip::Rect selection,bool dragging) {
        for(auto band:snip::dimBands({0,0,width,height},selection))
            strip.paint(destination.dc,original.pixels,width,band,presentation::brightness(dragging));
        if(!selection.empty())
            assert(BitBlt(destination.dc,selection.left,selection.top,selection.width(),selection.height(),
                          original.dc,selection.left,selection.top,SRCCOPY));
        assert(GdiFlush());
        for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
            const auto before=original.pixels[y*width+x];
            const bool inside=selection.left<=x&&x<selection.right&&selection.top<=y&&y<selection.bottom;
            const auto expected=inside?before:presentation::darkPixel(before,presentation::brightness(dragging));
            assert((destination.pixels[y*width+x]&0xffffffu)==(expected&0xffffffu));
        }
    };
    verify({},false);
    verify({2,3,14,207},true);
    verify({3,110,4,111},true);
    std::cout << "Opaque GDI strips and clean selection passed.\n";
}
