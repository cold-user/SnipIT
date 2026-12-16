#pragma once
#include "shade.hpp"
#include <windows.h>
#include <new>

namespace presentation {
// One scratch strip, not another full-size desktop copy. Output is sent
// through the opaque DIB API; GPU/driver alpha handling cannot un-dim it.
class DimStrip {
    static constexpr int rows=96;
    std::unique_ptr<std::uint32_t[]> pixels;
    int capacity=0;
public:
    bool prepare(int desktopWidth) {
        if(pixels && capacity>=desktopWidth) return true;
        if(desktopWidth<=0 || desktopWidth>32767) return false;
        pixels.reset(new(std::nothrow) std::uint32_t[std::size_t(desktopWidth)*rows]);
        capacity=pixels?desktopWidth:0;
        return capacity!=0;
    }
    void paint(HDC target,const std::uint32_t* frozen,int stride,snip::Rect area,unsigned level) {
        if(area.empty()) return;
        const int width=area.width();
        BITMAPINFO dib{};
        dib.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        dib.bmiHeader.biWidth=width;
        dib.bmiHeader.biPlanes=1;
        dib.bmiHeader.biBitCount=32;
        dib.bmiHeader.biCompression=BI_RGB;
        for(int top=area.top;top<area.bottom;top+=rows) {
            const int height=std::min(rows,area.bottom-top);
            const RECT band{area.left,top,area.right,top+height};
            if(!RectVisible(target,&band)) continue;
            bool painted=false;
            if(pixels && width<=capacity && frozen) {
                for(int y=0;y<height;++y)
                    darkRow(pixels.get()+std::size_t(y)*width,
                            frozen+std::size_t(top+y)*stride+area.left,width,level);
                dib.bmiHeader.biHeight=-height;
                // Top-down DIB and 1:1 scanlines, with no alpha or stretch.
                const int copied=SetDIBitsToDevice(target,area.left,top,width,height,
                                                   0,0,0,height,pixels.get(),&dib,DIB_RGB_COLORS);
                painted=copied>0;
                if(!painted) {
                    const int fallback=StretchDIBits(target,area.left,top,width,height,0,0,width,height,
                                                     pixels.get(),&dib,DIB_RGB_COLORS,SRCCOPY);
                    painted=fallback>0;
                }
            }
            // Only on allocation or blit failure. Black cannot brighten
            // any source pixel; the selected area is still painted separately.
            if(!painted) FillRect(target,&band,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        }
    }
};
} // namespace presentation

