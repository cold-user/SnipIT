#include "../src/crop.hpp"
#include <cassert>
#include <iostream>
#include <vector>
using namespace snip;

static bool contains(Rect r,int x,int y) {
    return r.left<=x && x<r.right && r.top<=y && y<r.bottom;
}
int main() {
    std::uint32_t pixels[100];
    for(unsigned i=0;i<100;++i) pixels[i]=i+1;
    auto reverse=crop(pixels,10,10,selection({9,9},{7,8},10,10));
    assert(reverse.width==3 && reverse.height==2);
    assert(reverse.pixels[0]==0xff000058 && reverse.pixels[reverse.pixelCount()-1]==0xff000064);
    auto clipped=crop(pixels,10,10,selection({-1,-1},{12,10},10,10));
    assert(clipped.pixelCount()==100);
    assert(!crop(pixels,10,10,selection({3,6},{3,6},10,10)).pixels);
    assert(!crop(pixels,10,10,selection({-1,6},{-9,6},10,10)).pixels);
    auto lastRow=crop(pixels,10,10,selection({8,9},{9,9},10,10));
    assert(lastRow.height==1 && lastRow.width==2 && lastRow.pixels[lastRow.pixelCount()-1]==0xff000064);
    auto lastColumn=crop(pixels,10,10,selection({9,9},{9,8},10,10));
    assert(lastColumn.height==2 && lastColumn.width==1 && lastColumn.pixels[lastColumn.pixelCount()-1]==0xff000064);

    // Every dirty pixel outside the rectangle appears exactly once; a pixel
    // inside it is never dimmed or overwritten by the white chrome.
    const Rect dirty{-3,-2,7,9};
    for(Rect clear: {Rect{}, Rect{1,1,2,2}, Rect{0,0,10,10},
                     Rect{-4,-4,18,19}, Rect{3,-7,4,8},Rect{7,9,10,12}}) {
        auto bands=dimBands(dirty,clear);
        auto chrome=outline(clear,1,3,7);
        for(int y=-10;y<24;++y) for(int x=-10;x<24;++x) {
            unsigned count=0;
            for(auto r:bands) count+=contains(r,x,y);
            assert(count==unsigned(contains(dirty,x,y)&&!contains(clear,x,y)));
            if(contains(clear,x,y))
                for(auto r:chrome) assert(!contains(r,x,y));
        }
    }
    auto marks=outline({10,10,30,30},1,3,7);
    assert(contains(marks[0],20,9));
    assert(!contains(marks[0],20,8));
    assert(contains(marks[4],12,8)); // thicker corner, still outside
    assert(contains(marks[11],31,27));
    // Compare the vector paths and tails to the scalar v1.6.0 pixel formulas.
    for(int width=1;width<=70;++width) {
        std::vector<std::uint32_t> row(width+2), bits(width+2), clip(width+2);
        for(int i=0;i<width+2;++i)
            row[i]=(std::uint32_t(i%3==0?0:1)<<24)|(std::uint32_t(i)*154087u&0xffffffu);
        opaqueCopy(bits.data()+1,row.data()+1,width);
        clipboardBgrCopy(clip.data()+1,row.data()+1,width);
        assert(bits.front()==0 && bits.back()==0 && clip.front()==0 && clip.back()==0);
        for(int i=1;i<=width;++i) {
            assert(bits[i]==(row[i]|0xff000000u));
            assert(clip[i]==((row[i]&0xff000000u)?(row[i]&0xffffffu):0xffffffu));
        }
    }

    // Every change between two renders is covered. Pixels inside both
    // selections are already true-color and must not be invalidated.
    const Rect regions[]={{},{1,2,2,3},{1,2,8,7},{4,4,9,10},{2,2,9,9},{0,0,13,12}};
    for(auto old:regions) for(auto now:regions) {
        const auto changed=selectionDamage(old,now,3);
        auto state=[](Rect r,int x,int y) {
            if(contains(r,x,y)) return 1;
            for(auto e:outline(r,1,3,9)) if(contains(e,x,y)) return 2;
            return 0;
        };
        for(int y=-4;y<17;++y) for(int x=-4;x<18;++x) {
            bool redraw=false;
            for(auto d:changed) redraw|=contains(d,x,y);
            assert(state(old,x,y)==state(now,x,y) || redraw);
            if(contains(old,x,y)&&contains(now,x,y)) assert(!redraw);
        }
    }
    std::cout << "Rectangle crop, dimming and outline tests passed.\n";
}

