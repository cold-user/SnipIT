#pragma once
#include <windows.h>
#include <cstdint>

// One top-down DIB selected into its own compatible DC.
struct Surface {
    HDC dc=nullptr;
    HBITMAP image=nullptr;
    HGDIOBJ old=nullptr;
    std::uint32_t* pixels=nullptr;
    Surface()=default;
    Surface(const Surface&)=delete;
    ~Surface(){
        if(dc && old && old!=HGDI_ERROR) SelectObject(dc,old);
        if(image) DeleteObject(image);
        if(dc) DeleteDC(dc);
    }
    bool create(HDC screen,int w,int h) {
        dc=CreateCompatibleDC(screen);
        BITMAPINFO b{};
        b.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        b.bmiHeader.biWidth=w; b.bmiHeader.biHeight=-h;
        b.bmiHeader.biPlanes=1; b.bmiHeader.biBitCount=32;
        b.bmiHeader.biCompression=BI_RGB;
        void* raw=nullptr;
        image=CreateDIBSection(screen,&b,DIB_RGB_COLORS,&raw,nullptr,0);
        pixels=static_cast<std::uint32_t*>(raw);
        if(!dc || !image || !pixels) return false;
        old=SelectObject(dc,image);
        return old && old!=HGDI_ERROR;
    }
};

