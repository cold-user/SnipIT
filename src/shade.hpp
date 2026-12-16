#pragma once
#include "crop.hpp"

namespace presentation {
constexpr unsigned readyBrightness=112; // 44% of the frozen RGB.
constexpr unsigned dragBrightness=74;   // 29% of the frozen RGB.
constexpr unsigned brightness(bool dragging) { return dragging?dragBrightness:readyBrightness; }

constexpr std::uint32_t darkPixel(std::uint32_t color,unsigned level) {
    // Scale unsigned bytes independently, rounding to nearest. The DIB we
    // send to GDI is an opaque RGB image, not a composited alpha layer.
    const std::uint32_t rb=((((color&0x00ff00ffu)*level)+0x00800080u)>>8)&0x00ff00ffu;
    const std::uint32_t g=((((color&0x0000ff00u)*level)+0x00008000u)>>8)&0x0000ff00u;
    return 0xff000000u|rb|g;
}
inline void darkRow(std::uint32_t* dest,const std::uint32_t* src,int width,unsigned level) {
    int x=0;
#if defined(__SSE2__)
    const auto multiplier=_mm_set1_epi16(short(level));
    const auto round=_mm_set1_epi16(128);
    const auto alpha=_mm_set1_epi32(-16777216);
    const auto zero=_mm_setzero_si128();
    for(;x<=width-4;x+=4) {
        const auto p=_mm_loadu_si128(reinterpret_cast<const __m128i*>(src+x));
        auto lo=_mm_unpacklo_epi8(p,zero), hi=_mm_unpackhi_epi8(p,zero);
        lo=_mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(lo,multiplier),round),8);
        hi=_mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(hi,multiplier),round),8);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dest+x),_mm_or_si128(_mm_packus_epi16(lo,hi),alpha));
    }
#endif
    for(;x<width;++x) dest[x]=darkPixel(src[x],level);
}
} // namespace presentation

