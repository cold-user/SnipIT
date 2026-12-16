#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#if defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace snip {
struct Point { int x,y; };
struct Rect {
    int left=0,top=0,right=0,bottom=0;
    constexpr int width() const { return right-left; }
    constexpr int height() const { return bottom-top; }
    constexpr bool empty() const { return left>=right || top>=bottom; }
};
struct Bitmap {
    int width=0, height=0;
    std::unique_ptr<std::uint32_t[]> pixels; // ARGB, top down.
    std::size_t pixelCount() const { return std::size_t(width)*height; }
};
constexpr Rect intersect(Rect a,Rect b) {
    return {std::max(a.left,b.left),std::max(a.top,b.top),
            std::min(a.right,b.right),std::min(a.bottom,b.bottom)};
}
constexpr Rect expanded(Rect r,int margin) {
    return r.empty()?Rect{}:
        Rect{r.left-margin,r.top-margin,r.right+margin,r.bottom+margin};
}
// Coordinates are physical pixel indices. Include both mouse endpoints, and
// leave an unchanged click empty. A straight drag can capture one row/column.
constexpr Rect selection(Point anchor,Point end,int w,int h) {
    if(w<=0 || h<=0) return {};
    anchor={std::clamp(anchor.x,0,w-1),std::clamp(anchor.y,0,h-1)};
    end={std::clamp(end.x,0,w-1),std::clamp(end.y,0,h-1)};
    if(anchor.x==end.x && anchor.y==end.y) return {};
    return {std::min(anchor.x,end.x),std::min(anchor.y,end.y),
            std::max(anchor.x,end.x)+1,std::max(anchor.y,end.y)+1};
}
// Non-overlapping dirty bands outside the clear area. Nothing in the
// selected region is dimmed, including one-pixel selections.
constexpr std::array<Rect,4> dimBands(Rect dirty,Rect clear) {
    const auto c=intersect(dirty,clear);
    if(c.empty()) return {dirty,Rect{},Rect{},Rect{}};
    return {Rect{dirty.left,dirty.top,dirty.right,c.top},
            Rect{dirty.left,c.bottom,dirty.right,dirty.bottom},
            Rect{dirty.left,c.top,c.left,c.bottom},
            Rect{c.right,c.top,dirty.right,c.bottom}};
}
constexpr std::array<Rect,12> outline(Rect r,int stroke,int bold,int corner) {
    if(r.empty()) return {};
    const int l=r.left,t=r.top,x=r.right,b=r.bottom;
    const int sw=std::min(corner,std::max(1,r.width()/2));
    const int sh=std::min(corner,std::max(1,r.height()/2));
    return {Rect{l-stroke,t-stroke,x+stroke,t}, Rect{l-stroke,b,x+stroke,b+stroke},
            Rect{l-stroke,t,l,b}, Rect{x,t,x+stroke,b},
            Rect{l-bold,t-bold,l+sw,t}, Rect{l-bold,t,l,t+sh},
            Rect{x-sw,t-bold,x+bold,t}, Rect{x,t,x+bold,t+sh},
            Rect{l-bold,b,l+sw,b+bold}, Rect{l-bold,b-sh,l,b},
            Rect{x-sw,b,x+bold,b+bold}, Rect{x,b-sh,x+bold,b}};
}
// Paint only changed pixels while dragging. The shared interior stays clear
// in both frames; neither the prior nor new outline can touch it.
constexpr std::array<Rect,4> selectionDamage(Rect prior,Rect next,int margin) {
    auto before=expanded(prior,margin), after=expanded(next,margin);
    if(before.empty()) return {after,Rect{},Rect{},Rect{}};
    if(after.empty()) return {before,Rect{},Rect{},Rect{}};
    if(prior.left==next.left && prior.top==next.top &&
       prior.right==next.right && prior.bottom==next.bottom) return {};
    return dimBands({std::min(before.left,after.left),std::min(before.top,after.top),
                     std::max(before.right,after.right),std::max(before.bottom,after.bottom)},
                    intersect(prior,next));
}
inline void opaqueCopy(std::uint32_t* dest,const std::uint32_t* src,int width) {
    int x=0;
#if defined(__SSE2__)
    const auto alpha=_mm_set1_epi32(-16777216);
    for(;x<=width-4;x+=4) {
        const auto p=_mm_loadu_si128(reinterpret_cast<const __m128i*>(src+x));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dest+x),_mm_or_si128(p,alpha));
    }
#endif
    for(;x<width;++x) dest[x]=src[x]|0xff000000u;
}
inline void clipboardBgrCopy(std::uint32_t* dest,const std::uint32_t* src,int width) {
    int x=0;
#if defined(__SSE2__)
    const auto alpha=_mm_set1_epi32(-16777216);
    const auto bgr=_mm_set1_epi32(0xffffff);
    const auto zero=_mm_setzero_si128();
    for(;x<=width-4;x+=4) {
        const auto p=_mm_loadu_si128(reinterpret_cast<const __m128i*>(src+x));
        auto transparent=_mm_cmpeq_epi32(_mm_and_si128(p,alpha),zero);
        // Same legacy white fallback, and always clear the reserved byte.
        const auto rgb=_mm_and_si128(_mm_or_si128(p,transparent),bgr);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dest+x),rgb);
    }
#endif
    for(;x<width;++x) dest[x]=(src[x]&0xff000000u)?(src[x]&0xffffffu):0xffffffu;
}
inline Bitmap crop(const std::uint32_t* src,int width,int height,Rect region) {
    if(!src || width<=0 || height<=0) return {};
    const auto r=intersect(region,{0,0,width,height});
    if(r.empty()) return {};
    Bitmap out{r.width(),r.height(),{}};
    // Every destination pixel is overwritten; skip a redundant 4K zero-fill.
    out.pixels.reset(new std::uint32_t[out.pixelCount()]);
    for(int y=r.top;y<r.bottom;++y) {
        auto row=src+std::size_t(y)*width+r.left;
        auto dest=out.pixels.get()+std::size_t(y-r.top)*out.width;
        opaqueCopy(dest,row,out.width);
    }
    return out;
}
} // namespace snip

